#include "preview.hpp"
#include "movie.hpp"
#include <QtTest>
using namespace jian;
class PreviewTests : public QObject {
  Q_OBJECT
  QTemporaryDir dir;
  Source src;
  Project p;
  Library lib;
private slots:
  void initTestCase() {
    QVERIFY(dir.isValid());
    fixture::movie(dir.filePath("sample.mp4"), 0);
    src = loadSource(dir.filePath("sample.mp4"));
    p = Project::create();
    p.assets.append(src.asset);
    auto &s = p.sequence();
    s.width = 320;
    s.height = 180;
    s.fps = 10;
    s.insert(src.asset, 0);
    lib.insert(src.asset.id(), src);
    QVERIFY(!assemble(p, lib).timeline.audioKbps);
  }
  void seek() {
    Preview m;
    m.install(p, lib, 0);
    QTRY_VERIFY(m.ready());
    QCOMPARE(m.duration(), 2000000);
    QCOMPARE(m.clock(), "00:00:00.000");
    QVERIFY(m.frame().pixelColor(160, 90).red() > 235);
    for (int i = 0; i < 100; i++)
      m.seek(i % 2 ? 1900000 : 500000);
    QTRY_VERIFY(m.frame().pixelColor(160, 90).blue() > 235);
    QCOMPARE(m.position(), 1900000);
    m.step(-10);
    QCOMPARE(m.clock(), "00:00:00.900");
    QTRY_VERIFY(m.frame().pixelColor(160, 90).red() > 235);
    m.step(1);
    QCOMPARE(m.clock(), "00:00:01.000");
    QTRY_VERIFY(m.frame().pixelColor(160, 90).blue() > 235);
    m.seek(INT64_MAX);
    QCOMPARE(m.position(), m.duration());
    m.seek(-100);
    QCOMPARE(m.position(), 0);
    QTRY_VERIFY(m.frame().pixelColor(160, 90).red() > 235);
  }
  void switching() {
    Preview m;
    auto invisible = p;
    invisible.sequence().tracks.front().clips.front().set("opacity", 0, 0);
    for (int i = 0; i < 50; i++) {
      m.install(p, lib, 1750000);
      m.install(invisible, lib, 0);
    }
    QTRY_VERIFY(m.ready());
    QCOMPARE(m.frame().pixelColor(160, 90), QColor(Qt::black));
    m.install(p, lib, 0);
    m.clear();
    QTest::qWait(100);
    QVERIFY(m.frame().isNull() && !m.ready());
    QCOMPARE(m.duration(), 0);
    m.install(p, {}, 0);
    QTRY_VERIFY(!m.error().isEmpty());
    QVERIFY(m.frame().isNull());
    m.install(p, lib, 0);
    QTRY_VERIFY(m.ready());
    QVERIFY(m.error().isEmpty());
  }
  void transport() {
    Preview m;
    m.install(p, lib, 800000);
    QTRY_VERIFY(m.ready());
    m.setMuted(true);
    QVERIFY(m.muted());
    m.play();
    QVERIFY(m.playing());
    QTRY_VERIFY(m.position() >= 1050000);
    QTRY_VERIFY(m.frame().pixelColor(160, 90).blue() > 235);
    m.pause();
    QVERIFY(!m.playing());
    qint64 stopped = m.position();
    QTest::qWait(80);
    QCOMPARE(m.position(), stopped);
    m.seek(1900000);
    m.play();
    QTRY_VERIFY(!m.playing());
    QCOMPARE(m.position(), m.duration());
    m.play();
    QVERIFY(m.playing());
    QVERIFY(m.position() < 100000);
    m.seek(1000000);
    QVERIFY(!m.playing());
    m.clear();
  }
};
QTEST_GUILESS_MAIN(PreviewTests)
#include "preview.moc"
