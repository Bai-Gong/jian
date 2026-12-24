#include "project.hpp"
#include <QtTest>
using namespace jian;
namespace {
QByteArray dataOf(QString path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    throw std::runtime_error("read error");
  return file.readAll();
}
} // namespace
class ProjectTests : public QObject {
  Q_OBJECT
  QByteArray legacy;
private slots:
  void initTestCase() { legacy = dataOf(QFINDTESTDATA("v2.jian")); }
  void compatible() {
    auto doc = parse(legacy);
    QCOMPARE(QJsonDocument::fromJson(serialize(doc)),
             QJsonDocument::fromJson(legacy));
    QCOMPARE(doc.sequence().tracks.size(), 3);
    QCOMPARE(doc.sequence().tracks[2].clips[0].stream(), 4);
    QCOMPARE(doc.sequence().tracks[0].clips[0].value("x", 250000), -50.);
    auto path = qEnvironmentVariable("JIAN_VERIFY_DIR");
    if (!path.isEmpty())
      write(QUrl::fromLocalFile(path + "/round.jian"), doc);
  }
  void storage() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto path = dir.filePath("旧工程.jian");
    auto file = QUrl::fromLocalFile(path);
    QFile original(path);
    QVERIFY(original.open(QFile::WriteOnly));
    QCOMPARE(original.write(legacy), legacy.size());
    original.close();
    QByteArray expected;
    auto project = read(file, &expected);
    project.name = "原生编辑";
    auto latest = write(file, project, expected);
    QCOMPARE(dataOf(path + ".bak"), legacy);
    QCOMPARE(read(file).name, project.name);
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                             write(file, project, expected));
    project.name = "第二次编辑";
    write(file, project, latest);
    QCOMPARE(dataOf(path + ".bak"), legacy);
    auto before = dataOf(path);
    project.sequence().tracks[0].clips[0].data["speed"] = 0;
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, write(file, project));
    QCOMPARE(before, dataOf(path));
    project = parse(legacy);
    project.assets.append(project.assets.first());
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, serialize(project));
    project = parse(legacy);
    project.assets.clear();
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, serialize(project));
    project = parse(legacy);
    project.sequence().tracks[1].id = project.sequence().tracks.first().id;
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, serialize(project));
  }
  void insertion() {
    auto p = Project::create();
    p.assets = parse(legacy).assets;
    auto &s = p.sequence();
    QCOMPARE(s.width, 1920);
    QCOMPARE(s.height, 1080);
    QCOMPARE(s.rate(), ye::Rational(30));
    s.fps = 30000. / 1001;
    QCOMPARE(s.rate(), ye::Rational(30000, 1001));
    s.fps = 29.97;
    QCOMPARE(s.rate(), ye::Rational(2997, 100));
    auto ids = s.insert(p.assets.front(), 12500);
    QCOMPARE(ids.size(), 3);
    QCOMPARE(s.tracks.size(), 3);
    QVERIFY(s.find(ids[0])->detached());
    QCOMPARE(s.find(ids[1])->stream(), 1);
    QCOMPARE(s.find(ids[2])->stream(), 4);
    QCOMPARE(s.length(), 2012500.);
    auto next = s.insert(p.assets.front(), 2012500);
    QCOMPARE(s.tracks.size(), 3);
    auto stacked = s.insert(p.assets.front(), 12500);
    QCOMPARE(s.tracks.size(), 6);
    QCOMPARE(s.find(ids.front())->start(), 12500.);
    QCOMPARE(s.find(next.front())->start(), 2012500.);
    QCOMPARE(s.trackOf(stacked.front()), 1);
    QCOMPARE(s.tracks[5].name, "A4");
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, s.move(ids.front(), 2, 0));
    s.tracks[0].locked = true;
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, s.move(ids.front(), 1, 0));
    QCOMPARE(s.erase({ids.front(), ids.back()}), 1);
    QCOMPARE(s.split({ids.front()}, 1000000), 0);
    s.tracks[0].locked = false;
    s.move(stacked.front(), 0, 0);
    QCOMPARE(s.find(stacked.front())->start(), 0.);
    QCOMPARE(s.find(ids.front())->start(), 2000000.);
    QCOMPARE(s.find(next.front())->start(), 4000000.);
    QCOMPARE(parse(serialize(p)).sequence().length(), 6000000.);
  }
  void cuts() {
    auto p = parse(legacy);
    auto &s = p.sequence();
    auto id = s.tracks[0].clips[0].id();
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, s.split({id}, 512500));
    auto &c = s.editable(id);
    c.data["inTransition"] = QJsonValue::Null;
    c.data["effects"] = QJsonArray{};
    c.toggleKey("opacity", 0);
    c.set("opacity", .25, 1000000);
    QCOMPARE(c.value("opacity", 500000), .625);
    c.toggleKey("opacity", 500000);
    QCOMPARE(c.parameter("opacity")["keyframes"].toArray().size(), 3);
    c.toggleKey("opacity", 500000);
    QCOMPARE(s.split({id}, 12500), 0);
    QCOMPARE(s.split({id}, 512500), 1);
    auto &left = s.tracks[0].clips[0];
    auto &right = s.tracks[0].clips[1];
    QCOMPARE(left.id(), id);
    QVERIFY(right.id() != id);
    QCOMPARE(left.out(), right.in());
    QCOMPARE(left.end(), right.start());
    QCOMPARE(left.length() + right.length(), 1000000.);
    QCOMPARE(left.value("x", 250000), -50.);
    QCOMPARE(right.value("x", 250000), 50.);
    QCOMPARE(left.value("opacity", 500000), right.value("opacity", 0));
    right.trim(762500, 900000);
    QCOMPARE(right.in(), 1250000.);
    QCOMPARE(right.out(), 1387500.);
    QCOMPARE(right.value("x", 0), 50.);
    QCOMPARE(right.value("x", 137500), 77.5);
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, left.set("scale", 0, 0));
    auto clip = Clip::create("asset", 0, 1000000);
    clip.data["speed"] = 1.5;
    clip.trim(300000, clip.end());
    QCOMPARE(clip.in(), 450000.);
    QCOMPARE(clip.out(), 1000000.);
    QVERIFY(!serialize(p).isEmpty());
  }
  void reject() {
    QVERIFY_THROWS_EXCEPTION(std::invalid_argument, parse("{}"));
    for (auto key :
         {"name", "width", "easing", "sourceOutUs", "activeSequenceId",
          "sampleRate", "locked", "outTransition"}) {
      auto bad = legacy;
      bad.replace(QByteArray("\"") + key + "\"", "\"removed\"");
      QVERIFY_THROWS_EXCEPTION(std::invalid_argument, parse(bad));
    }
  }
};
QTEST_GUILESS_MAIN(ProjectTests)
#include "project.moc"
