#include "studio.hpp"
#include "movie.hpp"
#include <QtTest>
using namespace jian;
class StudioTests : public QObject {
  Q_OBJECT
  QTemporaryDir dir;
  QUrl media;
  QUrl url(QString name) const {
    return QUrl::fromLocalFile(dir.filePath(name));
  }
  static void setup(Studio &app) {
    app.create();
    app.configure("短片", "合成", 320, 180, 10.);
  }
private slots:
  void initTestCase() {
    QCoreApplication::setOrganizationName("BaiGongTests");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    media = url("镜头.mp4");
    fixture::movie(media.toLocalFile(), 2);
  }
  void switching() {
    Studio app;
    QSignalSpy errors(&app, &Studio::failed);
    QVERIFY(!app.opened());
    QVERIFY(app.recent().isEmpty());
    app.openProject(url("不存在.jian"));
    QTRY_VERIFY(!app.busy());
    QVERIFY(!app.opened());
    QVERIFY(app.recent().isEmpty());
    QCOMPARE(errors.count(), 1);
    setup(app);
    app.importFiles({media, url("丢失.mp4")});
    app.create();
    app.closeProject();
    app.openProject(url("无效.jian"));
    QTRY_VERIFY(!app.busy());
    QCOMPARE(app.project().name, "短片");
    QCOMPARE(app.project().assets.size(), 1);
    QVERIFY(!app.poster(app.project().assets[0].id()).isNull());
    app.insert(0);
    QVERIFY(app.modified());
    QCOMPARE(app.project().sequence().tracks.size(), 3);
    auto path = url("短片.jian");
    app.save(path);
    QTRY_VERIFY(!app.busy());
    QVERIFY(!app.modified());
    QCOMPARE(app.recent().size(), 1);
    app.setValue("x", 10);
    QVERIFY(app.modified());
    app.undo();
    QVERIFY(!app.modified());
    app.redo();
    QVERIFY(app.modified());
    app.openProject(url("不存在.jian"));
    QTRY_VERIFY(!app.busy());
    QCOMPARE(app.recent().size(), 1);
    QCOMPARE(errors.count(), 2);
    QVERIFY(app.modified());
    QCOMPARE(app.parameters(0)["x"].toMap()["value"].toDouble(), 10.);
    app.save();
    QTRY_VERIFY(!app.busy());
    QVERIFY(!app.modified());
    QVERIFY(QFile::exists(path.toLocalFile() + ".bak"));
    app.setValue("x", 20);
    app.save(url("不存在/短片.jian"));
    QTRY_VERIFY(!app.busy());
    QCOMPARE(errors.count(), 3);
    QVERIFY(app.modified());
    app.closeProject();
    QVERIFY(!app.opened());
    QVERIFY(app.preview()->frame().isNull());
    app.openProject(path);
    QTRY_VERIFY(!app.busy());
    QVERIFY(app.opened());
    QVERIFY(!app.modified());
    QCOMPARE(app.preview()->position(), 0);
    app.selectClip(app.project().sequence().tracks.first().clips.first().id());
    QCOMPARE(app.parameters(0)["x"].toMap()["value"].toDouble(), 10.);
    Studio restarted;
    QCOMPARE(restarted.recent().size(), 1);
    restarted.forget(0);
    QVERIFY(restarted.recent().isEmpty());
    QVERIFY(QFile::exists(path.toLocalFile()));
  }
  void gestures() {
    Studio app;
    setup(app);
    app.importFiles({media});
    QTRY_VERIFY(!app.busy());
    app.insert(0);
    auto id = app.selected().first();
    auto value = [&](QString key) {
      return app.project().sequence().find(id)->value(key);
    };
    app.beginDrag("move");
    for (int x = 0; x <= 32; x++)
      app.drag(x, -x);
    app.endDrag();
    QCOMPARE(value("x"), 32.);
    QCOMPARE(value("y"), -32.);
    app.undo();
    QCOMPARE(value("x"), 0.);
    QCOMPARE(value("y"), 0.);
    app.redo();
    app.beginDrag("scale");
    app.drag(400, 0);
    app.endDrag(false);
    QCOMPARE(value("scale"), 1.);
    QCOMPARE(value("x"), 32.);
    app.beginDrag("rotate");
    app.drag(180, 0);
    app.endDrag();
    QCOMPARE(value("rotation"), 90.);
    app.trackAction(0, "lock");
    app.beginDrag("move");
    app.drag(4, 5);
    app.endDrag();
    app.setValue("x", 45);
    QCOMPARE(value("x"), 32.);
    app.trackAction(0, "lock");
    app.toggleKey("opacity");
    app.preview()->seek(1000000);
    app.setValue("opacity", .25);
    QCOMPARE(app.parameters(500000)["opacity"].toMap()["value"].toDouble(),
             .625);
    app.split();
    QCOMPARE(app.project().sequence().tracks[0].clips.size(), 2);
    app.trim(id, 500000, 750000);
    QCOMPARE(app.project().sequence().find(id)->in(), 500000.);
    app.addTrack(true);
    app.move(id, 1, 1000000);
    QCOMPARE(app.project().sequence().trackOf(id), 1);
    app.trackAction(1, "remove");
    QVERIFY(!app.project().sequence().find(id));
    app.undo();
    QCOMPARE(app.project().sequence().trackOf(id), 1);
    app.addSequence("第二序列");
    QCOMPARE(app.project().active, 1);
    QCOMPARE(app.preview()->duration(), 0);
    app.removeAsset(0);
    QCOMPARE(app.project().assets.size(), 1);
    app.chooseSequence(0);
    app.selectAll();
    app.erase();
    QCOMPARE(app.project().sequence().length(), 0.);
    app.removeAsset(0);
    QVERIFY(app.project().assets.isEmpty());
    app.undo();
    QCOMPARE(app.project().assets.size(), 1);
  }
  void jobs() {
    Studio app;
    QSignalSpy errors(&app, &Studio::failed);
    setup(app);
    app.importFiles({media, media, media});
    app.cancel();
    QTRY_VERIFY(!app.busy());
    QVERIFY(app.project().assets.isEmpty());
    app.importFiles({media});
    QTRY_VERIFY(!app.busy());
    app.insert(0);
    auto out = url("导出.mp4");
    app.exportVideo(out);
    app.cancel();
    QTRY_VERIFY(!app.busy());
    QVERIFY(!QFile::exists(out.toLocalFile()));
    app.exportVideo(out);
    QTRY_VERIFY(!app.busy());
    QCOMPARE(errors.count(), 0);
    QVERIFY(QFile::exists(out.toLocalFile()));
    auto bytes = QFileInfo(out.toLocalFile()).size();
    app.exportVideo(out);
    QTRY_VERIFY(!app.busy());
    QCOMPARE(errors.count(), 1);
    QCOMPARE(QFileInfo(out.toLocalFile()).size(), bytes);
    QCOMPARE(loadSource(out.toLocalFile()).asset.length(), 2000000);
  }
  void recents() {
    Studio app;
    app.create();
    for (int i = 0; i < 15; i++) {
      app.save(url(QString("项目%1.jian").arg(i)));
      QTRY_VERIFY(!app.busy());
    }
    QCOMPARE(app.recent().size(), 12);
    QCOMPARE(app.recent().first().toMap()["name"].toString(), "项目14.jian");
    app.openProject(url("项目7.jian"));
    QTRY_VERIFY(!app.busy());
    QCOMPARE(app.recent().size(), 12);
    QCOMPARE(app.recent().first().toMap()["name"].toString(), "项目7.jian");
  }
};
QTEST_GUILESS_MAIN(StudioTests)
#include "studio.moc"
