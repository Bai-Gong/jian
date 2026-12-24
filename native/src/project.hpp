#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QUrl>
#include <ye/time.hpp>
namespace jian {
QString uuid();
inline constexpr qint64 imageLength = 5000000;
inline constexpr double maxTime = 9007199254740991.;
struct Asset {
  QJsonObject data;
  QString id() const { return data["id"].toString(); }
  QString kind() const { return data["kind"].toString(); }
  QString path() const { return data["path"].toString(); }
  bool image() const { return kind() == "image"; }
  qint64 length() const {
    return image() ? imageLength : data["durationUs"].toInteger();
  }
  bool audio() const { return data["hasAudio"].toBool(); }
  QJsonArray streams() const { return data["audioStreams"].toArray(); }
};
struct Clip {
  QJsonObject data;
  QString id() const { return data["id"].toString(); }
  QString asset() const { return data["assetId"].toString(); }
  double start() const { return data["timelineStartUs"].toDouble(); }
  double in() const { return data["sourceInUs"].toDouble(); }
  double out() const { return data["sourceOutUs"].toDouble(); }
  double speed() const { return data["speed"].toDouble(1); }
  double length() const { return (out() - in()) / speed(); }
  double end() const { return start() + length(); }
  int stream() const { return data["sourceStreamIndex"].toInt(-1); }
  bool detached() const { return data["audioDetached"].toBool(); }
  QJsonObject parameter(const QString &property) const;
  double value(const QString &property, double localUs = 0) const;
  void set(const QString &property, double value, qint64 localUs,
           bool key = false);
  void toggleKey(const QString &property, qint64 localUs);
  void trim(double first, double last);
  static Clip create(const QString &asset, double start, double length);
};
struct Track {
  QJsonObject extra;
  QString id, name;
  bool video = true, locked = false, muted = false, solo = false;
  double height = 72;
  QList<Clip> clips;
  bool free(double start, double end) const;
  void normalize();
  static Track create(bool video, QString name);
};
struct Sequence {
  QJsonObject extra;
  QString id, name;
  int width = 1920, height = 1080;
  double fps = 30;
  QList<Track> tracks;
  double length() const;
  ye::Rational rate() const;
  int addTrack(bool video);
  int trackOf(const QString &clip) const;
  const Clip *find(const QString &clip) const;
  Clip &editable(const QString &clip);
  QStringList insert(const Asset &, qint64 start);
  void move(const QString &clip, int track, qint64 newStart);
  int split(const QSet<QString> &selected, qint64 at, bool all = false);
  int erase(const QSet<QString> &selected);
  static Sequence create(QString name);
};
struct Project {
  QJsonObject envelope, extra;
  QString name;
  QList<Asset> assets;
  QList<Sequence> sequences;
  int active = 0;
  const Asset *find(const QString &id) const;
  const Sequence &sequence() const { return sequences.at(active); }
  Sequence &sequence() { return sequences[active]; }
  static Project create();
};
Project parse(QByteArray bytes);
QByteArray serialize(const Project &project);
Project read(const QUrl &url, QByteArray *original = nullptr);
// The caller supplies the bytes it originally read when saving in place.
QByteArray write(const QUrl &, const Project &,
                 const QByteArray &expected = {});
} // namespace jian
