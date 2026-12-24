#include "project.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace jian {
namespace {
QString group(const QString &key) {
  if (key == "gain" || key == "pan")
    return "audio";
  if (key == "x" || key == "y" || key == "rotation" || key == "scale" ||
      key == "opacity")
    return "transform";
  throw std::invalid_argument("未知片段属性");
}
QJsonObject fixed(double v) { return {{"kind", "static"}, {"value", v}}; }
QJsonObject keyframe(qint64 time, double v) {
  return {{"tUs", time}, {"easing", "linear"}, {"value", v}};
}
void put(Clip &c, const QString &key, const QJsonObject &p) {
  auto name = group(key);
  auto obj = c.data[name].toObject();
  obj[key] = p;
  c.data[name] = obj;
}
double safe(double v) {
  if (!std::isfinite(v) || v < 0 || v > maxTime)
    throw std::invalid_argument("时间超出范围");
  return v;
}
void checkKeys(const QJsonArray &keys) {
  qint64 last = -1;
  for (auto e : keys) {
    auto k = e.toObject();
    if (k["easing"] != "linear" || k["tUs"].toInteger() <= last)
      throw std::invalid_argument("该关键帧曲线不能安全编辑");
    last = k["tUs"].toInteger();
  }
}
} // namespace
Clip Clip::create(const QString &asset, double start, double length) {
  QJsonObject transform{{"x", fixed(0)},
                        {"y", fixed(0)},
                        {"rotation", fixed(0)},
                        {"scale", fixed(1)},
                        {"opacity", fixed(1)}};
  QJsonObject audio{{"gain", fixed(1)}, {"pan", fixed(0)}};
  safe(start + length);
  if (length <= 0)
    throw std::invalid_argument("无法插入空片段");
  return {QJsonObject{{"id", uuid()},
                      {"assetId", asset},
                      {"timelineStartUs", safe(start)},
                      {"sourceInUs", 0},
                      {"sourceOutUs", length},
                      {"speed", 1},
                      {"transform", transform},
                      {"audio", audio},
                      {"effects", QJsonArray{}},
                      {"inTransition", QJsonValue::Null},
                      {"outTransition", QJsonValue::Null}}};
}
QJsonObject Clip::parameter(const QString &key) const {
  return data[group(key)].toObject()[key].toObject();
}
double Clip::value(const QString &key, double local) const {
  auto p = parameter(key);
  if (p["kind"] == "static")
    return p["value"].toDouble();
  auto keys = p["keyframes"].toArray();
  if (keys.isEmpty())
    return key == "scale" || key == "gain" || key == "opacity" ? 1 : 0;
  auto a = keys.first().toObject();
  if (local <= a["tUs"].toDouble())
    return a["value"].toDouble();
  for (int i = 1; i < keys.size(); i++) {
    auto b = keys[i].toObject();
    double t = a["tUs"].toDouble(), end = b["tUs"].toDouble();
    if (local <= end && end > t)
      return std::lerp(a["value"].toDouble(), b["value"].toDouble(),
                       (local - t) / (end - t));
    a = b;
  }
  return a["value"].toDouble();
}
void Clip::set(const QString &key, double v, qint64 at, bool forceKey) {
  if (!std::isfinite(v) || (key == "scale" && v <= 0) ||
      (key == "opacity" && (v < 0 || v > 1)) ||
      (key == "gain" && (v < 0 || v > 2)) || (key == "pan" && std::abs(v) > 1))
    throw std::invalid_argument("属性值超出范围");
  auto p = parameter(key);
  if (!forceKey && p["kind"] == "static") {
    p["value"] = v;
    put(*this, key, p);
    return;
  }
  auto keys = p["keyframes"].toArray();
  checkKeys(keys);
  auto time = std::clamp<qint64>(at, 0, qRound64(length()));
  int i = 0;
  while (i < keys.size() && keys[i].toObject()["tUs"].toInteger() < time)
    ++i;
  if (i < keys.size() && keys[i].toObject()["tUs"].toInteger() == time) {
    auto k = keys[i].toObject();
    k["value"] = v;
    keys[i] = k;
  } else
    keys.insert(i, keyframe(time, v));
  p["kind"] = "keyframed";
  p.remove("value");
  p["keyframes"] = keys;
  put(*this, key, p);
}
void Clip::toggleKey(const QString &name, qint64 localUs) {
  auto p = parameter(name);
  auto keys = p["keyframes"].toArray();
  checkKeys(keys);
  localUs = std::clamp<qint64>(localUs, 0, qRound64(length()));
  double v = value(name, localUs);
  for (int i = 0; i < keys.size(); i++)
    if (keys[i].toObject()["tUs"].toInteger() == localUs) {
      keys.removeAt(i);
      if (keys.isEmpty()) {
        p.remove("keyframes");
        p["kind"] = "static";
        p["value"] = v;
      } else
        p["keyframes"] = keys;
      put(*this, name, p);
      return;
    }
  set(name, v, localUs, true);
}
void Clip::trim(double first, double last) {
  if (first < start() || last > end() || last <= first)
    throw std::invalid_argument("裁剪范围应在片段内");
  if (!data["effects"].toArray().isEmpty() || !data["inTransition"].isNull() ||
      !data["outTransition"].isNull())
    throw std::invalid_argument("含效果或转场的片段暂不支持裁剪");
  double offset = first - start(), until = last - start();
  for (auto name : {"x", "y", "scale", "rotation", "opacity", "gain", "pan"}) {
    auto p = parameter(name);
    if (p["kind"] == "static")
      continue;
    auto keys = p["keyframes"].toArray();
    checkKeys(keys);
    if (keys.isEmpty())
      throw std::invalid_argument("不能裁剪空关键帧曲线");
    QJsonArray kept;
    auto begin = qRound64(offset), stop = qRound64(until),
         length = qRound64(last - first);
    if (length < 1)
      throw std::invalid_argument("片段太短");
    kept.append(keyframe(0, value(name, offset)));
    for (auto v : keys) {
      auto k = v.toObject();
      auto t = k["tUs"].toInteger();
      if (t > begin && t < stop && t - begin < length) {
        k["tUs"] = t - begin;
        kept.append(k);
      }
    }
    kept.append(keyframe(length, value(name, until)));
    p["keyframes"] = kept;
    put(*this, name, p);
  }
  double source = in(), sourceEnd = out(), oldEnd = end();
  data["sourceInUs"] = source + offset * speed();
  data["sourceOutUs"] = last == oldEnd ? sourceEnd : source + until * speed();
  data["timelineStartUs"] = first;
}
Track Track::create(bool video, QString name) {
  Track t;
  t.id = uuid();
  t.video = video;
  t.name = name;
  t.height = video ? 72 : 56;
  return t;
}
bool Track::free(double start, double end) const {
  if (locked)
    return false;
  return std::none_of(clips.cbegin(), clips.cend(), [&](auto &c) {
    return c.start() < end && c.end() > start;
  });
}
void Track::normalize() {
  std::stable_sort(clips.begin(), clips.end(),
                   [](auto &a, auto &b) { return a.start() < b.start(); });
  double end = 0;
  for (auto &c : clips) {
    if (c.start() < end)
      c.data["timelineStartUs"] = end;
    end = safe(c.end());
  }
}
Sequence Sequence::create(QString name) {
  Sequence s;
  s.name = name;
  s.id = uuid();
  s.addTrack(true);
  s.addTrack(false);
  return s;
}
double Sequence::length() const {
  double length = 0;
  for (auto &t : tracks)
    for (auto &c : t.clips)
      length = std::max(length, c.end());
  return length;
}
ye::Rational Sequence::rate() const {
  if (!std::isfinite(fps) || fps <= 0 || fps > INT_MAX)
    throw std::invalid_argument("无效的序列帧率");
  double x = fps, n0 = 0, n1 = 1, d0 = 1, d1 = 0;
  for (int i = 0; i < 24; i++) {
    auto a = std::floor(x), n = a * n1 + n0, d = a * d1 + d0;
    if (d > 1000000 || n > INT_MAX || !std::isfinite(d + n))
      break;
    n0 = n1;
    n1 = n;
    d0 = d1;
    d1 = d;
    if (std::abs(n / d - fps) < 1e-10 || x == a)
      break;
    x = 1 / (x - a);
  }
  if (n1 <= 0 || d1 <= 0)
    throw std::invalid_argument("无法表示序列帧率");
  return {qint64(n1), qint64(d1)};
}
int Sequence::addTrack(bool video) {
  QString prefix = video ? "V" : "A";
  int index = video ? 0 : int(tracks.size());
  qint64 count = 0;
  for (int i = 0; i < tracks.size(); i++) {
    auto &t = tracks.at(i);
    if (t.video != video)
      continue;
    index = i + 1;
    if (t.name.startsWith(prefix))
      count = std::max(count, qint64(t.name.mid(1).toInt()));
  }
  tracks.insert(index,
                Track::create(video, prefix + QString::number(count + 1)));
  return index;
}
int Sequence::trackOf(const QString &id) const {
  for (int i = 0; i < tracks.size(); i++)
    for (auto &c : tracks[i].clips)
      if (c.id() == id)
        return i;
  return -1;
}
const Clip *Sequence::find(const QString &id) const {
  for (auto &t : tracks)
    for (auto &c : t.clips)
      if (c.id() == id)
        return &c;
  return nullptr;
}
Clip &Sequence::editable(const QString &id) {
  int i = trackOf(id);
  if (i >= 0) {
    auto &t = tracks[i];
    if (t.locked)
      throw std::invalid_argument("轨道已锁定");
    for (auto &c : t.clips)
      if (c.id() == id)
        return c;
  }
  throw std::invalid_argument("请选择一个片段");
}
QStringList Sequence::insert(const Asset &a, qint64 start) {
  start = std::max<qint64>(0, start);
  QStringList inserted;
  auto add = [&](bool video, qint64 length, int stream = -1) {
    if (length <= 0)
      return;
    int at = -1;
    for (int i = 0; i < tracks.size(); i++) {
      auto &t = tracks.at(i);
      if (t.video == video && t.free(start, double(start) + length)) {
        at = i;
        if (!video)
          break;
      }
    }
    if (at < 0)
      at = addTrack(video);
    auto c = Clip::create(a.id(), start, length);
    if (video)
      c.data["audioDetached"] = true;
    if (stream >= 0)
      c.data["sourceStreamIndex"] = stream;
    inserted.append(c.id());
    auto &t = tracks[at];
    t.clips.append(c);
    t.normalize();
  };
  if (a.kind() != "audio")
    add(true, a.length());
  if (a.audio()) {
    if (!a.data.contains("audioStreams"))
      add(false, a.length());
    else
      for (auto item : a.streams()) {
        auto stream = item.toObject();
        add(false, std::min(a.length(), stream["endUs"].toInteger()),
            stream["index"].toInt());
      }
  }
  if (inserted.isEmpty())
    throw std::invalid_argument("素材没有可插入的有效区间");
  return inserted;
}
void Sequence::move(const QString &id, int dest, qint64 at) {
  int source = trackOf(id);
  if (source < 0 || dest < 0 || dest >= tracks.size())
    throw std::invalid_argument("找不到目标轨道");
  auto &from = tracks[source];
  auto &to = tracks[dest];
  if (from.video != to.video || from.locked || to.locked)
    throw std::invalid_argument("只能在未锁定的同类轨道间移动");
  for (int i = 0; i < from.clips.size(); i++) {
    if (from.clips.at(i).id() != id)
      continue;
    from.clips[i].data["timelineStartUs"] = safe(std::max<qint64>(0, at));
    if (dest != source)
      to.clips.append(from.clips.takeAt(i));
    to.normalize();
    return;
  }
}
int Sequence::split(const QSet<QString> &selected, qint64 at, bool all) {
  int count = 0;
  for (auto &t : tracks) {
    if (t.locked || (!all && std::none_of(t.clips.cbegin(), t.clips.cend(),
                                          [&](const auto &c) {
                                            return selected.contains(c.id());
                                          })))
      continue;
    for (int i = 0; i < t.clips.size(); i++) {
      auto c = t.clips.at(i);
      if (at <= c.start() || at >= c.end())
        continue;
      Clip left = c, right = c;
      left.trim(c.start(), at);
      right.trim(at, c.end());
      right.data["id"] = uuid();
      t.clips[i] = left;
      t.clips.insert(++i, right);
      ++count;
    }
  }
  return count;
}
int Sequence::erase(const QSet<QString> &selected) {
  int count = 0;
  for (auto &t : tracks)
    if (!t.locked)
      count += int(t.clips.removeIf(
          [&](const Clip &c) { return selected.contains(c.id()); }));
  return count;
}
} // namespace jian
