#include "media.hpp"
#include "movie.hpp"
#include <QtTest>
#include <numeric>
using namespace jian;
using namespace ye;
namespace {
Project single(const Source &src) {
  auto p = Project::create();
  p.assets.append(src.asset);
  auto &s = p.sequence();
  s.width = src.asset.data["width"].toInt();
  s.height = src.asset.data["height"].toInt();
  s.fps = src.asset.data["fps"].toDouble();
  s.insert(src.asset, 0);
  return p;
}
Library files(const Source &s) { return {{s.asset.id(), s}}; }
} // namespace
class MediaTests : public QObject {
  Q_OBJECT
  QTemporaryDir dir;
  Source source;
  Library library;
private slots:
  void initTestCase() {
    QVERIFY(dir.isValid());
    QString path = dir.filePath("多音轨.mp4");
    fixture::movie(path);
    source = loadSource(path);
    library = files(source);
  }
  void probe() {
    QCOMPARE(source.asset.kind(), "video");
    QCOMPARE(source.asset.length(), 2000000);
    QCOMPARE(source.asset.streams().size(), 5);
    QCOMPARE(source.asset.data["videoCodec"].toString(), "h264");
    QCOMPARE(source.asset.data["audioCodec"].toString(), "aac");
    QCOMPARE(source.asset.data["fps"].toDouble(), 10.);
    QCOMPARE(source.poster.size(), QSize(240, 135));
    for (auto time : {0, 750000, 999999, 1250000, 1999999}) {
      auto thumb = thumbnail(source, time);
      QCOMPARE(thumb.size(), QSize(170, 96));
      auto center = thumb.pixelColor(85, 48);
      if (time < 1000000)
        QVERIFY(center.red() > 235 && center.blue() < 14);
      else
        QVERIFY(center.blue() > 235 && center.red() < 14);
    }
    QVERIFY_THROWS_EXCEPTION(std::out_of_range, thumbnail(source, 2000000));
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                             loadSource(dir.filePath("missing")));
  }
  void identity() {
    auto project = single(source);
    auto &s = project.sequence();
    QCOMPARE(s.tracks.size(), 6);
    for (int k = 1; k <= 5; k++) {
      auto &t = s.tracks[k];
      QCOMPARE(t.clips.front().stream(), k);
      QCOMPARE(source.asset.streams().at(k - 1).toObject()["index"].toInt(), k);
      auto wave = jian::waveform(source, k, 400);
      QCOMPARE(wave.channels, 2u);
      QCOMPARE(wave.peaks.size(), 2u);
      QCOMPARE(wave.peaks.front().size(), 400u);
      auto &peaks = wave.peaks.front();
      auto it = std::max_element(peaks.begin(), peaks.end(),
                                 [](auto a, auto b) { return a.max < b.max; });
      QVERIFY(std::abs(int(it - peaks.begin()) - 10 - 40 * (k - 1)) <= 1);
      t.solo = true;
      auto plan = assemble(project, library);
      QVERIFY2(plan.ready(), qPrintable(plan.issues.join(" / ")));
      QCOMPARE(plan.timeline.clips.size(), 2u);
      QVERIFY(plan.timeline.clips[1].stream == unsigned(k));
      TimelineRenderer renderer(plan.timeline);
      auto mixed = renderer.audio(0, 96000);
      AudioReader reader(*source.media, unsigned(k));
      QCOMPARE(mixed.samples, reader.read(96000).samples);
      t.muted = true;
      auto muted = assemble(project, library);
      QVERIFY(muted.ready() && !muted.timeline.audioKbps);
      t.muted = false;
      t.solo = false;
    }
    auto bad = project;
    bad.sequence().tracks[1].clips.first().data.remove("sourceStreamIndex");
    QVERIFY(!assemble(bad, library).ready());
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                             jian::waveform(source, -1, 160));
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                             jian::waveform(source, 1, 8193));
  }
  void render() {
    auto p = single(source);
    auto &s = p.sequence();
    auto &clip = s.tracks[0].clips.front();
    clip.set("opacity", 0, 0, true);
    clip.set("opacity", 1, 1000000, true);
    s.tracks[2].muted = true;
    auto plan = assemble(p, library);
    QVERIFY(plan.ready());
    TimelineRenderer renderer(plan.timeline);
    auto frame = [&](int ms) {
      return image(renderer.frame({ms, {1, 1000}})).pixelColor(160, 90);
    };
    QCOMPARE(frame(0), QColor(Qt::black));
    QVERIFY(frame(500).red() > 110 && frame(500).red() < 135);
    QVERIFY(frame(1250).blue() > 235);
    auto output = QUrl::fromLocalFile(dir.filePath("渲染.mp4"));
    auto stats = publish(p, library, output);
    QCOMPARE(stats.videoFrames, 20u);
    auto encoded = loadSource(output.toLocalFile());
    QCOMPARE(encoded.asset.streams().size(), 1);
    QCOMPARE(encoded.asset.length(), 2000000);
    QCOMPARE(AudioReader(*encoded.media).frames(), 96000);
    QVERIFY_THROWS_EXCEPTION(std::exception, publish(p, library, output));
  }
  void blocking() {
    auto p = single(source);
    auto &c = p.sequence().tracks[0].clips[0];
    c.data["speed"] = .5;
    c.data["effects"] = QJsonArray{QJsonObject{{"enabled", true}}};
    c.data["inTransition"] = QJsonObject{};
    auto plan = assemble(p, library);
    auto issues = plan.issues.join(" / ");
    QVERIFY(issues.contains("速度") || issues.contains("变速"));
    QVERIFY(issues.contains("效果") && issues.contains("转场"));
    p = single(source);
    auto out = QUrl::fromLocalFile(dir.filePath("取消.mp4"));
    std::atomic_bool stop = false;
    Job job{&stop, [&](int64_t now, int64_t) {
              if (now > 0)
                stop = true;
            }};
    QVERIFY_THROWS_EXCEPTION(Cancelled, publish(p, library, out, job));
    QVERIFY(!QFileInfo::exists(out.toLocalFile()));
    QVERIFY(QDir(dir.path())
                .entryList(QDir::Files | QDir::Hidden)
                .filter("取消")
                .isEmpty());
  }
  void still() {
    QImage frame(32, 24, QImage::Format_RGBA8888);
    frame.fill(QColor(255, 0, 0, 128));
    auto path = dir.filePath("叠加.png");
    QVERIFY(frame.save(path));
    auto input = loadSource(path);
    QCOMPARE(input.asset.kind(), "image");
    auto p = single(source);
    p.assets.append(input.asset);
    auto &s = p.sequence();
    s.insert(input.asset, 0);
    QCOMPARE(s.length(), 5000000.);
    auto lib = loadSources(p);
    auto plan = assemble(p, lib);
    QVERIFY2(plan.ready(), qPrintable(plan.issues.join(" / ")));
    TimelineRenderer renderer(plan.timeline);
    auto mixed = image(renderer.frame({15, {1, 10}})).pixelColor(160, 90);
    QVERIFY(mixed.red() > 110 && mixed.blue() > 110);
    auto tail = image(renderer.frame({3, {1, 1}})).pixelColor(160, 90);
    QCOMPARE(tail.red(), 128);
    QCOMPARE(tail.blue(), 0);
    QVERIFY(QFile::remove(path));
    QVERIFY(!assemble(p, lib).ready());
    QCOMPARE(parse(serialize(p)).assets.size(), 2);
  }
  void external() {
    auto root = qEnvironmentVariable("JIAN_MEDIA_DIR");
    if (root.isEmpty())
      return;
    QDir d(root);
    auto src = loadSource(d.filePath("in.mp4"));
    auto p = single(src);
    auto filesForTest = files(src);
    write(QUrl::fromLocalFile(d.filePath("原生.jian")), p);
    auto stats =
        publish(p, filesForTest, QUrl::fromLocalFile(d.filePath("jian.mp4")));
    QCOMPARE(stats.videoFrames, 66u);
  }
};
QTEST_GUILESS_MAIN(MediaTests)
#include "media.moc"
