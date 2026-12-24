#pragma once
#include "media.hpp"
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QTimer>
#include <ye/device.hpp>
namespace jian {
QString timecode(qint64 us);
class Preview : public QObject {
  Q_OBJECT
  Q_PROPERTY(QImage frame READ frame NOTIFY displayed)
  Q_PROPERTY(QString error READ error NOTIFY displayed)
  Q_PROPERTY(qint64 position READ position NOTIFY moved)
  Q_PROPERTY(QString clock READ clock NOTIFY moved)
  Q_PROPERTY(qint64 duration READ duration NOTIFY moved)
  Q_PROPERTY(QString total READ total NOTIFY moved)
  Q_PROPERTY(bool playing READ playing NOTIFY moved)
  Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY moved)
  Q_PROPERTY(bool ready READ ready NOTIFY displayed)
  struct Cache {
    Project project;
    Library sources;
    std::unique_ptr<ye::TimelineRenderer> video;
    std::shared_ptr<const ye::Timeline> spec;
    explicit Cache(Project p, Library s)
        : project(std::move(p)), sources(std::move(s)) {}
  };
  struct Picture {
    QImage image;
    QString error;
  };
  struct Sound {
    ye::Audio audio{};
    QString error;
  };
  using Cancel = std::shared_ptr<std::atomic_bool>;
  Cancel pictureCancel, soundCancel;
  std::shared_ptr<Cache> cache;
  std::shared_ptr<const ye::Timeline> validated;
  QFutureWatcher<Picture> images;
  QFutureWatcher<Sound> blocks;
  bool decoding = false, mixing = false, pending = false, running = false,
       started = false, hasSound = false, canPlay = false;
  std::shared_ptr<ye::TimelineRenderer> mixer;
  qint64 origin = 0, now = 0, length = 0, nextSample = 0, endSample = 0,
         baseSample = 0;
  qint64 requested = -1, working = -1;
  QElapsedTimer elapsed, lastAudio;
  QTimer timer;
  bool silent = false;
  QImage front;
  QString issue;
  ye::PcmDevice device;
  void request(bool interrupt);
  void render();
  void feed();
  void tick();
  void reset();
  void fail(QString text);

public:
  explicit Preview(QObject *parent = nullptr);
  ~Preview() override;
  void install(const Project &p, const Library &sources, qint64 position,
               bool retainFrame = false);
  void clear();
  QImage frame() const { return front; }
  QString error() const { return issue; }
  qint64 position() const { return now; }
  qint64 duration() const { return length; }
  QString clock() const { return timecode(now); }
  QString total() const { return timecode(length); }
  bool playing() const { return running; }
  bool muted() const { return silent; }
  void setMuted(bool);
  bool ready() const { return canPlay; }
  Q_INVOKABLE void seek(qint64 us);
  Q_INVOKABLE void step(int frames);
  Q_INVOKABLE void play();
  Q_INVOKABLE void pause();
signals:
  void moved();
  void displayed();
  void warning(QString text);
};
} // namespace jian
