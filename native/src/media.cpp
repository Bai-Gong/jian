#include "media.hpp"
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <fang/files.hpp>
namespace jian {
using namespace ye;
QImage image(const Image &frame, QSize box) {
  if (frame.format() != Pixel::Rgba8)
    throw std::invalid_argument("预览画面需要 RGBA");
  QImage view(frame.bytes().data(), int(frame.width()), int(frame.height()),
              QImage::Format_RGBA8888);
  if (!box.isEmpty() &&
      (view.width() > box.width() || view.height() > box.height()))
    return view.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  return view.copy();
}
void Source::verify() const {
  if (!error.isEmpty())
    throw std::runtime_error(error.toStdString());
  QFileInfo file(asset.path());
  if (!file.isFile() || file.size() != bytes ||
      file.lastModified().toMSecsSinceEpoch() != modified)
    throw std::runtime_error("源文件已更改或移走，请重新打开工程");
}
namespace {
qint64 micros(Timestamp t) { return t.rescale(microseconds).ticks; }
QString codec(const Stream &s) {
  if (s.codec == Codec::H264)
    return "h264";
  return QString::fromStdString(s.name).toLower();
}
} // namespace
Source loadSource(QString path, const Job &job) {
  job.check();
  QFileInfo file(path);
  if (!file.isAbsolute() || !file.isFile())
    throw std::invalid_argument("找不到本地素材");
  Source src;
  src.modified = file.lastModified().toMSecsSinceEpoch();
  src.bytes = file.size();
  auto &data = src.asset.data;
  data = {{"id", uuid()},
          {"path", path},
          {"addedAt", QDateTime::currentMSecsSinceEpoch()},
          {"hasAudio", false},
          {"durationUs", 0},
          {"audioStreams", QJsonArray{}},
          {"width", 0},
          {"height", 0},
          {"fps", 0},
          {"sampleRate", 0},
          {"channels", 0},
          {"audioCodec", ""},
          {"videoCodec", ""}};
  const QStringList imageTypes{"png", "bmp", "jpg", "jpeg", "webp"};
  if (imageTypes.contains(file.suffix(), Qt::CaseInsensitive)) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto size = reader.size();
    if (!size.isValid() || qint64(size.width()) * size.height() > 64000000)
      throw std::invalid_argument("无法读取图片或图片尺寸过大");
    QImage rgba = reader.read().convertToFormat(QImage::Format_RGBA8888);
    if (rgba.isNull())
      throw std::runtime_error(reader.errorString().toStdString());
    auto still = std::make_shared<Image>(Pixel::Rgba8, unsigned(rgba.width()),
                                         unsigned(rgba.height()));
    std::copy_n(rgba.constBits(), still->bytes().size(),
                still->writable().data());
    data["kind"] = "image";
    data["width"] = rgba.width();
    data["height"] = rgba.height();
    src.poster = image(*still, {240, 135});
    src.still = still;
  } else {
    src.media.emplace(file.filesystemFilePath());
    auto &h = src.media->header();
    QJsonArray streams;
    const Stream *video = nullptr;
    for (auto &s : h.streams) {
      if (s.kind == TrackKind::Audio) {
        if (streams.isEmpty()) {
          data["hasAudio"] = true;
          data["sampleRate"] = int(s.rate);
          data["channels"] = s.channels;
          data["audioCodec"] = codec(s);
        }
        streams.append(
            QJsonObject{{"index", int(s.index)},
                        {"name", QString("音轨 %1").arg(streams.size() + 1)},
                        {"sampleRate", int(s.rate)},
                        {"channels", s.channels},
                        {"codec", codec(s)},
                        {"startUs", micros(s.start)},
                        {"endUs", micros(s.end())}});
      }
      if (s.kind == TrackKind::Video && !video)
        video = &s;
    }
    if (video) {
      data["kind"] = "video";
      data["videoCodec"] = codec(*video);
      data["width"] = int(video->displayWidth());
      data["height"] = int(video->displayHeight());
      data["fps"] = video->frameRate.value();
      try {
        if (video->decoderIssue.empty())
          src.poster =
              image(frameRgba(*src.media, 0, video->index, job), {240, 135});
      } catch (const Cancelled &) {
        throw;
      } catch (const std::exception &) {
        // Poster failure alone must not prevent using an independent audio
        // track.
      }
    } else if (!streams.isEmpty())
      data["kind"] = "audio";
    else
      throw std::invalid_argument("未发现视频或音频轨");
    data["audioStreams"] = streams;
    data["durationUs"] = micros(h.duration);
    if (src.asset.length() <= 0)
      throw std::invalid_argument("无法确定素材时长");
  }
  job.check();
  src.verify();
  return src;
}
Library loadSources(const Project &p, const Job &job) {
  Library result;
  for (auto &a : p.assets) {
    job.check();
    Source source;
    try {
      source = loadSource(a.path(), job);
      if (a.kind() != source.asset.kind())
        throw std::invalid_argument("现有素材与工程记录的类型不同");
    } catch (const Cancelled &) {
      throw;
    } catch (const std::exception &e) {
      source.error = QString::fromUtf8(e.what());
    }
    source.asset = a;
    result.insert(a.id(), source);
  }
  return result;
}
QImage thumbnail(const Source &src, qint64 time, const Job &job) {
  src.verify();
  job.check();
  if (time < 0)
    throw std::invalid_argument("缩略图时间超出范围");
  if (src.still)
    return image(*src.still, {192, 96});
  if (!src.media)
    throw std::invalid_argument("缺少视频");
  VideoReader reader(*src.media);
  Timestamp target{time, microseconds};
  if (target >= reader.stream().end())
    throw std::out_of_range("缩略图时间超出范围");
  reader.seek(target);
  std::optional<Image> found;
  while (auto f = reader.next(job)) {
    if (*f->pts > target && found)
      break;
    found.emplace(std::move(f->image));
    if (*f->pts >= target)
      break;
  }
  if (!found)
    throw std::out_of_range("没有可用缩略图");
  return image(convert(*found, Pixel::Rgba8), {192, 96});
}
Waveform waveform(const Source &src, int stream, size_t buckets,
                  const Job &job) {
  if (buckets < 16 || buckets > 8192)
    throw std::invalid_argument("波形精度应在 16 到 8192 之间");
  src.verify();
  if (!src.media)
    throw std::invalid_argument("缺少音频");
  return ye::waveform(*src.media, buckets,
                      stream >= 0 ? StreamIndex(stream) : std::nullopt, job);
}
namespace {
Curve animation(const Clip &c, QString key) {
  auto p = c.parameter(key);
  Curve curve;
  if (p["kind"] == "keyframed") {
    for (auto v : p["keyframes"].toArray()) {
      auto k = v.toObject();
      if (k["easing"] != "linear")
        throw std::invalid_argument("暂不支持该关键帧缓动方式");
      curve.push_back({k["tUs"].toInteger(), k["value"].toDouble()});
    }
    if (curve.empty())
      throw std::invalid_argument("关键帧曲线为空");
  }
  return curve;
}
TimelineClip layer(const Clip &c, const Source &source, bool video, int z) {
  source.verify();
  auto first = qRound64(c.in()), last = qRound64(c.out()),
       at = qRound64(c.start());
  StreamIndex stream = c.stream() >= 0 ? StreamIndex(c.stream()) : std::nullopt;
  if (source.media) {
    auto &header = source.media->header();
    auto &track =
        header.select(video ? TrackKind::Video : TrackKind::Audio, stream);
    if (!track.decoderIssue.empty())
      throw std::invalid_argument(track.decoderIssue);
    if (last > micros(header.duration) + 1)
      throw std::invalid_argument("素材时长不足");
    auto limit = micros(track.end());
    // A multiplexed clip can end between the last video and audio samples.
    // Black or silence fills the shorter stream's tail, not repeated media.
    if (last > limit) {
      if (first >= limit)
        throw std::invalid_argument("所选轨道在此区间没有内容");
      last = limit;
    }
  } else if (!source.still || !video)
    throw std::invalid_argument("缺少所选媒体轨道");
  TimelineClip result{source.still,      stream,     first, last, at,
                      at + last - first, Transform{}};
  if (source.media)
    result.input = *source.media;
  auto &a = result.animation;
  if (video) {
    result.layer =
        Transform{c.value("x"),        c.value("y"),       c.value("scale"),
                  c.value("rotation"), c.value("opacity"), z};
    a.x = animation(c, "x");
    a.y = animation(c, "y");
    a.scale = animation(c, "scale");
    a.rotation = animation(c, "rotation");
    a.opacity = animation(c, "opacity");
  } else {
    result.layer = AudioMix{c.value("gain"), c.value("pan")};
    a.gain = animation(c, "gain");
    a.pan = animation(c, "pan");
  }
  return result;
}
} // namespace
Plan assemble(const Project &project, const Library &library) {
  auto &s = project.sequence();
  Plan result{{H264Settings{unsigned(s.width), unsigned(s.height), {30}, 250},
               qRound64(s.length()),
               {},
               std::nullopt},
              {}};
  auto &spec = result.timeline;
  try {
    spec.video.rate = s.rate();
  } catch (const std::exception &e) {
    result.issues.append(QString::fromUtf8(e.what()));
  }
  if (!spec.durationUs)
    result.issues.append("时间线为空，请先插入素材");
  bool solo = std::any_of(s.tracks.cbegin(), s.tracks.cend(),
                          [](auto &t) { return t.solo; });
  int z = 0;
  for (auto &t : s.tracks) {
    for (auto &c : t.clips) {
      auto it = library.constFind(c.asset());
      auto label =
          t.name + "  ·  " +
          (it == library.cend() ? c.asset()
                                : QFileInfo(it->asset.path()).fileName()) +
          "  ·  ";
      auto issue = [&](const QString &reason) {
        result.issues.append(label + reason);
      };
      if (c.speed() != 1)
        issue("暂不支持变速");
      if (!c.data["effects"].toArray().isEmpty())
        issue("暂不支持效果滤镜");
      if (!c.data["inTransition"].isNull() || !c.data["outTransition"].isNull())
        issue("暂不支持转场");
      if (it == library.cend()) {
        issue("找不到素材");
        continue;
      }
      auto add = [&](bool video) {
        try {
          spec.clips.push_back(layer(c, it.value(), video, z));
          if (!video)
            spec.audioKbps = 128;
        } catch (const std::exception &e) {
          issue(QString::fromUtf8(e.what()));
        }
      };
      if (t.video)
        add(true);
      if (!t.muted && (!solo || t.solo) &&
          (!t.video || (!c.detached() && it->asset.audio())))
        add(false);
    }
    ++z;
  }
  if (spec.durationUs > 0)
    for (auto &message : checkTimeline(spec))
      result.issues.append(QString::fromStdString(message));
  result.issues.removeDuplicates();
  return result;
}
ConvertStats publish(const Project &p, const Library &lib, const QUrl &path,
                     const Job &job) {
  job.check();
  auto output = fang::localPath(path, {"mp4"});
  auto plan = assemble(p, lib);
  if (!plan.ready())
    throw std::invalid_argument(plan.issues.join("\n").toStdString());
  TimelineRenderer renderer(std::move(plan.timeline));
  OutputTransaction tx(QFileInfo(output).filesystemFilePath());
  auto stats = renderer.render([&](ByteView chunk) { tx.write(chunk); }, job);
  job.check();
  tx.commit();
  return stats;
}
} // namespace jian
