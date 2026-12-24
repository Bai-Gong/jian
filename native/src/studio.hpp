#pragma once
#include "preview.hpp"
namespace jian {
class Studio : public QObject {
  Q_OBJECT
  Q_PROPERTY(jian::Preview *preview READ preview CONSTANT)
  Q_PROPERTY(QVariantMap info READ info NOTIFY changed)
  Q_PROPERTY(QVariantList recent READ recent NOTIFY recentsChanged)
  Q_PROPERTY(bool opened READ opened NOTIFY changed)
  Q_PROPERTY(bool modified READ modified NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY jobChanged)
  Q_PROPERTY(QString job READ job NOTIFY jobChanged)
  Q_PROPERTY(double progress READ progress NOTIFY progressed)
  Q_PROPERTY(bool canCancel READ canCancel NOTIFY jobChanged)
  struct State {
    Project doc = Project::create();
    Library sources;
    quint64 revision = 0;
    int track = 0, asset = -1;
    QStringList selected;
  };
  State state;
  QList<State> past, future;
  QUrl path;
  QByteArray original;
  quint64 revision = 0, savedRevision = 0;
  bool editing = false;
  Preview player;
  QVariantList recents;
  struct Result {
    Project doc;
    Library sources;
    QByteArray bytes;
    QString error, warning;
    QUrl url;
    bool cancelled = false;
  };
  struct Task {
    std::atomic_bool cancel = false;
    std::atomic<double> fraction = 0;
  };
  std::shared_ptr<Task> task;
  std::function<void(Result)> accept;
  QFutureWatcher<Result> watcher;
  QTimer timer, redraw;
  QString operation;
  struct Drag {
    State before;
    QString id, tool;
    double x, y, scale, rotation;
    qint64 at;
  };
  std::optional<Drag> gesture;
  void begin(QString name, std::function<void(Result &, const ye::Job &)> work,
             std::function<void(Result)> apply);
  void install(State next, QUrl file, QByteArray bytes, bool opened);
  void remember();
  void clean();
  void commit(State next, bool sourcesChanged = false);
  void change(std::function<void(State &)> edit);
  void undoRedo(bool forward);
  const Clip *current() const;
  int rowFor(const QString &) const;
  void updatePreview(bool retain = true);

public:
  explicit Studio(QObject *parent = nullptr);
  ~Studio() override;
  Preview *preview() { return &player; }
  const Project &project() const { return state.doc; }
  const Library &library() const { return state.sources; }
  const QStringList &selected() const { return state.selected; }
  int activeTrack() const { return state.track; }
  int activeAsset() const { return state.asset; }
  bool opened() const { return editing; }
  bool busy() const { return !operation.isEmpty(); }
  bool modified() const { return editing && state.revision != savedRevision; }
  QString job() const { return operation; }
  bool canCancel() const {
    return busy() && operation != "保存工程" && task && !task->cancel.load();
  }
  double progress() const { return task ? task->fraction.load() : 0.; }
  QVariantMap info() const;
  QVariantList recent() const { return recents; }
  Q_INVOKABLE void forget(int index);
  Q_INVOKABLE void openProject(QUrl url);
  Q_INVOKABLE void create();
  Q_INVOKABLE void closeProject();
  Q_INVOKABLE void save(QUrl file = {});
  Q_INVOKABLE void importFiles(QList<QUrl> urls);
  Q_INVOKABLE void exportVideo(QUrl file);
  Q_INVOKABLE void cancel();
  Q_INVOKABLE QImage poster(QString assetId) const;
  Q_INVOKABLE void selectAsset(int index);
  Q_INVOKABLE void selectTrack(int track);
  Q_INVOKABLE void selectClip(QString id, bool toggle = false);
  Q_INVOKABLE void selectAll();
  Q_INVOKABLE void insert(int index, qint64 time = -1);
  Q_INVOKABLE void removeAsset(int index);
  Q_INVOKABLE void move(QString id, int track, qint64 time);
  Q_INVOKABLE void trim(QString id, qint64 first, qint64 last);
  Q_INVOKABLE void split(bool all = false);
  Q_INVOKABLE void erase();
  Q_INVOKABLE void addTrack(bool video);
  Q_INVOKABLE void trackAction(int index, QString command);
  Q_INVOKABLE void editTrack(int index, QString name, double height);
  Q_INVOKABLE void configure(QString projectName, QString sequenceName,
                             int width, int height, double fps);
  Q_INVOKABLE void chooseSequence(int index);
  Q_INVOKABLE void addSequence(QString name);
  Q_INVOKABLE void setValue(QString key, double value);
  Q_INVOKABLE void toggleKey(QString key);
  Q_INVOKABLE QVariantMap parameters(qint64 position) const;
  Q_INVOKABLE void undo() { undoRedo(false); }
  Q_INVOKABLE void redo() { undoRedo(true); }
  Q_INVOKABLE void beginDrag(QString tool);
  Q_INVOKABLE void drag(double dx, double dy);
  Q_INVOKABLE void endDrag(bool commit = true);
signals:
  void changed();
  void mediaChanged();
  void installed();
  void jobChanged();
  void progressed();
  void saved();
  void recentsChanged();
  void notice(QString message);
  void failed(QString message);
};
} // namespace jian
