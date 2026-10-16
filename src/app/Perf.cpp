#include "Perf.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPointer>
#include <QSysInfo>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>

#include "Document.h"
#include "MainWindow.h"
#include "Viewport.h"

#if defined(Q_OS_WIN)
#define NOMINMAX  // windows.h min/max macros would break std::min / std::max below
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#elif defined(Q_OS_MACOS)
#include <mach/mach.h>
#include <sys/resource.h>
#else
#include <cstring>
#endif

using namespace facet;

namespace {

struct Memory { double resident = 0, peak = 0; };  // MB
Memory memory() {
  Memory m;
#if defined(Q_OS_WIN)
  PROCESS_MEMORY_COUNTERS pmc{};
  if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) { m.resident = pmc.WorkingSetSize / 1048576.0; m.peak = pmc.PeakWorkingSetSize / 1048576.0; }
#elif defined(Q_OS_MACOS)
  mach_task_basic_info info{};
  mach_msg_type_number_t n = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, task_info_t(&info), &n) == KERN_SUCCESS) m.resident = info.resident_size / 1048576.0;
  rusage ru{};
  if (getrusage(RUSAGE_SELF, &ru) == 0) m.peak = ru.ru_maxrss / 1048576.0;  // bytes on macOS
#else
  QFile f("/proc/self/status");
  if (f.open(QIODevice::ReadOnly))
    for (const QByteArray& line : f.readAll().split('\n')) {
      if (line.startsWith("VmRSS:")) m.resident = line.mid(6).trimmed().split(' ')[0].toDouble() / 1024;
      if (line.startsWith("VmHWM:")) m.peak = line.mid(6).trimmed().split(' ')[0].toDouble() / 1024;
    }
#endif
  return m;
}

double pct(std::vector<double> v, double p) {
  if (v.empty()) return NAN;
  std::sort(v.begin(), v.end());
  const size_t i = size_t(std::clamp(std::ceil(p * double(v.size())) - 1, 0.0, double(v.size() - 1)));
  return v[i];
}

/** Runs the event loop until done() (checked every 4 ms) or the timeout. gaps: the time between checks, so its
    largest value is the longest the UI thread was unable to answer. */
bool runUntil(const std::function<bool()>& done, int timeoutMs, std::vector<double>* gaps = nullptr) {
  QEventLoop loop;
  QTimer tick;
  tick.setTimerType(Qt::PreciseTimer);
  tick.setInterval(4);
  QElapsedTimer t;
  t.start();
  qint64 last = t.nsecsElapsed();
  bool ok = false;
  QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
    const qint64 now = t.nsecsElapsed();
    if (gaps) gaps->push_back((now - last) / 1e6);
    last = now;
    if (done()) { ok = true; loop.quit(); }
    else if (t.elapsed() > timeoutMs) loop.quit();
  });
  tick.start();
  loop.exec();
  return ok;
}

/** Frames the window has drawn (QRhiWidget::frameSubmitted), counted from when it was first asked. */
int& frames(Viewport* v) {
  static std::map<Viewport*, int> count;
  if (!count.count(v)) {
    QObject::connect(v, &QRhiWidget::frameSubmitted, v, [v] { count[v]++; });
    QObject::connect(v, &QObject::destroyed, [v] { count.erase(v); });  // a later view may get the same address
  }
  return count[v];
}

/** Built from the latest change and drawn: the view has the result and has drawn a frame since. */
bool shown(MainWindow& w, int& sinceFrame) {
  Viewport* v = w.viewport();
  if (!w.document()->resultMatchesNodes() || !v->synced()) { sinceFrame = -1; v->update(); return false; }
  if (sinceFrame < 0) { sinceFrame = frames(v); v->update(); return false; }
  return frames(v) > sinceFrame;
}
bool waitShown(MainWindow& w, int timeoutMs, std::vector<double>* gaps = nullptr) {
  int since = -1;
  frames(w.viewport());
  return runUntil([&] { return shown(w, since); }, timeoutMs, gaps);
}

std::map<std::string, Value> over(const std::string& type, std::map<std::string, Value> o) {
  auto p = builder(type)->defaults;
  for (auto& [k, v] : o) p[k] = v;
  return p;
}

struct Design {
  QString key, label;
  QString file;
  // an edit of the first step (everything rebuilds) and of the last (only it rebuilds): node, key, two values
  QString fullNode; std::string fullKey; double full[2];
  QString lastNode; std::string lastKey; double last[2];
};

}  // namespace

