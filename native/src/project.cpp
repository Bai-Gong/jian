#include "project.hpp"
#include <QFileInfo>
#include <QJsonDocument>
#include <QUuid>
#include <cmath>
#include <fang/files.hpp>
#include <ye/file.hpp>
namespace jian {
namespace {
using Object = QJsonObject;
using Value = QJsonValue;
constexpr qint64 maxBytes = 64 * 1024 * 1024;
constexpr auto format = "baigong-jian-project";
[[noreturn]] void invalid(QString key) {
  throw std::invalid_argument(("无效的剪工程 · " + key).toStdString());
}
Object object(Value v, QString key) {
  if (!v.isObject())
    invalid(key);
  return v.toObject();
}
QJsonArray list(const Object &o, QString key) {
  if (!o[key].isArray())
    invalid(key);
  return o[key].toArray();
}
QString text(const Object &o, QString key, bool required = false) {
  auto v = o[key];
  if (!v.isString() || (required && v.toString().trimmed().isEmpty()))
    invalid(key);
  return v.toString();
}
bool flag(const Object &o, QString key) {
  if (!o[key].isBool())
    invalid(key);
  return o[key].toBool();
}
double number(const Object &o, QString key, double min = -1e308,
              double max = 1e308, bool whole = false) {
  auto v = o[key];
  double d = v.toDouble();
  if (!v.isDouble() || !std::isfinite(d) || d < min || d > max ||
      (whole && std::trunc(d) != d))
    invalid(key);
  return d;
}
qint64 integer(const Object &o, QString key, double min = 0,
               double max = maxTime) {
  return qint64(number(o, key, min, max, true));
}
QString unique(const Object &o, QSet<QString> &ids) {
  auto id = text(o, "id", true);
  if (ids.contains(id))
    invalid("重复标识 " + id);
  ids.insert(id);
  return id;
}
bool isVideo(const Object &o) {
  auto kind = text(o, "kind");
  if (kind != "video" && kind != "audio")
    invalid("轨道类型");
  return kind == "video";
}
void property(const Object &o, QString key, double lo = -1e308,
              double hi = 1e308) {
  auto p = object(o[key], key);
  auto kind = text(p, "kind");
  if (kind == "static")
    number(p, "value", lo, hi);
  else if (kind == "keyframed") {
    for (auto v : list(p, "keyframes")) {
      auto k = object(v, key);
      integer(k, "tUs");
      number(k, "value", lo, hi);
      text(k, "easing", true);
    }
  } else
    invalid("动画类型 " + kind);
}
void parameters(const Object &o) {
  auto props = object(o["params"], "params");
  for (auto key : props.keys())
    property(props, key);
}
Asset asset(Object a, QSet<QString> &ids) {
  unique(a, ids);
  text(a, "path", true);
  if (text(a, "kind") != "image")
    isVideo(a);
  for (auto key :
       {"durationUs", "width", "height", "sampleRate", "channels", "addedAt"})
    integer(a, key);
  number(a, "fps", 0);
  flag(a, "hasAudio");
  text(a, "videoCodec");
  text(a, "audioCodec");
  if (a.contains("audioStreams")) {
    QSet<int> streams;
    for (auto raw : list(a, "audioStreams")) {
      auto s = object(raw, "音轨");
      int i = int(integer(s, "index", 0, INT_MAX));
      if (streams.contains(i))
        invalid("重复音轨编号");
      streams.insert(i);
      text(s, "name");
      text(s, "codec");
      integer(s, "sampleRate");
      integer(s, "channels");
      auto start = integer(s, "startUs", -maxTime);
      if (integer(s, "endUs", -maxTime) < start)
        invalid("音轨结束时间");
    }
  }
  return {a};
}
Clip clip(Object c, QSet<QString> &ids, const QSet<QString> &assets) {
  Clip result{c};
  unique(c, ids);
  if (!assets.contains(text(c, "assetId", true)))
    invalid("找不到引用的素材");
  for (auto key : {"timelineStartUs", "sourceInUs", "sourceOutUs"})
    number(c, key, 0, maxTime);
  if (result.out() <= result.in())
    invalid("素材出点");
  if (number(c, "speed", 0) <= 0 || !std::isfinite(result.end()) ||
      result.end() > maxTime)
    invalid("播放速度或片段长度");
  if (c.contains("sourceStreamIndex"))
    integer(c, "sourceStreamIndex", 0, INT_MAX);
  if (c.contains("audioDetached"))
    flag(c, "audioDetached");
  auto v = object(c["transform"], "transform"), a = object(c["audio"], "audio");
  for (auto key : {"x", "y", "rotation"})
    property(v, key);
  property(v, "scale", std::numeric_limits<double>::denorm_min());
  property(v, "opacity", 0, 1);
  property(a, "gain", 0, 2);
  property(a, "pan", -1, 1);
  QSet<QString> effects;
  for (auto f : list(c, "effects")) {
    auto effect = object(f, "效果");
    unique(effect, effects);
    text(effect, "effectId", true);
    flag(effect, "enabled");
    parameters(effect);
  }
  for (auto key : {"inTransition", "outTransition"}) {
    if (!c.contains(key))
      invalid(key);
    if (c[key].isNull())
      continue;
    auto tr = object(c[key], key);
    text(tr, "transitionId", true);
    integer(tr, "durationUs");
    parameters(tr);
  }
  return result;
}
Project decode(Object envelope) {
  if (envelope["format"] != format || envelope["version"] != 1)
    invalid("文件格式或版本");
  auto d = object(envelope.take("document"), "document");
  if (d["version"] != 2)
    invalid("文档版本");
  Project project;
  project.envelope = envelope;
  project.name = text(d, "name");
  auto active = text(d, "activeSequenceId", true);
  QSet<QString> assets, sequences, tracks, clips;
  for (auto v : list(d, "assets"))
    project.assets.append(asset(object(v, "素材"), assets));
  for (auto item : list(d, "sequences")) {
    auto obj = object(item, "序列");
    Sequence s;
    s.id = unique(obj, sequences);
    if (active == s.id)
      project.active = int(project.sequences.size());
    s.name = text(obj, "name");
    s.width = int(integer(obj, "width", 1, INT_MAX));
    s.height = int(integer(obj, "height", 1, INT_MAX));
    s.fps = number(obj, "fps", 0);
    if (s.fps <= 0 || !std::isfinite(1e6 / s.fps))
      invalid("帧率");
    for (auto v : list(obj, "tracks")) {
      auto t = object(v, "轨道");
      Track track;
      track.id = unique(t, tracks);
      track.name = text(t, "name");
      track.video = isVideo(t);
      track.muted = flag(t, "muted");
      track.solo = flag(t, "solo");
      track.locked = flag(t, "locked");
      track.height = number(t, "height", 0);
      if (track.height == 0)
        invalid("轨道高度");
      for (auto c : list(t, "clips"))
        track.clips.append(clip(object(c, "片段"), clips, assets));
      t.remove("clips");
      track.extra = t;
      s.tracks.append(track);
    }
    obj.remove("tracks");
    s.extra = obj;
    project.sequences.append(s);
  }
  if (!sequences.contains(active))
    invalid("找不到当前序列");
  d.remove("sequences");
  d.remove("assets");
  project.extra = d;
  return project;
}
} // namespace
QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
Project Project::create() {
  Project p;
  p.name = "未命名工程";
  p.sequences.append(Sequence::create("主序列"));
  return p;
}
const Asset *Project::find(const QString &id) const {
  for (auto &a : assets)
    if (a.id() == id)
      return &a;
  return nullptr;
}
Project parse(QByteArray bytes) {
  if (bytes.size() > maxBytes)
    invalid("文件超过 64 MiB");
  QJsonParseError error;
  auto doc = QJsonDocument::fromJson(bytes, &error);
  if (error.error != QJsonParseError::NoError || !doc.isObject())
    invalid("JSON 文件头");
  return decode(doc.object());
}
QByteArray serialize(const Project &project) {
  if (project.active < 0 || project.active >= project.sequences.size())
    invalid("当前序列");
  QJsonArray assets, sequences;
  for (auto &a : project.assets)
    assets.append(a.data);
  for (auto &s : project.sequences) {
    QJsonArray tracks;
    for (auto &t : s.tracks) {
      auto track = t.extra;
      QJsonArray clips;
      for (auto &c : t.clips)
        clips.append(c.data);
      track["clips"] = clips;
      track["id"] = t.id;
      track["name"] = t.name;
      track["kind"] = t.video ? "video" : "audio";
      track["height"] = t.height;
      track["muted"] = t.muted;
      track["locked"] = t.locked;
      track["solo"] = t.solo;
      tracks.append(track);
    }
    auto seq = s.extra;
    seq["id"] = s.id;
    seq["name"] = s.name;
    seq["width"] = s.width;
    seq["height"] = s.height;
    seq["fps"] = s.fps;
    seq["tracks"] = tracks;
    sequences.append(seq);
  }
  auto d = project.extra;
  d["assets"] = assets;
  d["sequences"] = sequences;
  d["version"] = 2;
  d["name"] = project.name;
  d["activeSequenceId"] = project.sequence().id;
  auto envelope = project.envelope;
  envelope["format"] = format;
  envelope["version"] = 1;
  envelope["document"] = d;
  decode(envelope);
  auto bytes = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
  if (bytes.size() > maxBytes)
    invalid("文件超过 64 MiB");
  return bytes;
}
Project read(const QUrl &url, QByteArray *original) {
  auto bytes = fang::read(url, {"jian"}, maxBytes);
  auto project = parse(bytes);
  if (original)
    *original = std::move(bytes);
  return project;
}
QByteArray write(const QUrl &url, const Project &p,
                 const QByteArray &expected) {
  auto bytes = serialize(p);
  parse(bytes);
  QFileInfo target(fang::localPath(url, {"jian"}));
  if (target.isSymLink())
    invalid("请选择真实工程路径，不能替换符号链接");
  auto store = [](const QFileInfo &file, const QByteArray &data) {
    ye::OutputTransaction out(file.filesystemFilePath());
    out.write({reinterpret_cast<const uint8_t *>(data.constData()),
               size_t(data.size())});
    out.commit();
  };
  if (!target.exists()) {
    if (!expected.isEmpty())
      invalid("工程已移走，请另存一份");
    store(target, bytes);
    return bytes;
  }
  for (auto &a : p.assets)
    if (target == QFileInfo(a.path()))
      invalid("工程文件不能覆盖素材");
  auto old = fang::read(url, {"jian"}, maxBytes);
  if (!expected.isEmpty() && old != expected)
    invalid("磁盘上的工程已有改动，请另存一份");
  if (old == bytes)
    return bytes;
  // Keep the original pre-migration version. Never replace a prior backup.
  const QFileInfo backup(target.filePath() + ".bak");
  if (!backup.exists() && !backup.isSymLink())
    store(backup, old);
  if (fang::read(url, {"jian"}, maxBytes) != old)
    invalid("工程正由其他程序修改，请另存一份");
  fang::save(url, {"jian"}, bytes);
  return bytes;
}
} // namespace jian
