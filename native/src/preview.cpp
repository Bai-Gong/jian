#include "preview.hpp"
#include <QtConcurrent/QtConcurrentRun>
#include <cmath>
namespace jian {
using namespace ye;
namespace {
constexpr qint64 blockFrames = timelineRate / 2;
const Rational samples{1, timelineRate};
qint64 sampleAt(qint64 us) {
  return Timestamp{us, microseconds}.rescale(samples, Rounding::Up).ticks;
}
qint64 sampleTime(qint64 sample) {
  return Timestamp{sample, samples}.rescale(microseconds).ticks;
}
} // namespace
QString timecode(qint64 us) {
  auto ms = std::max<qint64>(0, us) / 1000;
  auto digits = [](qint64 v, int places = 2) {
    return QString::number(v).rightJustified(places, '0');
  };
  return digits(ms / 3600000) + ":" + digits(ms / 60000 % 60) + ":" +
         digits(ms / 1000 % 60) + "." + digits(ms % 1000, 3);
}
Preview::Preview(QObject *p) : QObject(p) {
  timer.setTimerType(Qt::PreciseTimer);
  timer.setInterval(10);
  connect(&timer, &QTimer::timeout, this, &Preview::tick);
  connect(&images, &QFutureWatcher<Picture>::finished, this, [this] {
    decoding = false;
    if (!pictureCancel->load()) {
      auto result = images.result();
      issue = result.error;
      front = result.image;
      canPlay = issue.isEmpty() && !front.isNull();
      validated = cache->spec;
      if (!canPlay)
        reset();
      emit displayed();
      if (!canPlay)
        emit moved();
    }
    if (pending && !decoding)
      render();
  });
  connect(&blocks, &QFutureWatcher<Sound>::finished, this, [this] {
    mixing = false;
    if (soundCancel->load() || !running) {
      feed();
      return;
    }
    auto block = blocks.result();
    if (!block.error.isEmpty()) {
      fail(block.error);
      return;
    }
    try {
      auto count = block.audio.frames();
      if (!count)
        throw std::runtime_error("混音器返回空数据");
      if (!started) {
        device.beginStream(std::move(block.audio),
                           uint64_t(endSample - baseSample));
        lastAudio.start();
        started = true;
      } else
        device.append(block.audio.samples);
      nextSample += qint64(count);
      feed();
    } catch (const std::exception &e) {
      fail(QString::fromUtf8(e.what()));
    }
  });
}
Preview::~Preview() {
  reset();
  if (pictureCancel)
    *pictureCancel = true;
  images.waitForFinished();
  blocks.waitForFinished();
}
void Preview::reset() {
  if (soundCancel)
    *soundCancel = true;
  timer.stop();
  device.stop();
  mixer.reset();
  running = started = hasSound = false;
}
void Preview::clear() {
  reset();
  if (pictureCancel)
    *pictureCancel = true;
  pending = canPlay = false;
  cache.reset();
  validated.reset();
  front = {};
  issue.clear();
  now = length = 0;
  requested = -1;
  emit displayed();
  emit moved();
}
void Preview::install(const Project &p, const Library &sources, qint64 pos,
                      bool retainFrame) {
  reset();
  if (pictureCancel)
    *pictureCancel = true;
  cache = std::make_shared<Cache>(p, sources);
  validated.reset();
  pending = canPlay = false;
  issue.clear();
  requested = -1;
  length = qRound64(p.sequence().length());
  now = std::clamp<qint64>(pos, 0, length);
  if (!retainFrame || !length)
    front = {};
  if (length > 0)
    request(true);
  emit moved();
  emit displayed();
}
void Preview::request(bool interrupt) {
  if (!cache || length <= 0)
    return;
  qint64 time = std::min(now, length - 1);
  if (time == requested && !interrupt)
    return;
  requested = time;
  if (decoding) {
    if (interrupt)
      *pictureCancel = true;
    pending = true;
  } else
    render();
}
void Preview::render() {
  if (!cache || requested < 0 || length <= 0)
    return;
  pending = false;
  decoding = true;
  working = requested;
  pictureCancel = std::make_shared<std::atomic_bool>(false);
  images.setFuture(
      QtConcurrent::run([data = cache, t = working, token = pictureCancel] {
        Picture result;
        try {
          Job job{token.get(), {}};
          job.check();
          // This cache is used by one outstanding decoding job at a time.
          // Retain its cursors during playback, but give each revision a new
          // one.
          if (!data->video) {
            auto plan = assemble(data->project, data->sources);
            if (!plan.ready()) {
              result.error = plan.issues.join("\n");
              return result;
            }
            job.check();
            data->spec = std::make_shared<Timeline>(plan.timeline);
            data->video =
                std::make_unique<TimelineRenderer>(std::move(plan.timeline));
          }
          job.check();
          auto frame = data->video->frame({t, microseconds}, job);
          result.image = image(frame, {1920, 1080});
        } catch (const std::exception &e) {
          result.error = QString::fromUtf8(e.what());
        }
        return result;
      }));
}
void Preview::seek(qint64 us) {
  reset();
  now = std::clamp<qint64>(us, 0, length);
  request(true);
  emit moved();
}
void Preview::step(int frames) {
  if (!cache || !length)
    return;
  try {
    auto fps = cache->project.sequence().rate();
    Timestamp time{now, microseconds};
    auto current = time.frameIndex(fps);
    auto target =
        Timestamp::fromFrame(current + std::clamp(frames, -1000, 1000), fps);
    seek(target.rescale(microseconds).ticks);
  } catch (const std::exception &e) {
    emit warning(QString::fromUtf8(e.what()));
  }
}
void Preview::pause() {
  if (!running)
    return;
  reset();
  request(true);
  emit moved();
}
void Preview::setMuted(bool value) {
  if (value == silent)
    return;
  auto resume = running && validated && validated->audioKbps;
  if (resume)
    reset();
  silent = value;
  if (resume)
    play();
  else
    emit moved();
}
void Preview::play() {
  if (!canPlay || running || !length || !validated)
    return;
  try {
    if (now >= length) {
      now = 0;
      request(true);
    }
    origin = now;
    hasSound = !silent && validated->audioKbps.has_value();
    baseSample = nextSample = sampleAt(now);
    endSample = sampleAt(length);
    hasSound = hasSound && nextSample < endSample;
    running = true;
    if (hasSound) {
      mixer = std::make_shared<TimelineRenderer>(*validated);
      feed();
    } else {
      started = true;
      elapsed.start();
    }
    timer.start();
    emit moved();
  } catch (const std::exception &e) {
    fail(QString::fromUtf8(e.what()));
  }
}
void Preview::fail(QString text) {
  reset();
  emit moved();
  emit warning(text);
}
void Preview::feed() {
  if (!running || !hasSound || mixing || nextSample >= endSample)
    return;
  size_t count = size_t(std::min(blockFrames, endSample - nextSample));
  if (started && device.writableFrames() < count)
    return;
  mixing = true;
  soundCancel = std::make_shared<std::atomic_bool>(false);
  blocks.setFuture(QtConcurrent::run(
      [audio = mixer, start = nextSample, count, token = soundCancel] {
        Sound result;
        try {
          result.audio = audio->audio(start, count, {token.get(), {}});
        } catch (const std::exception &e) {
          result.error = QString::fromUtf8(e.what());
        }
        return result;
      }));
}
void Preview::tick() {
  if (!running || !started)
    return;
  qint64 position;
  if (hasSound) {
    if (device.failed()) {
      fail("音频设备不可用或混音供给中断，播放已暂停");
      return;
    }
    position = sampleTime(baseSample + qint64(device.frames()));
    if (position != now)
      lastAudio.restart();
    if (!device.active())
      position = length;
    else if (lastAudio.elapsed() > 2500) {
      fail("音频设备没有响应，播放已暂停");
      return;
    }
    feed();
  } else
    position = origin + elapsed.nsecsElapsed() / 1000;
  now = std::clamp<qint64>(position, 0, length);
  if (now == length) {
    reset();
    request(true);
  } else if (validated) {
    auto index = [&](qint64 us) {
      return Timestamp{us, microseconds}
          .rescale(validated->video.rate.inverse(), Rounding::Down)
          .ticks;
    };
    if (requested < 0 || index(now) != index(requested))
      request(false);
  }
  emit moved();
}
} // namespace jian
