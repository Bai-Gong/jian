#include "timelineview.hpp"
#include "movie.hpp"
#include <QQuickWindow>
#include <QtTest>
using namespace jian;
class ViewTest : public QObject {
  Q_OBJECT
private slots:
  void interactions() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QCoreApplication::setOrganizationName("BaiGongTest");
    auto path = dir.filePath("镜头.mp4");
    fixture::movie(path, 2);
    Studio app;
    app.create();
    app.configure("工程", "主序列", 320, 180, 10);
    app.importFiles({QUrl::fromLocalFile(path)});
    QTRY_VERIFY(!app.busy());
    app.insert(0);
    QString id = app.selected().first();
    QQuickWindow window;
    window.resize(900, 350);
    TimelineView view(window.contentItem());
    view.setSize({900, 350});
    view.setStudio(&app);
    window.show();
    QTRY_VERIFY(view.loadedFrames() >= 2 && view.loadedWaves() == 2);
    QVERIFY(app.project().sequence().find(id));
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(238, 10));
    QCOMPARE(app.preview()->position(), 1000000);
    auto drag = [&](QPoint a, QPoint b) {
      QTest::mousePress(&window, Qt::LeftButton, {}, a);
      QTest::mouseMove(&window, (a + b) / 2, 20);
      QTest::mouseMove(&window, b, 20);
      QTest::mouseRelease(&window, Qt::LeftButton, {}, b);
      QTest::qWait(60);
    };
    drag({316, 60}, {277, 60});
    auto clip = [&]() { return app.project().sequence().find(id); };
    QCOMPARE(clip()->out(), 1512500.);
    drag({160, 60}, {180, 60});
    QCOMPARE(clip()->in(), 250000.);
    QTest::mouseClick(&window, Qt::LeftButton, {}, QPoint(140, 60));
    QVERIFY(app.project().sequence().tracks[0].locked);
    drag({210, 60}, {250, 60});
    QCOMPARE(clip()->start(), 250000.);
    app.trackAction(0, "lock");
    app.addTrack(true);
    QTest::qWait(70);
    drag({210, 130}, {250, 60});
    QCOMPARE(app.project().sequence().trackOf(id), 1);
    QCOMPARE(clip()->start(), 750000.);
    view.fit();
    QTest::qWait(200);
    QVERIFY(view.zoom() > 200);
    if (auto target = qEnvironmentVariable("JIAN_SCREEN_DIR");
        !target.isEmpty())
      QVERIFY(window.grabWindow().save(target + "/timeline.png"));
    view.magnify(10);
    QTest::qWait(70);
    QVERIFY(view.visibleWidth() < 1.);
    view.setScrollX(1);
    QTest::qWait(60);
    QVERIFY(view.scrollX() > 0.);
    view.resetView();
    QCOMPARE(view.zoom(), 80.);
    app.closeProject();
    QTRY_VERIFY(!view.loadedFrames() && !view.loadedWaves());
    QTest::qWait(80);
    QVERIFY(!view.loadedFrames());
  }
};
QTEST_MAIN(ViewTest)
#include "timelineview.moc"
