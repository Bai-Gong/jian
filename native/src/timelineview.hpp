#pragma once
#include "studio.hpp"
#include <QCache>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QThreadPool>
namespace jian {
// The GUI thread prepares snapshots during polish. paint() does no decoding,
// model mutation, or scheduling on the scene graph thread.
class TimelineView : public QQuickPaintedItem {
  Q_OBJECT
  Q_PROPERTY(
      jian::Studio *studio READ studio WRITE setStudio NOTIFY studioChanged)
  Q_PROPERTY(double zoom READ zoom NOTIFY viewChanged)
  Q_PROPERTY(double visibleWidth READ visibleWidth NOTIFY viewChanged)
  Q_PROPERTY(double visibleHeight READ visibleHeight NOTIFY viewChanged)
  Q_PROPERTY(double scrollX READ scrollX WRITE setScrollX NOTIFY viewChanged)
  Q_PROPERTY(double scrollY READ scrollY WRITE setScrollY NOTIFY viewChanged)
  Q_PROPERTY(bool dark MEMBER dark NOTIFY colorsChanged)
  Q_PROPERTY(bool contrast MEMBER contrast NOTIFY colorsChanged)
  struct Cell {
    QRectF rect;
    QImage image;
    bool loaded = false;
  };
  struct Block {
    QString id, title;
    int track;
    QRectF rect;
    bool selected, video, muted;
    QList<Cell> film;
    QList<QLineF> wave;
    QString problem;
  };
  struct Row {
    int index;
    QRectF rect;
    QString name;
    bool active, locked, muted, solo, video;
    QList<Block> blocks;
  };
  struct Request {
    QString key, asset;
    int stream = -1;
    qint64 sample = -1;
  };
  struct Answer {
    QImage thumb;
    std::shared_ptr<const ye::Waveform> wave;
  };
  struct Fetch {
    QString key;
    std::shared_ptr<std::atomic_bool> cancel;
    QFutureWatcher<Answer> *watcher;
  };
  using Wave = std::shared_ptr<const ye::Waveform>;
  QPointer<Studio> model;
  QThreadPool pool;
  QList<Fetch> active;
  QCache<QString, QImage> frames{256};
  QCache<QString, Wave> waves{64};
  QList<Row> rows;
  bool dark = false, contrast = false;
  double scale = 80, left = 0, top = 0, extent = 1, depth = 1;
  double playhead = 0;
  static constexpr int gutter = 158, ruler = 29;
  struct Drag {
    QString clip, mode;
    QPointF begin, pos;
    int track = -1, source = -1;
    double start = 0, end = 0;
    bool moved = false;
  };
  Drag drag;
  void schedule(const QList<Request> &);
  void clear();
  void invalidate();
  void scroll(double x, double y);
  int rowAt(double y) const;
  qint64 timeFor(double x) const;
  double xFor(double t) const;
  void seek(double x);
  void moved();
  void updatePolish() override;
  void geometryChange(const QRectF &, const QRectF &) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseUngrabEvent() override;
  void wheelEvent(QWheelEvent *) override;
  void hoverMoveEvent(QHoverEvent *) override;

public:
  explicit TimelineView(QQuickItem *parent = nullptr);
  ~TimelineView() override;
  Studio *studio() const { return model.data(); }
  void setStudio(Studio *);
  void paint(QPainter *) override;
  double zoom() const { return scale; }
  double visibleWidth() const;
  double visibleHeight() const;
  double scrollX() const { return left / extent; }
  double scrollY() const { return top / depth; }
  void setScrollX(double n);
  void setScrollY(double n);
  Q_INVOKABLE void magnify(double factor, double x = -1);
  Q_INVOKABLE void fit();
  Q_INVOKABLE void reveal();
  Q_INVOKABLE void resetView();
  Q_INVOKABLE qint64 positionAt(double x) const { return timeFor(x); }
  int loadedFrames() const { return int(frames.size()); }
  int loadedWaves() const { return int(waves.size()); }
signals:
  void studioChanged();
  void viewChanged();
  void colorsChanged();
};
} // namespace jian
