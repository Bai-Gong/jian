#include "movie.hpp"
#include "registration.hpp"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtTest>
using namespace jian;
namespace {
QQuickItem *item(QQuickItem *parent, const QString &name) {
  if (!parent->isVisible())
    return nullptr;
  if (parent->objectName() == name)
    return parent;
  for (auto child : parent->childItems())
    if (auto result = item(child, name))
      return result;
  return nullptr;
}
QPoint center(QQuickItem *button) {
  return button->mapToScene(button->boundingRect().center()).toPoint();
}
} // namespace
class Interaction : public QObject {
  Q_OBJECT
private slots:
  void workflow() {
    QQuickStyle::setStyle("Basic");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("BaiGongTests");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    registerTypes();
    Studio app;
    QSignalSpy errors(&app, &Studio::failed);
    QQmlApplicationEngine engine;
    QSignalSpy warnings(&engine, &QQmlEngine::warnings);
    engine.addImportPath(FANG_IMPORT_DIR);
    engine.rootContext()->setContextProperty("backend", &app);
    engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    auto find = [&](QString name) { return item(window->contentItem(), name); };
    auto click = [&](QString name) {
      QTest::qWait(75);
      auto button = find(name);
      QVERIFY2(button, qPrintable(name));
      QVERIFY2(button->isEnabled(), qPrintable(name));
      auto point = center(button);
      QVERIFY2(window->contentItem()->contains(point), qPrintable(name));
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
    };
    auto capture = [&](QString name) {
      QTest::qWait(120);
      if (!qEnvironmentVariableIsEmpty("JIAN_SCREEN_DIR"))
        QVERIFY(window->grabWindow().save(
            qEnvironmentVariable("JIAN_SCREEN_DIR") + "/" + name + ".png"));
    };
    window->resize(1260, 840);
    auto source = QUrl::fromLocalFile(dir.filePath("无声短片.mp4"));
    auto project = QUrl::fromLocalFile(dir.filePath("初剪.jian"));
    fixture::movie(source.toLocalFile(), 0);
    click("newProject");
    QVERIFY(app.opened());
    app.configure("初剪", "序列 1", 320, 180, 10);
    QVERIFY(
        QMetaObject::invokeMethod(window, "openExternal", Q_ARG(QUrl, source)));
    QTRY_COMPARE(app.project().assets.size(), 1);
    click("insert");
    QTRY_VERIFY(app.preview()->ready());
    QCOMPARE(app.preview()->duration(), 2000000);
    click("fit");
    click("mutePreview");
    QVERIFY(app.preview()->muted());
    click("play");
    QTRY_VERIFY(app.preview()->position() > 0);
    click("play");
    QVERIFY(!app.preview()->playing());
    app.preview()->seek(0);
    auto id = app.selected().first();
    click("key-opacity");
    QVERIFY(app.parameters(0)["opacity"].toMap()["exact"].toBool());
    auto canvas = find("canvas");
    QVERIFY(canvas);
    auto point = center(canvas);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point);
    QTest::mouseMove(window, point + QPoint(35, 0));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                        point + QPoint(35, 0));
    QVERIFY(app.project().sequence().find(id)->value("x") > 0);
    click("undo");
    QCOMPARE(app.project().sequence().find(id)->value("x"), 0.);
    QTest::keyClick(window, Qt::Key_R);
    QCOMPARE(find("monitor")->property("tool").toString(), "rotate");
    click("field-x");
    QTest::keyClick(window, Qt::Key_H);
    QCOMPARE(find("monitor")->property("tool").toString(), "rotate");
    QTest::keyClick(window, Qt::Key_Escape);
    app.preview()->seek(1000000);
    click("split");
    QCOMPARE(app.project().sequence().tracks.first().clips.size(), 2);
    auto width = find("inspector")->width();
    auto height = find("timelinePane")->height();
    QTest::keyClick(window, Qt::Key_Left,
                    Qt::ControlModifier | Qt::AltModifier);
    QTRY_VERIFY(find("inspector")->width() > width);
    QTest::keyClick(window, Qt::Key_Up, Qt::ControlModifier | Qt::AltModifier);
    QTRY_VERIFY(find("timelinePane")->height() > height);
    capture("jian-clip");
    click("addAudio");
    click("showTracks");
    window->resize(1010, 660);
    capture("jian-tracks");
    click("home");
    capture("jian-ask");
    click("cancelSwitch");
    QVERIFY(app.opened());
    QVERIFY(app.modified());
    click("home");
    click("saveSwitch");
    auto saveDialog = window->findChild<QObject *>("saveDialog");
    QVERIFY(saveDialog);
    QTRY_VERIFY(saveDialog->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(saveDialog, "reject"));
    QTRY_VERIFY(!saveDialog->property("visible").toBool());
    // The offscreen platform does not reactivate the parent after file dialogs.
    window->requestActivate();
    QTRY_VERIFY(window->isActive());
    QVERIFY(app.opened());
    QVERIFY(app.modified());
    app.save(project);
    QTRY_VERIFY(!app.busy());
    QVERIFY(!app.modified());
    click("addVideo");
    click("home");
    click("saveSwitch");
    QTRY_VERIFY(!app.opened());
    QVERIFY(QFile::exists(project.toLocalFile() + ".bak"));
    capture("jian-recent");
    click("recent0");
    QTRY_VERIFY(app.opened());
    QVERIFY(!app.modified());
    click("addVideo");
    QFile conflict(project.toLocalFile());
    QVERIFY(conflict.open(QIODevice::Append));
    QCOMPARE(conflict.write(" "), 1);
    conflict.close();
    click("home");
    click("saveSwitch");
    QTRY_COMPARE(errors.size(), 1);
    QVERIFY(app.opened());
    QVERIFY(app.modified());
    QTRY_VERIFY(window->property("reporting").toBool());
    QVERIFY(window->isActive());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!window->property("reporting").toBool());
    auto missing = QUrl::fromLocalFile(dir.filePath("不存在.jian"));
    QVERIFY(QMetaObject::invokeMethod(window, "openExternal",
                                      Q_ARG(QUrl, missing)));
    QTRY_VERIFY(find("discard"));
    click("discard");
    QTRY_COMPARE(errors.size(), 2);
    capture("jian-error");
    QVERIFY(app.opened());
    QVERIFY(app.modified());
    QTRY_VERIFY(window->property("reporting").toBool());
    QVERIFY(window->isActive());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!window->property("reporting").toBool());
    click("home");
    click("discard");
    QVERIFY(!app.opened());
    QCOMPARE(errors.size(), 2);
    QCOMPARE(warnings.size(), 0);
  }
};
QTEST_MAIN(Interaction)
#include "interaction.moc"
