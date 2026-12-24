#include "timelineview.hpp"
#include <QCursor>
#include <QFileInfo>
#include <QPainter>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <cmath>
namespace jian {
TimelineView::TimelineView(QQuickItem *parent) : QQuickPaintedItem(parent) {
  setAcceptedMouseButtons(Qt::LeftButton);
  setAcceptHoverEvents(true);
  setClip(true);
  pool.setMaxThreadCount(2);
  connect(this, &TimelineView::colorsChanged, this, [this] { update(); });
}
TimelineView::~TimelineView() {
  for (auto &item : active)
    *item.cancel = true;
  pool.waitForDone();
}
void TimelineView::setStudio(Studio *s) {
  if (s == model)
    return;
  if (model) {
    disconnect(model, nullptr, this, nullptr);
    disconnect(model->preview(), nullptr, this, nullptr);
  }
  model = s;
  if (s) {
    connect(s, &Studio::changed, this, &TimelineView::invalidate);
    connect(s, &Studio::mediaChanged, this, &TimelineView::clear);
    connect(s->preview(), &Preview::moved, this, &TimelineView::moved);
  }
  clear();
  emit studioChanged();
}
void TimelineView::clear() {
  for (auto &item : active)
    *item.cancel = true;
  frames.clear();
  waves.clear();
  rows.clear();
  drag = {};
  invalidate();
}
void TimelineView::invalidate() {
  polish();
  update();
}
void TimelineView::geometryChange(const QRectF &a, const QRectF &b) {
  QQuickPaintedItem::geometryChange(a, b);
  invalidate();
}
double TimelineView::visibleWidth() const {
  return std::clamp((width() - gutter) / extent, 0., 1.);
}
double TimelineView::visibleHeight() const {
  return std::clamp((height() - ruler) / depth, 0., 1.);
}
void TimelineView::scroll(double x, double y) {
  if (!std::isfinite(x) || !std::isfinite(y))
    return;
  x = std::clamp(x, 0., std::max(0., extent - width() + gutter));
  y = std::clamp(y, 0., std::max(0., depth - height() + ruler));
  if (std::abs(left - x) < .01 && std::abs(top - y) < .01)
    return;
  left = x;
  top = y;
  invalidate();
  emit viewChanged();
}
void TimelineView::setScrollX(double n) { scroll(n * extent, top); }
void TimelineView::setScrollY(double n) { scroll(left, n * depth); }
double TimelineView::xFor(double t) const {
  return gutter + t / 1e6 * scale - left;
}
qint64 TimelineView::timeFor(double x) const {
  if (!std::isfinite(x))
    return 0;
  return qRound64(std::clamp((x - gutter + left) * 1e6 / scale, 0., maxTime));
}
void TimelineView::moved() {
  if (!model)
    return;
  playhead = xFor(model->preview()->position());
  if (model->preview()->playing() &&
      (playhead < gutter || playhead >= width() - 10))
    reveal();
  update();
}
void TimelineView::reveal() {
  if (!model)
    return;
  scroll(model->preview()->position() * scale / 1e6 - (width() - gutter) * .25,
         top);
}
void TimelineView::magnify(double factor, double x) {
  if (!std::isfinite(factor) || factor <= 0 || !model)
    return;
  if (x < gutter)
    x = std::clamp(playhead, double(gutter), std::max(double(gutter), width()));
  double center = timeFor(x);
  scale = std::clamp(scale * factor, .05, 3500.);
  left = std::max(0., center * scale / 1e6 - (x - gutter));
  invalidate();
  emit viewChanged();
}
void TimelineView::fit() {
  if (!model)
    return;
  double duration = model->project().sequence().length() / 1e6;
  scale = duration > 0
              ? std::clamp((width() - gutter - 32) / duration, .05, 3500.)
              : 80.;
  left = 0;
  invalidate();
  emit viewChanged();
}
void TimelineView::resetView() {
  left = top = 0;
  scale = 80;
  invalidate();
  emit viewChanged();
}
void TimelineView::schedule(const QList<Request> &tasks) {
  QSet<QString> needed;
  for (auto &req : tasks)
    needed.insert(req.key);
  QSet<QString> running;
  for (auto &item : active) {
    if (!needed.contains(item.key))
      *item.cancel = true;
    running.insert(item.key);
  }
  for (auto &req : tasks) {
    if (active.size() >= 2)
      break;
    if (running.contains(req.key))
      continue;
    auto source = model->library().value(req.asset);
    auto cancel = std::make_shared<std::atomic_bool>(false);
    auto watcher = new QFutureWatcher<Answer>(this);
    running.insert(req.key);
    active.append({req.key, cancel, watcher});
    connect(watcher, &QFutureWatcher<Answer>::finished, this,
            [this, req, cancel, watcher] {
              active.removeIf([&](auto &f) { return f.watcher == watcher; });
              if (!cancel->load()) {
                auto result = watcher->result();
                if (req.sample >= 0)
                  frames.insert(req.key, new QImage(result.thumb));
                else
                  waves.insert(req.key, new Wave(result.wave));
              }
              watcher->deleteLater();
              invalidate();
            });
    watcher->setFuture(QtConcurrent::run(&pool, [source, cancel, req] {
      Answer answer;
      try {
        ye::Job job{cancel.get(), {}};
        job.check();
        if (req.sample >= 0)
          answer.thumb = thumbnail(source, req.sample, job);
        else
          answer.wave = std::make_shared<ye::Waveform>(
              jian::waveform(source, req.stream, 8192, job));
      } catch (const std::exception
                   &) { /* A null cache entry marks unavailable data. */
      }
      return answer;
    }));
  }
}
void TimelineView::updatePolish() {
  rows.clear();
  if (!model || !model->opened() || height() <= ruler || width() <= gutter) {
    schedule({});
    update();
    return;
  }
  auto &seq = model->project().sequence();
  double oldWidth = extent, oldHeight = depth;
  extent =
      std::max(width() - gutter, (seq.length() / 1e6) * scale +
                                     std::max(32., (width() - gutter) * .12));
  depth = 0;
  for (auto &t : seq.tracks)
    depth += std::clamp(t.height, 44., 240.);
  depth = std::max(height() - ruler, depth);
  scroll(left, top);
  if (oldWidth != extent || oldHeight != depth)
    emit viewChanged();
  playhead = xFor(model->preview()->position());
  QList<Request> tasks;
  QSet<QString> posters, peaks;
  double y = ruler - top;
  QList<int> order;
  for (int i = 0; i < seq.tracks.size(); i++)
    if (seq.tracks[i].video)
      order.prepend(i);
    else
      order.append(i);
  for (int index : order) {
    auto &t = seq.tracks[index];
    double h = std::clamp(t.height, 44., 240.);
    if (y + h <= ruler) {
      y += h;
      continue;
    }
    if (y > height())
      break;
    Row row{index,    {0, y, width(), h},
            t.name,   model->activeTrack() == index,
            t.locked, t.muted,
            t.solo,   t.video,
            {}};
    for (auto &c : t.clips) {
      double a = xFor(c.start()), b = xFor(c.end());
      if (b < gutter || a > width())
        continue;
      auto source = model->library().constFind(c.asset());
      if (source == model->library().cend())
        continue;
      auto name = QFileInfo(source->asset.path()).fileName();
      if (!t.video)
        for (auto item : source->asset.streams()) {
          auto s = item.toObject();
          if (s["index"].toInt() == c.stream())
            name = s["name"].toString() + "   " + name;
        }
      Block block{c.id(),
                  name,
                  index,
                  {a, y + 3, std::max(2., b - a - 1), h - 6},
                  model->selected().contains(c.id()),
                  t.video,
                  t.muted,
                  {},
                  {},
                  source->error};
      auto area = block.rect.adjusted(0, 20, 0, -2);
      if (!block.problem.isEmpty() || area.width() < 2) {
        row.blocks.append(std::move(block));
        continue;
      }
      auto local = [&](double x) {
        return c.in() + std::max(0., x - a) / scale * 1e6 * c.speed();
      };
      if (t.video) {
        double span = std::clamp(area.height() * 16 / 9, 48., 164.);
        double x = a + std::max(0., std::floor((gutter - a) / span)) * span;
        for (; x < b && x < width(); x += span) {
          auto size = std::min(span, b - x);
          double sample = local(x + size * .5);
          if (source->asset.image())
            sample = 0;
          else if (auto fps = source->asset.data["fps"].toDouble();
                   fps > 0 && fps < 1000) {
            // Use one key per display frame. Never round past a trimmed out
            // point.
            sample = std::max(
                c.in(), std::ceil(std::floor(sample * fps / 1e6) * 1e6 / fps));
          }
          auto stamp = std::max<qint64>(
              0, std::min(qint64(sample), qint64(std::ceil(c.out())) - 1));
          QString key = c.asset() + "/" + QString::number(stamp);
          Cell cell{{x, area.top(), size, area.height()}, {}, false};
          if (posters.contains(key) || posters.size() < 256) {
            posters.insert(key);
            if (auto pic = frames.object(key)) {
              cell.loaded = true;
              cell.image = *pic;
            } else
              tasks.append({key, c.asset(), -1, stamp});
          }
          block.film.append(std::move(cell));
        }
      } else {
        QString key = c.asset() + "/audio/" + QString::number(c.stream());
        if (peaks.contains(key) || peaks.size() < 64) {
          peaks.insert(key);
          auto cached = waves.object(key);
          if (!cached)
            tasks.append({key, c.asset(), c.stream(), -1});
          else if (!*cached)
            block.problem = "波形不可用";
          else {
            auto &w = **cached;
            auto bucket = [&](double x) {
              return local(x) * w.rate / (1e6 * w.bucketFrames);
            };
            auto first = std::max<double>(a, gutter),
                 last = std::min(width(), b);
            int channels = std::min(2, int(w.peaks.size()));
            for (int ch = 0; ch < channels; ch++) {
              auto &data = w.peaks[ch];
              auto half = area.height() / (2 * channels),
                   mid = area.y() + (2 * ch + 1) * half;
              for (double x = first; x < last; x++) {
                size_t i =
                    size_t(std::clamp(bucket(x), 0., double(data.size())));
                size_t end = size_t(std::clamp(std::ceil(bucket(x + 1)), 0.,
                                               double(data.size())));
                float lo = 0, hi = 0;
                for (; i < end; i++) {
                  lo = std::min(lo, data[i].min);
                  hi = std::max(hi, data[i].max);
                }
                block.wave.append(QLineF(x, mid - std::min(hi, 1.f) * half - .5,
                                         x,
                                         mid - std::max(lo, -1.f) * half + .5));
              }
            }
          }
        }
      }
      row.blocks.append(std::move(block));
    }
    rows.append(std::move(row));
    y += h;
  }
  schedule(tasks);
  update();
}
int TimelineView::rowAt(double y) const {
  for (auto &row : rows)
    if (y >= row.rect.y() && y < row.rect.bottom())
      return row.index;
  return -1;
}
void TimelineView::seek(double x) {
  if (model)
    model->preview()->seek(timeFor(std::max(x, double(gutter))));
}
void TimelineView::mousePressEvent(QMouseEvent *e) {
  if (!model || model->busy())
    return;
  auto p = e->position();
  drag = {};
  drag.begin = p;
  drag.pos = p;
  forceActiveFocus();
  if (p.y() < ruler) {
    if (p.x() >= gutter) {
      drag.mode = "seek";
      seek(p.x());
    }
    return;
  }
  int i = rowAt(p.y());
  if (p.x() < gutter) {
    if (i < 0)
      return;
    if (p.x() >= gutter - 31)
      model->trackAction(i, "lock");
    else if (p.x() >= gutter - 59 &&
             !model->project().sequence().tracks[i].video)
      model->trackAction(i, "solo");
    else if (p.x() >= gutter - 87 && p.x() < gutter - 59)
      model->trackAction(i, "mute");
    else
      model->selectTrack(i);
    return;
  }
  for (auto &row : rows) {
    if (row.index != i)
      continue;
    for (auto &b : row.blocks) {
      if (!b.rect.contains(p))
        continue;
      auto c = model->project().sequence().find(b.id);
      if (!c)
        return;
      drag.start = c->start();
      drag.end = c->end();
      bool multi = e->modifiers() &
                   (Qt::ShiftModifier | Qt::ControlModifier | Qt::MetaModifier);
      if (!row.locked && !multi) {
        drag.clip = b.id;
        drag.track = drag.source = i;
        drag.mode = p.x() - b.rect.x() < 6       ? "left"
                    : b.rect.right() - p.x() < 6 ? "right"
                                                 : "move";
      }
      model->selectClip(b.id, multi);
      update();
      return;
    }
  }
  drag.mode = "seek";
  model->selectClip({});
  seek(p.x());
}
void TimelineView::mouseMoveEvent(QMouseEvent *e) {
  if (!model)
    return;
  drag.pos = e->position();
  if (drag.mode == "seek") {
    seek(drag.pos.x());
    return;
  }
  if (drag.clip.isEmpty())
    return;
  drag.moved |= (drag.pos - drag.begin).manhattanLength() >= 3;
  int dest = rowAt(drag.pos.y());
  auto &tracks = model->project().sequence().tracks;
  if (drag.mode == "move" && dest >= 0 && dest < tracks.size() &&
      drag.source < tracks.size() &&
      tracks[dest].video == tracks[drag.source].video && !tracks[dest].locked)
    drag.track = dest;
  update();
}
void TimelineView::mouseReleaseEvent(QMouseEvent *e) {
  if (!model)
    return;
  mouseMoveEvent(e);
  auto d = drag;
  drag = {};
  update();
  if (!d.moved || d.clip.isEmpty())
    return;
  double dt = (d.pos.x() - d.begin.x()) * 1e6 / scale;
  if (d.mode == "move")
    model->move(d.clip, d.track,
                qRound64(std::clamp(d.start + dt, 0., maxTime)));
  else
    model->trim(
        d.clip,
        qRound64(d.mode == "left" ? std::clamp(d.start + dt, d.start, d.end)
                                  : d.start),
        qRound64(d.mode == "right" ? std::clamp(d.end + dt, d.start, d.end)
                                   : d.end));
}
void TimelineView::mouseUngrabEvent() {
  drag = {};
  update();
}
void TimelineView::hoverMoveEvent(QHoverEvent *e) {
  auto p = e->position();
  if (p.y() >= ruler && p.x() > gutter)
    for (auto &r : rows)
      if (!r.locked)
        for (auto &b : r.blocks)
          if (b.rect.contains(p)) {
            setCursor((p.x() - b.rect.x() < 6 || b.rect.right() - p.x() < 6)
                          ? Qt::SizeHorCursor
                          : Qt::OpenHandCursor);
            return;
          }
  unsetCursor();
}
void TimelineView::wheelEvent(QWheelEvent *e) {
  auto delta = e->pixelDelta().isNull() ? e->angleDelta() / 3 : e->pixelDelta();
  if (e->modifiers() &
      (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier)) {
    magnify(delta.y() > 0 ? 1.25 : .8, e->position().x());
  } else if (e->modifiers() & Qt::ShiftModifier || visibleHeight() >= 1)
    scroll(left - delta.x() - delta.y(), top);
  else
    scroll(left - delta.x(), top - delta.y());
  e->accept();
}
void TimelineView::paint(QPainter *p) {
  auto theme = [&](const char *light, const char *night, const char *high) {
    return QColor(contrast ? high : dark ? night : light);
  };
  auto paper = theme("#f9fbfc", "#1d3036", "#000000");
  auto board = theme("#edf1f4", "#263c42", "#000000");
  auto ink = theme("#253d40", "#e0ecea", "#ffffff");
  auto dim = theme("#536b72", "#b4cacc", "#ffffff");
  auto line = theme("#d1dbdf", "#40565e", "#b0b0b0");
  auto activeColor = theme("#d9ebe5", "#31534c", "#333333");
  auto head = theme("#d24427", "#ff9275", "#ff7070");
  auto accent = theme("#236a62", "#92dfcb", "#ffef69");
  auto video = theme("#bcd7ed", "#355d78", "#000000");
  auto audio = theme("#c1e1d7", "#285849", "#000000");
  p->fillRect(boundingRect(), paper);
  if (width() <= gutter || height() <= ruler)
    return;
  QFont font = p->font();
  font.setPixelSize(11);
  p->setFont(font);
  auto text = [&](QRectF r, QString str, QColor color) {
    if (r.width() < 4)
      return;
    p->setPen(color);
    p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter,
                p->fontMetrics().elidedText(str, Qt::ElideRight,
                                            int(std::min(width(), r.width()))));
  };
  p->save();
  p->setClipRect(QRectF(0, ruler, width(), height() - ruler));
  for (auto &r : rows) {
    auto y = r.rect.top();
    p->fillRect(r.rect, r.active ? activeColor : paper);
    p->fillRect(QRectF(0, y, gutter, r.rect.height()),
                r.active ? activeColor : board);
    p->setPen(line);
    p->drawLine(QPointF(0, r.rect.bottom() - 1),
                QPointF(width(), r.rect.bottom() - 1));
    text({12, y, gutter - 103, r.rect.height()}, r.name, ink);
    auto control = [&](int column, QString name, bool active) {
      QRectF rect(gutter - 85 + column * 28, r.rect.center().y() - 11, 23, 22);
      p->setPen(active ? accent : line);
      p->setBrush(active ? accent : paper);
      p->drawRoundedRect(rect, 4, 4);
      p->setPen(active ? theme("#ffffff", "#14272c", "#000000") : dim);
      p->drawText(rect, Qt::AlignCenter, name);
    };
    control(0, "M", r.muted);
    if (!r.video)
      control(1, "S", r.solo);
    control(2, "锁", r.locked);
    for (auto &b : r.blocks) {
      auto area =
          b.rect.intersected({gutter, y, width() - gutter, r.rect.height()});
      if (area.isEmpty())
        continue;
      p->save();
      p->setClipRect(area, Qt::IntersectClip);
      auto fill = b.muted && !b.video ? board : (b.video ? video : audio);
      p->fillRect(area, fill);
      p->setPen(dim);
      if (!b.wave.isEmpty()) {
        p->setPen(b.muted ? dim : accent);
        p->drawLines(b.wave.constData(), int(b.wave.size()));
      }
      for (auto &cell : b.film) {
        if (cell.image.isNull()) {
          text(cell.rect.adjusted(5, 0, 0, 0),
               cell.loaded ? "缩略图不可用" : "…", dim);
          continue;
        }
        auto box = cell.rect.adjusted(1, 0, 0, 0);
        auto target = QSizeF(cell.image.size())
                          .scaled(box.size(), Qt::KeepAspectRatioByExpanding);
        QRectF rect(QPointF(), target);
        rect.moveCenter(box.center());
        p->save();
        p->setClipRect(box, Qt::IntersectClip);
        p->drawImage(rect, cell.image);
        p->restore();
      }
      text({area.x() + 6, area.y(), area.width() - 11, 19}, b.title, ink);
      if (!b.problem.isEmpty())
        text(area.adjusted(5, 18, -5, 0), b.problem, head);
      p->setPen(QPen(b.selected ? accent : dim, b.selected ? 2 : 1));
      p->setBrush(Qt::NoBrush);
      p->drawRect(area.adjusted(1, 1, -1, -1));
      p->restore();
    }
  }
  p->restore();
  p->fillRect(QRectF(0, 0, width(), ruler), board);
  text({12, 0, gutter - 20, ruler}, "轨道", dim);
  p->setPen(line);
  p->drawLine(gutter, 0, gutter, int(height()));
  p->save();
  p->setClipRect(QRectF(gutter, 0, width() - gutter, height()));
  const double base = std::pow(10., std::floor(std::log10(85 / scale)));
  const double step = base * (base * scale >= 85       ? 1
                              : base * scale * 2 >= 85 ? 2
                              : base * scale * 5 >= 85 ? 5
                                                       : 10);
  auto first = qint64(std::floor(left / (step * scale)));
  for (qint64 i = first;; i++) {
    double x = gutter + i * step * scale - left;
    if (x > width())
      break;
    p->setPen(dim);
    for (int j = 0; j < 5; j++) {
      double mark = x + j * step * scale / 5;
      p->drawLine(QPointF(mark, ruler - (j ? 4 : 8)), QPointF(mark, ruler));
    }
    auto stamp = timecode(qRound64(i * step * 1e6));
    if (step >= 1)
      stamp = stamp.left(stamp.size() - 4);
    text({x + 4, 0, step * scale - 4, 21}, stamp, dim);
  }
  if (!drag.clip.isEmpty() && drag.moved) {
    double a = xFor(drag.start), b = xFor(drag.end),
           dx = drag.pos.x() - drag.begin.x();
    if (drag.mode == "move") {
      dx = std::max(dx, gutter - left - a);
      a += dx;
      b += dx;
    } else if (drag.mode == "left")
      a = std::clamp(a + dx, a, b);
    else
      b = std::clamp(b + dx, a, b);
    for (auto &row : rows)
      if (row.index == drag.track) {
        p->setPen(QPen(accent, 2, Qt::DashLine));
        p->setBrush(Qt::NoBrush);
        p->drawRect(QRectF(a, row.rect.y() + 3, b - a, row.rect.height() - 6)
                        .intersected(boundingRect()));
      }
  }
  p->setPen(QPen(head, 2));
  p->drawLine(QPointF(playhead, 0), QPointF(playhead, height()));
  p->setBrush(head);
  p->drawPolygon(
      QPolygonF{{playhead - 5., 0}, {playhead + 5., 0}, {playhead, 9.}});
  p->restore();
}
} // namespace jian
