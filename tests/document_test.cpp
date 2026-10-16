// The open design's trust guarantees: saving can't destroy the last good file, files can't run away,
// exports match what's shown, and closing during a build is safe. Runs headless (no window).
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "app/Document.h"

#ifdef __unix__
#include <csignal>
#include <sys/resource.h>
#endif

using namespace facet;

static int fails = 0;
static void check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "✓" : "✗", what);
  fails += !ok;
}
static bool waitBuilt(Document& d, int ms = 60000) {
  QElapsedTimer t;
  t.start();
  while (!d.resultMatchesNodes() && t.elapsed() < ms) {
    QEventLoop loop;
    QTimer::singleShot(20, &loop, &QEventLoop::quit);
    loop.exec();
  }
  return d.resultMatchesNodes();
}
static QByteArray readAll(const QString& f) {
  QFile in(f);
  return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
}
static void write(const QString& f, const QByteArray& data) {
  QFile out(f);
  out.open(QIODevice::WriteOnly);
  out.write(data);
}
static QByteArray design(const QJsonArray& nodes) {
  return QJsonDocument(QJsonObject{{"app", "facet"}, {"version", 2}, {"nodes", nodes}}).toJson();
}

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash must not swallow the results printed before it
  if (argc == 3 && QString(argv[1]) == "--crash-after-edit") {  // child for the recovery test: edit, let the timer autosave, die
    Document d;
    d.enableRecovery(argv[2], 100);
    d.newFromTemplate("solitaire");
    QString err;
    d.save(QString(argv[2]) + "/ring.facet", &err);
    d.setParam(QString::fromStdString(d.nodes().front().id), "size", 9.0);
    QElapsedTimer t;
    t.start();
    while (!QFile::exists(d.recoveryFile()) && t.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (!QFile::exists(d.recoveryFile())) return 7;  // the autosave timer never wrote (not 3: abort() exits with 3 on Windows)
    std::abort();  // no destructors, no cleanup: as if the app crashed
  }
  QTemporaryDir tmp;
  const QString dir = tmp.path();

  // ---- an empty design is not called a solid ----
  {
    Document d;
    waitBuilt(d);
    check(!d.result().stats.hasMetal && !d.result().stats.watertight, "empty design: no metal, not watertight");
  }

  // ---- save: complete or not at all ----
  {
    Document d;
    d.newFromTemplate("solitaire");
    waitBuilt(d);
    const QString file = dir + "/ring.facet";
    QString err;
    check(d.save(file, &err), "save");
    const QByteArray good = readAll(file);
    QString perr;
    check(!Document::fromJson(QJsonDocument::fromJson(good).object(), &perr).empty() && perr.isEmpty(), "saved file reads back");

    // a symlink where the old code put its fixed temporary file must not be followed
    const QString victim = dir + "/victim.txt";
    write(victim, "keep me");
    QFile::link(victim, file + ".tmp");
    check(d.save(file, &err), "save beside a planted .tmp symlink");
    check(readAll(victim) == "keep me", "symlink target untouched");
    QFile::remove(file + ".tmp");

#ifdef __unix__
    // a full disk mid-write: the previous save must survive
    d.setParam(QString::fromStdString(d.nodes().front().id), "size", 9.0);
    std::signal(SIGXFSZ, SIG_IGN);
    rlimit old{}, small{};
    getrlimit(RLIMIT_FSIZE, &old);
    small = old;
    small.rlim_cur = 1024;  // smaller than the design: every write past 1 KB fails like a full disk
    setrlimit(RLIMIT_FSIZE, &small);
    const bool saved = d.save(file, &err);
    setrlimit(RLIMIT_FSIZE, &old);
    check(!saved, "save reports a failed write");
    check(readAll(file) == good, "previous save intact after the failed write");
    std::printf("    error shown: %s\n", qPrintable(err.section('\n', 0, 0)));
    check(QDir(dir).entryList({"ring*"}, QDir::Files).size() == 1, "no partial files left behind");
#endif
  }

  // ---- open: damaged and hostile files ----
  {
    Document d;
    QString err;
    const QString f = dir + "/bad.facet";
    write(f, "{\"app\":\"facet\",\"nodes\":[");
    check(!d.open(f, &err) && err.contains("damaged"), "truncated file refused");
    write(f, design({QJsonObject{{"id", "n1"}, {"type", "box"}}, QJsonObject{{"id", "n1"}, {"type", "sphere"}}}));
    check(!d.open(f, &err) && err.contains("share the id"), "duplicate ids refused");
    write(f, design({QJsonObject{{"type", "box"}}}));
    check(!d.open(f, &err) && err.contains("no id"), "missing id refused");
    QJsonArray many;
    for (size_t i = 0; i <= kMaxNodes; i++) many.append(QJsonObject{{"id", QString("n%1").arg(i + 1)}, {"type", "box"}});
    write(f, design(many));
    check(!d.open(f, &err) && err.contains("steps"), "too many steps refused");
    {
      QFile big(f);
      big.open(QIODevice::WriteOnly);
      big.resize(Document::kMaxFileBytes + 1);  // sparse: no real disk use
    }
    check(!d.open(f, &err) && err.contains("too large"), "oversized file refused before reading");
    check(d.nodes().empty(), "a refused file leaves the open design alone");

    // runaway counts and impossible values are brought back into range
    write(f, design({QJsonObject{{"id", "n1"}, {"type", "circle"}, {"p", QJsonObject{{"d", 40.0}}}},
                     QJsonObject{{"id", "n2"}, {"type", "gemsOnCurve"},
                                 {"p", QJsonObject{{"curve", "n1"}, {"method", "count"}, {"count", 1e15}, {"L", "big"}, {"autoSeat", false}}}},
                     QJsonObject{{"id", "n99999999999999999999"}, {"type", "box"}}}));
    check(d.open(f, &err), "hostile values open");
    const Node& g = d.nodes()[1];
    check(g.num("count") == 2000 && std::holds_alternative<double>(g.p.at("L")), "stone count clamped, wrong type reset");
    check(waitBuilt(d) && d.result().stats.stones == 2000, "builds a bounded number of stones");
    QString id = d.addNode("box");
    check(id == "n3", "new ids continue after the real ones (huge id ignored)");
  }

  // ---- export: never from a stale result ----
  {
    Document d;
    d.newFromTemplate("solitaire");
    waitBuilt(d);
    QString err;
    const QString stl = dir + "/ring.stl";
    d.setParam(QString::fromStdString(d.nodes().front().id), "size", 10.0);  // rebuild starts
    check(!d.exportStl(stl, false, &err) && err.contains("rebuilding"), "export refused while rebuilding");
    check(!QFile::exists(stl), "nothing written");
    check(waitBuilt(d) && d.exportStl(stl, false, &err), "export once current");
    const size_t tris = d.result().metalUnion.tris();
    check(QFileInfo(stl).size() == qint64(84 + 50 * tris), "STL size matches the current metal");
    // casting shrinkage: the same file scaled up about the origin
    auto extent = [](const QString& f) {  // largest |coordinate| in a binary STL
      QFile in(f);
      in.open(QIODevice::ReadOnly);
      const QByteArray b = in.readAll();
      float most = 0;
      for (qsizetype at = 84; at + 50 <= b.size(); at += 50)
        for (int k = 3; k < 12; k++) { float v; std::memcpy(&v, b.constData() + at + k * 4, 4); most = std::max(most, std::fabs(v)); }
      return double(most);
    };
    const QString shrink = dir + "/ring-shrink.stl";
    check(d.exportStl(shrink, false, &err, 1.02) && std::fabs(extent(shrink) / extent(stl) - 1.02) < 1e-4, "shrinkage export is 2 % larger");
    check(!d.exportStl(shrink, false, &err, 3.0), "an absurd scale is refused");
    Document empty;
    waitBuilt(empty);
    check(!empty.exportStl(dir + "/empty.stl", false, &err), "empty design: nothing to export");
  }

  // ---- mesh import: binary STL whose free-text header starts with "solid", ASCII STL, OBJ, bad data ----
  {
    auto tetraStl = [](const char* header) {
      QByteArray b(80, '\0');
      memcpy(b.data(), header, strlen(header));
      quint32 n = 4;
      b.append(reinterpret_cast<const char*>(&n), 4);
      const float v[4][3] = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {0, 0, 10}};
      const int f[4][3] = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
      for (auto& t : f) {
        float rec[12] = {0, 0, 0};
        for (int k = 0; k < 3; k++) for (int c = 0; c < 3; c++) rec[3 + k * 3 + c] = v[t[k]][c];
        b.append(reinterpret_cast<const char*>(rec), 48);
        b.append("\0\0", 2);
      }
      return b;
    };
    QString err;
    const std::string fromSolidHeader = Document::meshData(tetraStl("solid exported by a CAD tool"), false, &err);
    check(!fromSolidHeader.empty() && fromSolidHeader == Document::meshData(tetraStl("binary"), false, &err), "binary STL with a \"solid\" header reads as binary");
    const QByteArray ascii = "solid t\nfacet normal 0 0 -1\nouter loop\nvertex 0 0 0\nvertex 0 10 0\nvertex 10 0 0\nendloop\nendfacet\nendsolid t\n";
    check(!Document::meshData(ascii, false, &err).empty(), "ASCII STL reads");
    check(!Document::meshData("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", true, &err).empty(), "OBJ reads");
    check(Document::meshData("v nan 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n", true, &err).empty() && err.contains("invalid"), "NaN coordinates refused");
    check(Document::meshData("v 0 0 0\nf 1 9 3\n", true, &err).empty(), "faces pointing at missing vertices give no triangles");
    // the parsed data builds into a solid
    Document d;
    d.addNodeWith("importedMesh", {{"data", fromSolidHeader}}, false);
    check(waitBuilt(d) && d.result().stats.watertight && std::fabs(d.result().stats.metalVolume - 1000.0 / 6) < 0.01, "imported tetrahedron is a 166.7 mm³ solid");
  }

  // ---- undo keeps big imported data once and restores it exactly ----
  {
    Document d;
    std::string pos, tri;
    // a closed tetrahedron, padded with many (unused) vertices so the value is large
    pos = "0 0 0 10 0 0 0 10 0 0 0 10 ";
    for (int i = 0; i < 20000; i++) pos += "0.5 0.5 0.5 ";
    tri = "0 2 1 0 1 3 0 3 2 1 2 3";
    const std::string data = pos + "|" + tri;
    QString id = d.addNodeWith("importedMesh", {{"source", std::string("t.stl")}, {"data", data}}, false);
    d.acceptEdit();
    for (int i = 0; i < 40; i++) d.renameNode(id, QString("mesh %1").arg(i));
    for (int i = 0; i < 40; i++) d.undo();
    const Node* n = d.node(id);
    check(n && n->str("data") == data && n->name == "Imported Mesh", "undo restores the imported data exactly");
    for (int i = 0; i < 600; i++) d.renameNode(id, QString("m %1").arg(i));
    int undos = 0;
    while (d.canUndo()) { d.undo(); undos++; }
    check(undos < 600 && undos >= 400, "undo history is bounded");
  }

  // ---- undo: no in-band markers, and big values are freed with the last step that uses them ----
  {
    Document d;
    const std::string marker = std::string("\x01") + "blob:0";  // what the old snapshot format used as a marker
    std::string data = "0 0 0 10 0 0 0 10 0 0 0 10 ";
    for (int i = 0; i < 300000; i++) data += "0.25 0.25 0.25 ";  // ~4.5 MB: well above the JSON of 500 small steps
    data += "|0 2 1 0 1 3 0 3 2 1 2 3";
    QString mesh = d.addNodeWith("importedMesh", {{"source", marker}, {"data", data}}, false);
    d.acceptEdit();
    QString box = d.addNodeWith("box", {}, false);
    d.acceptEdit();
    d.renameNode(box, "renamed");
    d.undo();
    const Node* m = d.node(mesh);
    check(m && m->str("source") == marker && m->str("data") == data, "user text that looks like a marker survives undo exactly");
    const size_t withMesh = d.historyBytes();
    d.removeNode(mesh);
    for (int i = 0; i < 520; i++) d.renameNode(box, QString("b%1").arg(i));  // push the mesh's steps out of the history
    const size_t after = d.historyBytes();
    std::printf("    undo memory: %zu KB with the mesh in history, %zu KB once its steps are gone\n", withMesh / 1024, after / 1024);
    check(withMesh > data.size() && after < data.size() / 2, "a deleted mesh is freed once no undo step uses it");
  }

  // ---- files from before Gems on Curve had its own "lineRows" ----
  {
    const QString f = dir + "/old-rows.facet";
    write(f, design({QJsonObject{{"id", "n1"}, {"type", "circle"}, {"p", QJsonObject{{"d", 20.0}}}},
                     QJsonObject{{"id", "n2"}, {"type", "gemsOnCurve"}, {"p", QJsonObject{{"curve", "n1"}, {"rows", 3.0}, {"L", 1.5}, {"W", 1.5}}}}}));
    Document d;
    QString err;
    check(d.open(f, &err), "old Gems on Curve file opens");
    check(d.nodes()[1].num("lineRows") == 3 && d.nodes()[1].num("rows") == 0, "its rows become stone rows; facet rows back to default");
    waitBuilt(d);
    const int stones = d.result().stats.stones;
    check(stones > 0 && stones % 3 == 0, "three rows of stones, as before");
    const QString again = dir + "/old-rows-saved.facet";
    check(d.save(again, &err), "saved in the current format");
    Document e;
    check(e.open(again, &err) && e.nodes()[1].num("lineRows") == 3 && waitBuilt(e) && e.result().stats.stones == stones, "reopens with the same stones");
  }

  // ---- data embedded in a project is held to the import limits, and the open design is not disturbed ----
  {
    Document d;
    d.newFromTemplate("solitaire");
    waitBuilt(d);
    const size_t before = d.nodes().size();
    std::string big = "0 0 0 1 0 0 0 1 0|";
    for (size_t i = 0; i < 3 * kMaxMeshTris + 3; i++) big += "0 ";
    const QString f = dir + "/embedded.facet";
    write(f, design({QJsonObject{{"id", "n1"}, {"type", "importedMesh"}, {"p", QJsonObject{{"data", QString::fromStdString(big)}}}}}));
    Document other;
    QString err;
    QElapsedTimer t;
    t.start();
    check(other.open(f, &err) && waitBuilt(other), "project with an oversized embedded mesh opens");
    check(!other.result().stats.errors.empty() && QString::fromStdString(other.result().stats.errors[0]).contains("million triangles"), "its mesh is refused with the import limit");
    std::printf("    opened and refused in %lld ms\n", (long long)t.elapsed());
    check(d.nodes().size() == before && d.result().stats.watertight, "the other open design is untouched");
  }

  // ---- crash recovery ----
  {
    const QString rdir = dir + "/recovery";
    const int code = QProcess::execute(QCoreApplication::applicationFilePath(), {"--crash-after-edit", rdir});
    check(code != 0 && code != 7, "child process crashed after the timer autosaved its edit");
    const QStringList orphans = Document::orphanedRecoveries(rdir);
    check(orphans.size() == 1, "its autosave is found as an orphan");
    Document d;
    d.enableRecovery(rdir);
    QString err;
    check(!orphans.isEmpty() && d.openRecovery(orphans.first(), &err), "the orphan opens");
    check(d.nodes().size() > 1 && d.nodes().front().num("size") == 9.0, "the unsaved edit (size 9) is back");
    check(d.dirty() && d.path() == rdir + "/ring.facet", "as unsaved changes to the file it came from");
    check(!QFile::exists(orphans.value(0)) && Document::orphanedRecoveries(rdir).isEmpty(), "the orphan is gone; this design's own autosave is not an orphan");
    check(QFile::exists(d.recoveryFile()), "and the recovered changes are protected again");
    check(d.save(d.path(), &err) && !QFile::exists(d.recoveryFile()), "saving removes the recovery file");
    if (!d.nodes().empty()) d.setParam(QString::fromStdString(d.nodes().front().id), "size", 10.0);
    check(!d.nodes().empty() && d.writeRecovery() && QFile::exists(d.recoveryFile()), "a new edit is autosaved");
  }
  {
    const QString rdir = dir + "/recovery2";
    QString file;
    {
      Document d;
      d.enableRecovery(rdir);
      d.newFromTemplate("stud");
      check(d.writeRecovery() && !QFile::exists(d.recoveryFile()), "nothing unsaved: no recovery file");
      d.setParam(QString::fromStdString(d.nodes().front().id), "L", 5.0);
      d.writeRecovery();
      file = d.recoveryFile();
      check(QFile::exists(file), "unsaved edit autosaved");
    }
    check(!QFile::exists(file) && Document::orphanedRecoveries(rdir).isEmpty(), "closing normally (discard) removes it");
  }

  // ---- closing during a long build ----
  {
    auto* d = new Document;
    d->newFromTemplate("tennis");  // ~1 s to build; queued behind the new document's empty build
    {
      QEventLoop loop;  // the empty build lands, which starts the tennis build
      QObject::connect(d, &Document::evaluated, &loop, &QEventLoop::quit);
      loop.exec();
    }
    QThread::msleep(50);
    check(!d->resultMatchesNodes() && d->nodes().size() > 1, "tennis build running when the design closes");
    delete d;  // the worker owns its engine and snapshot: nothing here is touched after this
    QThread::msleep(2500);
    check(true, "closed mid-build without a crash");
  }

  std::printf("document_test: %d failure(s)\n", fails);
  return fails ? 1 : 0;
}