int runPerf(MainWindow& w, const QString& dir) {
  QDir().mkpath(dir);
  int problems = 0;
  QJsonObject out;
  const Memory atStart = memory();
  {
    QJsonObject env;
    env["os"] = QSysInfo::prettyProductName();
    env["cpu"] = QSysInfo::currentCpuArchitecture();
    env["threads"] = QThread::idealThreadCount();
    env["qt"] = qVersion();
    env["ci"] = !qEnvironmentVariable("CI").isEmpty();
    env["startMB"] = atStart.resident;
    out["environment"] = env;
  }
  std::printf("perf: %s, %s, %d threads, Qt %s; %.0f MB at start\n", qPrintable(QSysInfo::prettyProductName()), qPrintable(QSysInfo::currentCpuArchitecture()),
              QThread::idealThreadCount(), qVersion(), atStart.resident);

  // ---- the three designs, written as files the way a designer would have them ----
  std::vector<Design> designs;
  auto write = [&](const QString& key, const std::function<void(Document&)>& make) {
    Document d;
    make(d);
    const QString f = dir + "/" + key + ".facet";
    QString err;
    if (!d.save(f, &err)) { std::printf("✗ could not write %s: %s\n", qPrintable(f), qPrintable(err)); problems++; }
    return f;
  };
  designs.push_back({"S", "Solitaire", write("S", [](Document& d) { d.newFromTemplate("solitaire"); }), "n1", "size", {7.0, 6.5}, "n3", "tip", {1.0, 0.9}});
  designs.push_back({"M", "Tennis bracelet", write("M", [](Document& d) { d.newFromTemplate("tennis"); }), "n1", "w", {63.0, 62.0}, "n3", "dia", {0.85, 0.8}});
  {
    QString dome, pave, beads;
    const QString f = write("L", [&](Document& d) {
      using S = std::string;
      dome = d.addNodeWith("sphere", over("sphere", {{"d", 18.0}}), false);
      const QString reg = d.addNodeWith("circle", over("circle", {{"d", 15.0}, {"cz", 12.0}}), false);
      pave = d.addNodeWith("autoPave", over("autoPave", {{"target", dome.toStdString()}, {"region", reg.toStdString()}, {"L", 0.9}, {"W", 0.9}}), false);
      beads = d.addNodeWith("paveBeads", over("paveBeads", {{"gems", pave.toStdString()}}), false);
      d.acceptEdit();
    });
    designs.push_back({"L", "Pavé dome", f, dome, "d", {18.2, 18.0}, beads, "dia", {0.6, 0.55}});
  }

  // limits per design (PERFORMANCE.md)
  const std::map<std::string, std::map<QString, double>> limit = {
      {"T1", {{"S", 1.5}, {"M", 2.5}, {"L", 10}}}, {"T2", {{"S", 0.25}, {"M", 0.25}, {"L", 0.25}}}, {"T3", {{"S", 1.0}, {"M", 1.5}, {"L", 8}}},
      {"T4", {{"S", 0.5}, {"M", 0.5}, {"L", 3}}},  {"T5", {{"S", 100}, {"M", 100}, {"L", 250}}},    {"T6", {{"S", 33}, {"M", 33}, {"L", 50}}},
  };
  QString device;
  bool softwareGpu = false;
  int misses = 0;
  struct Row { QString metric, design; double value; double target; QString unit; QString verdict; };
  std::vector<Row> rows;
  auto judge = [&](const std::string& t, const QString& design, double value, const QString& unit, bool judged = true) {
    const double lim = limit.at(t).at(design);
    const QString verdict = std::isnan(value) ? "not measured" : !judged ? "recorded (no GPU)" : value <= lim ? "✓" : "✗";
    if (verdict == "✗") misses++;
    rows.push_back({QString::fromStdString(t), design, value, lim, unit, verdict});
  };

  QJsonArray perDesign;
  for (const Design& ds : designs) {
    QJsonObject r;
    r["design"] = ds.key;
    r["label"] = ds.label;
    std::printf("perf: %s (%s)\n", qPrintable(ds.key), qPrintable(ds.label));
    // open: cold (first time in this process, empty caches) and warm, each in a fresh window
    std::vector<double> opens;
    double cold = NAN;
    for (int i = 0; i < 6; i++) {
      MainWindow* x = MainWindow::newWindow();
      x->resize(1440, 900);
      runUntil([] { return true; }, 50);
      QElapsedTimer t;
      t.start();
      QString err;
      const bool ok = x->document()->open(ds.file, &err) && waitShown(*x, 120000);
      const double s = t.nsecsElapsed() / 1e9;
      if (!ok) { std::printf("✗ %s did not open and draw: %s\n", qPrintable(ds.key), qPrintable(err)); problems++; }
      else if (i == 0) cold = s;
      else opens.push_back(s);
      if (i == 0 && ok) {
        const auto& st = x->document()->result().stats;
        r["stones"] = st.stones;
        r["triangles"] = double(st.tris);
        r["metalGrams"] = st.metalGrams;
        r["watertight"] = st.watertight;
        device = x->viewport()->graphics(&softwareGpu);
      }
      x->close();
      runUntil([] { return true; }, 50);
    }
    r["openColdS"] = cold;
    r["openP50S"] = pct(opens, 0.5);
    r["openP95S"] = pct(opens, 0.95);
    judge("T1", ds.key, std::max(cold, pct(opens, 0.95)), "s");  // the first open after launch counts

    // the rest in the main window
    QString err;
    if (!w.document()->open(ds.file, &err) || !waitShown(w, 120000)) { std::printf("✗ %s: %s\n", qPrintable(ds.key), qPrintable(err)); problems++; continue; }
    std::vector<double> saves;
    for (int i = 0; i < 8; i++) {
      QElapsedTimer t;
      t.start();
      if (!w.document()->save(dir + "/" + ds.key + "-saved.facet", &err)) problems++;
      saves.push_back(t.nsecsElapsed() / 1e9);
    }
    r["saveP50S"] = pct(saves, 0.5);
    r["saveP95S"] = pct(saves, 0.95);
    judge("T2", ds.key, pct(saves, 0.95), "s");

    auto edits = [&](const QString& node, const std::string& key, const double* vals, int n, std::vector<double>& gaps) {
      std::vector<double> times;
      for (int i = 0; i < n; i++) {
        QElapsedTimer t;
        t.start();
        w.document()->setParam(node, key, vals[i % 2], false);
        if (!waitShown(w, 120000, &gaps)) { std::printf("✗ %s: edit of %s did not finish\n", qPrintable(ds.key), key.c_str()); problems++; break; }
        times.push_back(t.nsecsElapsed() / 1e9);
      }
      return times;
    };
    std::vector<double> gaps;
    const auto full = edits(ds.fullNode, ds.fullKey, ds.full, 6, gaps);
    const auto last = edits(ds.lastNode, ds.lastKey, ds.last, 6, gaps);
    r["fullEditP50S"] = pct(full, 0.5);
    r["fullEditP95S"] = pct(full, 0.95);
    r["lastEditP50S"] = pct(last, 0.5);
    r["lastEditP95S"] = pct(last, 0.95);
    r["uiGapP95Ms"] = pct(gaps, 0.95);
    r["uiGapMaxMs"] = pct(gaps, 1.0);
    judge("T3", ds.key, pct(full, 0.95), "s");
    judge("T4", ds.key, pct(last, 0.95), "s");
    judge("T5", ds.key, pct(gaps, 1.0), "ms");

    // orbit: a right-button drag, one step per drawn frame
    Viewport* v = w.viewport();
    std::vector<double> frameMs;
    {
      const QPointF c(v->width() / 2.0, v->height() / 2.0);
      QMouseEvent press(QEvent::MouseButtonPress, c, v->mapToGlobal(c), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
      QApplication::sendEvent(v, &press);
      QElapsedTimer t;
      t.start();
      qint64 prev = -1;
      int step = 0;
      const int want = 90;
      QMetaObject::Connection conn = QObject::connect(v, &QRhiWidget::frameSubmitted, v, [&] {
        const qint64 now = t.nsecsElapsed();
        if (prev >= 0) frameMs.push_back((now - prev) / 1e6);
        prev = now;
        if (++step > want) return;
        const QPointF p = c + QPointF(3.0 * (step % 120), 0);
        QMouseEvent move(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(v, &move);
      });
      v->update();
      runUntil([&] { return step > want; }, 60000);
      QObject::disconnect(conn);
      QMouseEvent rel(QEvent::MouseButtonRelease, c, v->mapToGlobal(c), Qt::RightButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(v, &rel);
    }
    r["frameP50Ms"] = pct(frameMs, 0.5);
    r["frameP95Ms"] = pct(frameMs, 0.95);
    r["frameP99Ms"] = pct(frameMs, 0.99);
    r["frames"] = int(frameMs.size());
    judge("T6", ds.key, pct(frameMs, 0.95), "ms", !softwareGpu && qEnvironmentVariable("CI").isEmpty());
    r["residentMB"] = memory().resident;
    perDesign.append(r);
    std::printf("    open %.2f s cold, %.2f / %.2f s p50 / p95 · save %.3f s · full edit %.2f s · last-step edit %.2f s · UI stall max %.0f ms · frame p95 %.1f ms · %.0f MB\n",
                cold, pct(opens, 0.5), pct(opens, 0.95), pct(saves, 0.95), pct(full, 0.95), pct(last, 0.95), pct(gaps, 1.0), pct(frameMs, 0.95), memory().resident);
  }
  out["designs"] = perDesign;
  out["gpu"] = QJsonObject{{"device", device}, {"software", softwareGpu}};

  // ---- several designs open at once ----
  w.document()->newDesign();
  waitShown(w, 10000);
  const QStringList cycle = {"solitaire", "tennis", "halo", "eternity", "pendant", "necklace", "stud", "cluster"};
  QStringList files;
  for (const QString& k : cycle) files << write("multi-" + k, [&](Document& d) { d.newFromTemplate(k.toStdString()); });
  QJsonArray multi;
  const double before = memory().resident;
  for (int n : {1, 5, 20}) {
    std::vector<QPointer<MainWindow>> wins;
    std::vector<double> gaps;
    QElapsedTimer t;
    t.start();
    for (int i = 0; i < n; i++) {
      MainWindow* x = MainWindow::newWindow();
      QString err;
      if (!x->document()->open(files[i % files.size()], &err)) { std::printf("✗ %s\n", qPrintable(err)); problems++; }
      wins.push_back(x);
    }
    const bool all = runUntil([&] {
      bool done = true;
      for (auto& x : wins) {
        done = done && x && x->document()->resultMatchesNodes() && x->viewport()->synced();
        if (x) x->viewport()->update();
      }
      return done;
    }, 300000, &gaps);
    const double s = t.nsecsElapsed() / 1e9;
    runUntil([] { return false; }, 500);  // let the last frames draw
    const Memory m = memory();
    if (!all) { std::printf("✗ %d designs did not all build\n", n); problems++; }
    QJsonObject o{{"designs", n}, {"allBuiltS", s}, {"residentMB", m.resident}, {"peakMB", m.peak}, {"uiGapMaxMs", pct(gaps, 1.0)}, {"uiGapP95Ms", pct(gaps, 0.95)}};
    std::printf("perf: %2d open designs: all built in %.2f s, %.0f MB resident (peak %.0f), UI stall max %.0f ms\n", n, s, m.resident, m.peak, pct(gaps, 1.0));
    const double memLimit = n == 1 ? 400 : n == 5 ? 900 : 2560;
    rows.push_back({"T7", QString("%1 open").arg(n), m.resident, memLimit, "MB", m.resident <= memLimit ? "✓" : "✗"});
    if (m.resident > memLimit) misses++;
    if (n > 1) {
      const double lim = n == 5 ? 10 : 30;
      rows.push_back({"T8", QString("%1 open").arg(n), s, lim, "s", s <= lim ? "✓" : "✗"});
      if (s > lim) misses++;
    }
    for (auto& x : wins) if (x) x->close();
    runUntil([&] { return std::none_of(wins.begin(), wins.end(), [](auto& x) { return !x.isNull(); }); }, 20000);
    runUntil([] { return false; }, 500);
    const double after = memory().resident;
    o["residentAfterCloseMB"] = after;
    multi.append(o);
    if (n == 20) {
      const double ratio = after / std::max(1.0, before);
      rows.push_back({"T9", "20 closed", ratio, 1.5, "×", ratio <= 1.5 ? "✓" : "✗"});
      if (ratio > 1.5) misses++;
      std::printf("perf: after closing them %.0f MB resident (%.0f MB before opening: ×%.2f)\n", after, before, ratio);
    }
  }
  out["multi"] = multi;

  // ---- report ----
  std::printf("\nperf: graphics %s%s\n", qPrintable(device), softwareGpu ? " (software / virtual: frame times recorded, not judged)" : "");
  std::printf("%-4s %-34s %-9s %10s %10s  %s\n", "", "metric", "design", "measured", "target", "");
  static const std::map<QString, const char*> names = {{"T1", "open → drawn (worst of cold, p95)"}, {"T2", "save, p95"}, {"T3", "full edit → drawn, p95"},
                                                       {"T4", "last-step edit → drawn, p95"}, {"T5", "longest UI stall while rebuilding"},
                                                       {"T6", "frame interval orbiting, p95"}, {"T7", "memory resident"}, {"T8", "open all → built"},
                                                       {"T9", "memory after closing ÷ before"}};
  QJsonArray judged;
  for (const Row& r : rows) {
    std::printf("%-4s %-34s %-9s %9.3g%-1s %9.3g%-1s  %s\n", qPrintable(r.metric), names.at(r.metric), qPrintable(r.design), r.value, qPrintable(r.unit), r.target,
                qPrintable(r.unit), qPrintable(r.verdict));
    judged.append(QJsonObject{{"target", r.metric}, {"design", r.design}, {"value", r.value}, {"limit", r.target}, {"unit", r.unit}, {"verdict", r.verdict}});
  }
  out["targets"] = judged;
  out["missed"] = misses;
  out["problems"] = problems;
  QFile f(dir + "/perf.json");
  if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(out).toJson()) < 0) problems++;
  std::printf("perf: %d target(s) missed, %d problem(s); %s\n", misses, problems, qPrintable(dir + "/perf.json"));
  return problems;
}
