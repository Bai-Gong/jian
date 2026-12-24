#include "studio.hpp"
#include <QDateTime>
#include <QFileInfo>
#include <QSettings>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <fang/files.hpp>
namespace jian {
namespace {
constexpr auto recentKey = "projects/recent";
void require(bool ok, const char *what) {
  if (!ok)
    throw std::invalid_argument(what);
}
QString localName(const QUrl &path) {
  return QFileInfo(path.toLocalFile()).fileName();
}
} // namespace
Studio::Studio(QObject *p) : QObject(p) {
  for (auto record : QSettings().value(recentKey).toList()) {
    auto map = record.toMap();
    if (!map["url"].toUrl().isLocalFile() || map["name"].toString().isEmpty())
      continue;
    recents.append(map);
    if (recents.size() >= 12)
      break;
  }
  connect(&player, &Preview::warning, this, &Studio::notice);
  redraw.setSingleShot(true);
  redraw.setInterval(32);
  connect(&redraw, &QTimer::timeout, this, [this] {
    if (gesture)
      updatePreview();
  });
  timer.setInterval(90);
  connect(&timer, &QTimer::timeout, this, &Studio::progressed);
  connect(&watcher, &QFutureWatcher<Result>::finished, this, [this] {
    timer.stop();
    auto result = watcher.result();
    if (task->cancel.load() && operation != "导出 MP4")
      result.cancelled = true;
    auto apply = std::move(accept);
    operation.clear();
    task.reset();
    emit jobChanged();
    emit progressed();
    if (result.cancelled) {
      emit notice("操作已取消");
      return;
    }
    if (!result.error.isEmpty()) {
      emit failed(result.error);
      return;
    }
    auto warning = result.warning;
    apply(std::move(result));
    if (!warning.isEmpty())
      emit notice(warning);
  });
}
Studio::~Studio() {
  if (task)
    task->cancel = true;
  watcher.waitForFinished();
}
void Studio::begin(QString name,
                   std::function<void(Result &, const ye::Job &)> work,
                   std::function<void(Result)> apply) {
  if (busy())
    return;
  endDrag();
  player.pause();
  operation = name;
  task = std::make_shared<Task>();
  accept = std::move(apply);
  watcher.setFuture(QtConcurrent::run([token = task, work = std::move(work)] {
    Result result;
    try {
      ye::Job job{&token->cancel, [&](int64_t n, int64_t total) {
                    token->fraction =
                        total > 0 ? std::clamp(double(n) / total, 0., 1.) : 0.;
                  }};
      job.check();
      work(result, job);
    } catch (const ye::Cancelled &) {
      result.cancelled = true;
    } catch (const std::exception &e) {
      result.error = QString::fromUtf8(e.what());
    }
    return result;
  }));
  timer.start();
  emit jobChanged();
  emit progressed();
}
void Studio::cancel() {
  if (canCancel()) {
    task->cancel = true;
    emit jobChanged();
  }
}
void Studio::forget(int i) {
  if (i < 0 || i >= recents.size())
    return;
  recents.removeAt(i);
  QSettings().setValue(recentKey, recents);
  emit recentsChanged();
}
void Studio::remember() {
  if (path.isEmpty())
    return;
  recents.removeIf([&](const QVariant &value) {
    return value.toMap()["url"].toUrl() == path;
  });
  recents.prepend(QVariantMap{
      {"url", path},
      {"path", path.toLocalFile()},
      {"name", localName(path)},
      {"date", QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm")}});
  while (recents.size() > 12)
    recents.removeLast();
  QSettings().setValue(recentKey, recents);
  emit recentsChanged();
}
void Studio::updatePreview(bool retain) {
  if (editing)
    player.install(state.doc, state.sources, retain ? player.position() : 0,
                   retain);
  else
    player.clear();
}
void Studio::install(State next, QUrl file, QByteArray bytes, bool open) {
  redraw.stop();
  gesture.reset();
  past.clear();
  future.clear();
  editing = open;
  state = std::move(next);
  path = file;
  original = std::move(bytes);
  state.revision = ++revision;
  savedRevision = revision;
  if (!state.doc.assets.isEmpty())
    state.asset = 0;
  clean();
  remember();
  updatePreview(false);
  emit mediaChanged();
  emit changed();
  emit installed();
}
void Studio::create() {
  if (!busy())
    install({}, {}, {}, true);
}
void Studio::closeProject() {
  if (!busy())
    install({}, {}, {}, false);
}
void Studio::openProject(QUrl url) {
  begin(
      "打开工程",
      [url](Result &r, const ye::Job &job) {
        r.url = url;
        r.doc = read(url, &r.bytes);
        r.sources = loadSources(r.doc, job);
        job.check();
        int missing = 0;
        for (auto &entry : std::as_const(r.sources))
          if (!entry.error.isEmpty())
            ++missing;
        if (missing)
          r.warning =
              QString("有 %1 个素材无法读取，已保留原引用").arg(missing);
      },
      [this](Result r) {
        State s;
        s.doc = std::move(r.doc);
        s.sources = std::move(r.sources);
        install(std::move(s), r.url, std::move(r.bytes), true);
      });
}
void Studio::save(QUrl url) {
  if (!editing || busy())
    return;
  endDrag();
  if (url.isEmpty())
    url = path;
  if (url.isEmpty()) {
    emit failed("请选择工程保存位置");
    return;
  }
  begin(
      "保存工程",
      [url, doc = state.doc, expected = url == path ? original : QByteArray{}](
          Result &r, const ye::Job &) {
        r.url = url;
        r.bytes = write(url, doc, expected);
      },
      [this](Result r) {
        path = r.url;
        original = std::move(r.bytes);
        savedRevision = state.revision;
        remember();
        emit changed();
        emit saved();
      });
}
void Studio::importFiles(QList<QUrl> urls) {
  if (urls.isEmpty() || busy() || !editing)
    return;
  begin(
      "导入素材",
      [urls](Result &r, const ye::Job &job) {
        QStringList failures;
        int i = 0;
        for (auto url : urls) {
          job.check();
          try {
            auto source = loadSource(fang::localPath(url), job);
            r.doc.assets.append(source.asset);
            r.sources.insert(source.asset.id(), source);
          } catch (const ye::Cancelled &) {
            throw;
          } catch (const std::exception &e) {
            failures.append(localName(url) + " · " +
                            QString::fromUtf8(e.what()));
          }
          job.report(++i, urls.size());
        }
        if (r.doc.assets.isEmpty())
          throw std::runtime_error(failures.join("\n").toStdString());
        if (!failures.isEmpty())
          r.warning = QString("%1 个素材导入失败   %2")
                          .arg(failures.size())
                          .arg(failures.first());
      },
      [this](Result r) {
        State next = state;
        next.selected.clear();
        next.asset = int(next.doc.assets.size());
        next.doc.assets.append(r.doc.assets);
        next.sources.insert(r.sources);
        commit(std::move(next), true);
      });
}
void Studio::exportVideo(QUrl url) {
  if (!editing || busy() || url.isEmpty())
    return;
  endDrag();
  begin(
      "导出 MP4",
      [url, doc = state.doc, lib = state.sources](Result &r,
                                                  const ye::Job &job) {
        publish(doc, lib, url, job);
        r.url = url;
      },
      [this](Result r) { emit notice("已导出  " + r.url.toLocalFile()); });
}
void Studio::clean() {
  auto &s = state.doc.sequence();
  if (state.track >= s.tracks.size() || state.track < 0)
    state.track = s.tracks.isEmpty() ? -1 : 0;
  if (state.asset >= state.doc.assets.size() || state.asset < 0)
    state.asset = -1;
  state.selected.removeIf([&](const QString &id) { return !s.find(id); });
}
void Studio::commit(State next, bool sourcesChanged) {
  if (busy() || !editing)
    return;
  player.pause();
  bool switched = next.doc.active != state.doc.active;
  past.append(state);
  if (past.size() > 64)
    past.removeFirst();
  future.clear();
  state = std::move(next);
  state.revision = ++revision;
  clean();
  updatePreview(!switched);
  if (sourcesChanged)
    emit mediaChanged();
  emit changed();
}
void Studio::change(std::function<void(State &)> edit) {
  if (!editing || busy())
    return;
  endDrag();
  try {
    auto next = state;
    edit(next);
    commit(std::move(next));
  } catch (const std::exception &e) {
    emit notice(QString::fromUtf8(e.what()));
  }
}
void Studio::undoRedo(bool forward) {
  if (!editing || busy())
    return;
  endDrag();
  auto &from = forward ? future : past;
  auto &to = forward ? past : future;
  if (from.isEmpty())
    return;
  to.append(state);
  state = from.takeLast();
  clean();
  updatePreview(state.doc.active == to.back().doc.active);
  emit mediaChanged();
  emit changed();
}
const Clip *Studio::current() const {
  if (state.selected.isEmpty())
    return nullptr;
  return state.doc.sequence().find(state.selected.front());
}
int Studio::rowFor(const QString &id) const {
  for (int i = 0; i < state.doc.assets.size(); i++)
    if (state.doc.assets[i].id() == id)
      return i;
  return -1;
}
QImage Studio::poster(QString id) const {
  return state.sources.value(id).poster;
}
void Studio::selectAsset(int index) {
  if (index < 0 || index >= state.doc.assets.size() || busy())
    return;
  endDrag();
  state.asset = index;
  state.selected.clear();
  emit changed();
}
void Studio::selectTrack(int index) {
  if (index < 0 || index >= state.doc.sequence().tracks.size() || busy())
    return;
  endDrag();
  state.track = index;
  state.selected.clear();
  emit changed();
}
void Studio::selectClip(QString id, bool toggle) {
  if (!editing || busy())
    return;
  endDrag();
  auto &s = std::as_const(state.doc).sequence();
  auto clip = s.find(id);
  if (!toggle)
    state.selected.clear();
  if (clip) {
    if (toggle && state.selected.contains(id))
      state.selected.removeOne(id);
    else
      state.selected.prepend(id);
  }
  if (auto c = current()) {
    state.track = s.trackOf(c->id());
    state.asset = rowFor(c->asset());
  }
  emit changed();
}
void Studio::selectAll() {
  if (!editing || busy())
    return;
  endDrag();
  state.selected.clear();
  for (auto &t : std::as_const(state.doc).sequence().tracks)
    for (auto &c : t.clips)
      state.selected.append(c.id());
  if (auto c = current())
    state.track = state.doc.sequence().trackOf(c->id());
  emit changed();
}
void Studio::insert(int index, qint64 time) {
  if (index < 0 || index >= state.doc.assets.size())
    return;
  change([&](State &n) {
    auto &s = n.doc.sequence();
    auto id =
        s.insert(n.doc.assets.at(index), time < 0 ? player.position() : time)
            .first();
    n.selected = {id};
    n.track = s.trackOf(id);
    n.asset = index;
  });
}
void Studio::removeAsset(int index) {
  if (busy() || !editing || index < 0 || index >= state.doc.assets.size())
    return;
  endDrag();
  auto n = state;
  auto id = n.doc.assets.at(index).id();
  for (auto &s : std::as_const(n.doc.sequences))
    for (auto &t : s.tracks)
      for (auto &c : t.clips)
        if (c.asset() == id) {
          emit notice("该素材仍在序列中使用，请先移除相关片段");
          return;
        }
  n.doc.assets.removeAt(index);
  n.sources.remove(id);
  if (n.asset >= index)
    --n.asset;
  commit(std::move(n), true);
}
void Studio::move(QString id, int track, qint64 position) {
  change([&](State &n) {
    n.doc.sequence().move(id, track, position);
    n.track = track;
    n.selected = {id};
  });
}
void Studio::trim(QString id, qint64 first, qint64 last) {
  change([&](State &n) {
    auto &s = n.doc.sequence();
    auto &c = s.editable(id);
    c.trim(std::max(c.start(), double(first)), std::min(c.end(), double(last)));
    n.track = s.trackOf(id);
    n.selected = {id};
  });
}
void Studio::split(bool all) {
  change([&](State &n) {
    QSet<QString> ids(n.selected.cbegin(), n.selected.cend());
    auto count = n.doc.sequence().split(ids, player.position(), all);
    require(count > 0, "请把播放头移到未锁定片段的中间");
  });
}
void Studio::erase() {
  if (state.selected.isEmpty())
    return;
  change([](State &n) {
    QSet<QString> ids(n.selected.cbegin(), n.selected.cend());
    require(n.doc.sequence().erase(ids) > 0, "所选片段已锁定");
    n.selected.clear();
  });
}
void Studio::addTrack(bool video) {
  change([&](State &n) {
    n.track = n.doc.sequence().addTrack(video);
    n.selected.clear();
  });
}
void Studio::trackAction(int i, QString command) {
  change([&](State &n) {
    auto &tracks = n.doc.sequence().tracks;
    require(i >= 0 && i < tracks.size(), "找不到轨道");
    auto &t = tracks[i];
    if (command == "lock")
      t.locked = !t.locked;
    else if (command == "mute")
      t.muted = !t.muted;
    else if (command == "solo" && !t.video)
      t.solo = !t.solo;
    else if (command == "remove") {
      require(!t.locked, "轨道已锁定");
      tracks.removeAt(i);
      n.track = std::min(i, int(tracks.size()) - 1);
      n.selected.clear();
      return;
    } else
      throw std::invalid_argument("不支持的轨道操作");
    if (n.track != i)
      n.selected.clear();
    n.track = i;
  });
}
void Studio::editTrack(int i, QString name, double height) {
  change([&](State &n) {
    auto &tracks = n.doc.sequence().tracks;
    require(i >= 0 && i < tracks.size() && std::isfinite(height), "无效的轨道");
    auto &t = tracks[i];
    t.height = std::clamp(height, 44., 240.);
    if (!name.trimmed().isEmpty())
      t.name = name.trimmed().left(128);
  });
}
void Studio::configure(QString name, QString sequenceName, int width,
                       int height, double fps) {
  change([&](State &n) {
    require(!name.trimmed().isEmpty() && !sequenceName.trimmed().isEmpty(),
            "请填写工程和序列名称");
    require(width >= 2 && width <= 8192 && height >= 2 && height <= 8192 &&
                !(width % 2) && !(height % 2),
            "宽高须为 2 到 8192 的偶数");
    require(std::isfinite(fps) && fps >= 1 && fps <= 240,
            "帧率应在 1 到 240 之间");
    auto &s = n.doc.sequence();
    s.width = width;
    s.height = height;
    s.fps = fps;
    s.name = sequenceName.trimmed();
    n.doc.name = name.trimmed();
  });
}
void Studio::chooseSequence(int i) {
  if (i < 0 || i >= state.doc.sequences.size() || i == state.doc.active)
    return;
  change([&](State &n) {
    n.doc.active = i;
    n.selected.clear();
    n.track = 0;
  });
}
void Studio::addSequence(QString name) {
  change([&](State &n) {
    auto &s = n.doc.sequences;
    if (name.trimmed().isEmpty())
      name = QString("序列 %1").arg(s.size() + 1);
    s.append(Sequence::create(name.trimmed()));
    n.doc.active = int(s.size()) - 1;
    n.track = 0;
    n.selected.clear();
  });
}
void Studio::setValue(QString key, double value) {
  change([&](State &n) {
    auto &c = n.doc.sequence().editable(n.selected.value(0));
    c.set(key, value, qRound64(player.position() - c.start()));
  });
}
void Studio::toggleKey(QString key) {
  change([&](State &n) {
    auto &c = n.doc.sequence().editable(n.selected.value(0));
    c.toggleKey(key, qRound64(player.position() - c.start()));
  });
}
QVariantMap Studio::parameters(qint64 position) const {
  QVariantMap result;
  auto clip = current();
  if (!clip)
    return result;
  auto time = std::clamp<qint64>(qRound64(position - clip->start()), 0,
                                 qRound64(clip->length()));
  for (auto name : {"x", "y", "scale", "rotation", "opacity", "gain", "pan"}) {
    auto p = clip->parameter(name);
    auto keys = p["keyframes"].toArray();
    bool exact = false;
    qint64 previous = -1, next = -1;
    for (auto raw : keys) {
      qint64 at = raw.toObject()["tUs"].toInteger();
      if (at == time)
        exact = true;
      if (at < time)
        previous = qRound64(clip->start() + at);
      if (at > time && next < 0)
        next = qRound64(clip->start() + at);
    }
    result[name] = QVariantMap{{"value", clip->value(name, time)},
                               {"animated", p["kind"] == "keyframed"},
                               {"count", keys.size()},
                               {"exact", exact},
                               {"previous", previous},
                               {"next", next}};
  }
  return result;
}
void Studio::beginDrag(QString tool) {
  if (!editing || busy() || gesture || !current())
    return;
  auto c = current();
  auto &s = std::as_const(state.doc).sequence();
  auto index = s.trackOf(c->id());
  if (index < 0 || !s.tracks[index].video || s.tracks[index].locked ||
      player.position() < c->start() || player.position() >= c->end())
    return;
  if (tool != "move" && tool != "scale" && tool != "rotate")
    return;
  player.pause();
  auto at = qRound64(player.position() - c->start());
  gesture = Drag{state,
                 c->id(),
                 tool,
                 c->value("x", at),
                 c->value("y", at),
                 c->value("scale", at),
                 c->value("rotation", at),
                 at};
}
void Studio::drag(double dx, double dy) {
  if (!gesture || !std::isfinite(dx) || !std::isfinite(dy))
    return;
  try {
    auto &g = *gesture;
    auto next = g.before;
    auto &c = next.doc.sequence().editable(g.id);
    if (g.tool == "move") {
      c.set("x", g.x + dx, g.at);
      c.set("y", g.y + dy, g.at);
    } else if (g.tool == "scale")
      c.set("scale",
            std::clamp(g.scale * std::exp((dx - dy) / 500), .001, 1000.), g.at);
    else
      c.set("rotation", g.rotation + dx * .5, g.at);
    state = std::move(next);
    if (!redraw.isActive())
      redraw.start();
    emit changed();
  } catch (const std::exception &e) {
    endDrag(false);
    emit notice(QString::fromUtf8(e.what()));
  }
}
void Studio::endDrag(bool keep) {
  if (!gesture)
    return;
  redraw.stop();
  auto next = state;
  state = std::move(gesture->before);
  gesture.reset();
  auto clip = current();
  if (keep && clip && next.doc.sequence().find(clip->id())->data != clip->data)
    commit(std::move(next));
  else {
    updatePreview();
    emit changed();
  }
}
QVariantMap Studio::info() const {
  const auto &p = state.doc;
  auto &s = p.sequence();
  QVariantList assets, tracks, seqs;
  for (auto &seq : p.sequences)
    seqs.append(seq.name);
  for (auto &a : p.assets) {
    auto source = state.sources.constFind(a.id());
    auto &d = a.data;
    QString resolution;
    if (a.kind() == "audio")
      resolution = QString("%1 kHz · %2 声道")
                       .arg(d["sampleRate"].toInt() / 1000.)
                       .arg(d["channels"].toInt());
    else
      resolution =
          QString("%1 × %2").arg(d["width"].toInt()).arg(d["height"].toInt());
    assets.append(QVariantMap{{"id", a.id()},
                              {"name", QFileInfo(a.path()).fileName()},
                              {"path", a.path()},
                              {"kind", a.kind()},
                              {"resolution", resolution},
                              {"audio", a.audio()},
                              {"streams", a.streams().size()},
                              {"fps", d["fps"].toDouble()},
                              {"duration", timecode(a.length())},
                              {"issue", source == state.sources.cend()
                                            ? QString("缺少素材")
                                            : source->error}});
  }
  for (auto &t : s.tracks)
    tracks.append(QVariantMap{{"id", t.id},
                              {"name", t.name},
                              {"video", t.video},
                              {"count", t.clips.size()},
                              {"muted", t.muted},
                              {"solo", t.solo},
                              {"locked", t.locked},
                              {"height", t.height}});
  QVariantMap selected;
  if (auto c = current()) {
    auto a = p.find(c->asset());
    auto row = s.trackOf(c->id());
    selected = {
        {"id", c->id()},
        {"name", a ? QFileInfo(a->path()).fileName() : QString()},
        {"video", s.tracks[row].video},
        {"locked", s.tracks[row].locked},
        {"audio", !s.tracks[row].video || (!c->detached() && a && a->audio())},
        {"track", row},
        {"start", c->start()},
        {"end", c->end()},
        {"sourceIn", c->in()},
        {"sourceOut", c->out()},
        {"speed", c->speed()},
        {"stream", c->stream()},
        {"duration", timecode(qRound64(c->length()))}};
  }
  return {{"file", path.isEmpty() ? p.name : localName(path)},
          {"path", path.toLocalFile()},
          {"name", p.name},
          {"assets", assets},
          {"asset", state.asset},
          {"sequences", seqs},
          {"sequence", p.active},
          {"sequenceName", s.name},
          {"width", s.width},
          {"height", s.height},
          {"fps", s.fps},
          {"tracks", tracks},
          {"track", state.track},
          {"selection", selected},
          {"selected", state.selected.size()},
          {"undo", !past.isEmpty()},
          {"redo", !future.isEmpty()}};
}
} // namespace jian
