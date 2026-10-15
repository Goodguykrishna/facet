#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QThread>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QCommandLineParser>
#include <QStyleFactory>
#include <QTimer>

#include "Document.h"
#include "MainWindow.h"
#include "Viewport.h"
#include "core/builder_util.h"
#include "core/graph.h"

// Blender-like dark theme.
static const char* kStyle = R"(
QWidget { font-size: 12px; }
QMainWindow, QDockWidget, QScrollArea, QScrollArea > QWidget > QWidget { background: #2b2b2b; color: #e2e2e2; }
QDockWidget::title { background: #3a3a3a; padding: 5px 8px; font-weight: 600; }
QMenuBar { background: #3a3a3a; }
QMenuBar::item:selected { background: #4a4a4a; }
QMenu { background: #252525; border: 1px solid #111; padding: 4px; }
QMenu::item { padding: 5px 22px; border-radius: 4px; }
QMenu::item:selected { background: #4772b3; }
QToolBar#ribbon { background: #303030; border: 0; border-bottom: 1px solid #161616; spacing: 0; }
QToolBar { background: transparent; border: 0; spacing: 2px; }
QToolButton { color: #e2e2e2; padding: 4px 8px; border-radius: 5px; min-width: 64px; }
QToolButton:hover { background: #4a4a4a; }
QTabBar#ribbonTabs::tab { background: transparent; color: #a8a8a8; padding: 4px 14px; border: 0; border-bottom: 2px solid transparent; }
QTabBar#ribbonTabs::tab:selected { color: #fff; border-bottom: 2px solid #4772b3; }
QTabBar::tab { background: #303030; color: #bbb; padding: 5px 12px; border: 1px solid #1d1d1d; }
QTabBar::tab:selected { background: #3a3a3a; color: #fff; }
QWidget#vpHeader { background: #303030; border-bottom: 1px solid #161616; }
QWidget#seg QPushButton { background: #3d3d3d; color: #cfcfcf; border: 1px solid #1a1a1a; padding: 4px 11px; }
QWidget#seg QPushButton:hover { background: #4a4a4a; }
QWidget#seg QPushButton:checked { background: #4772b3; color: #fff; }
QTreeWidget, QListWidget, QTextBrowser { background: #262626; color: #e2e2e2; border: 0; outline: 0; }
QTreeWidget::item { padding: 4px 2px; }
QTreeWidget::item:selected, QListWidget::item:selected { background: #33476b; color: #fff; }
QComboBox { background: #2f2f2f; color: #e2e2e2; border: 1px solid #1a1a1a; border-radius: 4px; padding: 3px 8px; min-height: 16px; }
QComboBox QAbstractItemView { background: #252525; selection-background-color: #4772b3; }
QCheckBox::indicator { width: 15px; height: 15px; }
QLabel#propTitle { font-size: 14px; font-weight: 600; color: #fff; padding-top: 2px; }
QLabel#hint { color: #9a9a9a; }
QStatusBar { background: #3a3a3a; color: #cfcfcf; }
QStatusBar QLabel { padding: 0 6px; }
QListWidget#gemLib { background: #232323; border-radius: 4px; }
QLabel#section { color: #9a9a9a; font-weight: 600; font-size: 11px; padding-top: 8px; letter-spacing: 0.5px; }
QLabel#gemTitle { color: #fff; font-size: 13px; padding: 4px 2px; }
QLabel#prompt { background: #3b3424; color: #ffd98a; padding: 6px 12px; border-bottom: 1px solid #161616; font-size: 13px; }
QLabel#coords { color: #bdbdbd; padding: 0 10px; }
QPushButton#bigBtn { background: #c9b458; color: #1d1d1d; font-weight: 700; padding: 8px; border-radius: 6px; font-size: 13px; }
QPushButton#bigBtn:hover { background: #d8c46a; }
QPushButton#toggle { background: #3d3d3d; padding: 4px 10px; }
QPushButton#toggle:checked { background: #4772b3; color: #fff; }
QToolBar#leftTools { background: #2b2b2b; border-right: 1px solid #161616; spacing: 1px; padding: 2px; }
QToolBar#leftTools QToolButton { min-width: 0; padding: 4px; }
QListWidget#gemLib::item { color: #cfcfcf; border-radius: 6px; padding: 2px; }
QListWidget#gemLib::item:selected { background: #33476b; }
QToolButton#tplBtn { background: #3d3d3d; border: 1px solid #1a1a1a; padding: 4px 12px; min-width: 0; }
QToolButton#tplBtn::menu-indicator { image: none; }
QLineEdit { background: #1f1f1f; color: #eee; border: 1px solid #1a1a1a; border-radius: 4px; padding: 3px 6px; }
QPushButton { background: #545454; color: #eee; border: 1px solid #222; border-radius: 4px; padding: 4px 10px; }
QScrollBar:vertical { background: #262626; width: 10px; }
QScrollBar::handle:vertical { background: #4a4a4a; border-radius: 4px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
)";

// ---- --selftest: drive the real UI with synthetic mouse events and check the design after each step
static bool waitIdle(MainWindow& w, int ms = 8000) {
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < ms) {
    QApplication::processEvents(QEventLoop::AllEvents, 30);
    w.viewport()->update();
    if (w.document()->resultMatchesNodes() && w.viewport()->synced()) {
      for (int i = 0; i < 5; i++) QApplication::processEvents(QEventLoop::AllEvents, 20);
      return true;
    }
    QThread::msleep(15);
  }
  return false;
}
static void click(QWidget* v, QPointF p, Qt::KeyboardModifiers mod = Qt::NoModifier) {
  QMouseEvent move(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::NoButton, Qt::NoButton, mod);
  QApplication::sendEvent(v, &move);
  QMouseEvent press(QEvent::MouseButtonPress, p, v->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton, mod);
  QApplication::sendEvent(v, &press);
  QMouseEvent rel(QEvent::MouseButtonRelease, p, v->mapToGlobal(p), Qt::LeftButton, Qt::NoButton, mod);
  QApplication::sendEvent(v, &rel);
}
static void dragFrom(QWidget* v, QPointF a, QPointF b) {
  QMouseEvent press(QEvent::MouseButtonPress, a, v->mapToGlobal(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(v, &press);
  for (int i = 1; i <= 10; i++) {
    QPointF p = a + (b - a) * (i / 10.0);
    QMouseEvent mv(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(v, &mv);
  }
  QMouseEvent rel(QEvent::MouseButtonRelease, b, v->mapToGlobal(b), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QApplication::sendEvent(v, &rel);
}
static int selftest(MainWindow& w, const QString& shotDir) {
  using namespace facet;
  int fails = 0;
  auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "  ✓" : "  ✗", what); fails += !ok; };
  Document* d = w.document();
  Viewport* v = w.viewport();
  waitIdle(w);
  // 1. Front view, draw a 17.3 mm circle by clicking centre + radius
  v->viewFrom({0, -1, 0});
  waitIdle(w);
  w.runBuilder("circle");
  click(v, v->screenOf({0, 0, 0}));
  click(v, v->screenOf({8.65, 0, 0}));
  waitIdle(w);
  facet::Node c = d->nodes().empty() ? facet::Node{} : d->nodes().back();  // copy: the node list grows below
  check(c.type == "circle" && c.str("plane") == "front" && std::fabs(c.num("d") - 17.3) < 0.3, "draw circle by clicking (front plane, Ø≈17.3)");
  // 2. circle is selected → Ring from Curve uses it (pre-select, like Matrix)
  w.runBuilder("ringFromCurve");
  waitIdle(w);
  facet::Node ring = d->nodes().back();
  check(ring.type == "ringFromCurve" && ring.str("curve") == c.id && d->result().stats.metalGrams > 1, "ring from the drawn circle (pre-selected)");
  // 3. click two stones onto the top of the ring
  v->viewFrom({0.2f, -0.6f, 0.8f});
  waitIdle(w);
  w.runBuilder("gemsOnSurface", {{"L", 1.5}, {"W", 1.5}, {"cut", std::string("brilliant")}, {"shape", std::string("round")}, {"depth", 61.5}});
  double top = 8.65 + 1.9;
  click(v, v->screenOf({-0.9, 0, top}));
  waitIdle(w);
  click(v, v->screenOf({0.9, 0, top}));
  waitIdle(w);
  QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
  QApplication::sendEvent(v, &enter);
  waitIdle(w);
  int stones = d->result().stats.stones;
  check(stones == 2, "click 2 stones onto the metal");
  // 4. gumball: drag the stones +X by grabbing the X arrow
  const QString gemId = d->selected();
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  for (auto& p : d->result().parts)
    if (QString::fromStdString(p.nodeId) == gemId && p.role == Part::Gem) for (auto& f : p.frames) { lo = {std::min(lo.x, f.o.x), std::min(lo.y, f.o.y), std::min(lo.z, f.o.z)}; hi = {std::max(hi.x, f.o.x), std::max(hi.y, f.o.y), std::max(hi.z, f.o.z)}; }
  V3 cen = (lo + hi) * 0.5;
  check(stones == 2 && !gemId.isEmpty(), "stones selected after placing");
  waitIdle(w);
  {
    double L = v->gizmoLength();
    // the gizmo sits at the selection's bounding-box centre (gem meshes), recompute it the same way
    V3 blo{1e9, 1e9, 1e9}, bhi{-1e9, -1e9, -1e9};
    for (auto& p : d->result().parts)
      if (QString::fromStdString(p.nodeId) == gemId)
        for (auto& f : p.frames) for (size_t i = 0; i < p.mesh.pos.size(); i += 9) { V3 q = f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}); blo = {std::min(blo.x, q.x), std::min(blo.y, q.y), std::min(blo.z, q.z)}; bhi = {std::max(bhi.x, q.x), std::max(bhi.y, q.y), std::max(bhi.z, q.z)}; }
    cen = (blo + bhi) * 0.5;
    QPointF a = v->screenOf(cen + V3{0.6 * L, 0, 0}), tip = v->screenOf(cen + V3{L, 0, 0}), o = v->screenOf(cen);
    QPointF dir = tip - o;
    double l = std::hypot(dir.x(), dir.y());
    dragFrom(v, a, a + dir / l * 80);
    waitIdle(w);
    double moved = 0;
    for (auto& n : d->nodes()) if (QString::fromStdString(n.id) == gemId) { double sc; bool id; moved = nodeXform(n, sc, id).o.x; }
    std::printf("    gumball moved the stones %.2f mm along X\n", moved);
    check(moved > 0.5, "gumball: drag the X arrow moves the stones");
  }
  // 5. Top view, draw a closed polyline (triangle) and turn it into a custom gem
  v->viewFrom({0, 0, 1});
  waitIdle(w);
  w.runBuilder("drawnCurve");
  QPointF a = v->screenOf({20, 0, 0}), b = v->screenOf({26, 0, 0}), cc = v->screenOf({23, 5, 0});
  click(v, a); click(v, b); click(v, cc); click(v, a);  // click the start again = closed
  waitIdle(w);
  const facet::Node* cv = &d->nodes().back();
  check(cv->type == "drawnCurve" && cv->flag("closed"), "draw a closed curve by clicking");
  w.runBuilder("customGem");
  waitIdle(w);
  check(d->nodes().back().type == "customGem" && d->result().stats.stones == 3, "custom gem from the drawn curve");
  w.grab().save(shotDir + "/selftest.png");
  std::printf("selftest: %d failure(s); metal %.3f g, %d stones, %s\n", fails, d->result().stats.metalGrams, d->result().stats.stones, d->result().stats.watertight ? "watertight" : "NOT watertight");
  return fails;
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QApplication::setApplicationName("Facet");
  QApplication::setOrganizationName("Facet");
  QApplication::setApplicationVersion("0.4.0");
  QApplication::setStyle(QStyleFactory::create("Fusion"));
  QPalette pal;
  pal.setColor(QPalette::Window, QColor(43, 43, 43));
  pal.setColor(QPalette::WindowText, QColor(226, 226, 226));
  pal.setColor(QPalette::Base, QColor(38, 38, 38));
  pal.setColor(QPalette::Text, QColor(226, 226, 226));
  pal.setColor(QPalette::Button, QColor(61, 61, 61));
  pal.setColor(QPalette::ButtonText, QColor(226, 226, 226));
  pal.setColor(QPalette::Highlight, QColor(71, 114, 179));
  pal.setColor(QPalette::HighlightedText, Qt::white);
  app.setPalette(pal);
  app.setStyleSheet(kStyle);

  // Text builder: glyph outlines from the system font engine (core stays UI-free)
  facet::setTextOutlines([](const std::string& text, const std::string& family, double size, bool bold, double spacing) {
    QFont f(QString::fromStdString(family));
    f.setPixelSize(200);
    f.setBold(bold);
    QFontMetricsF fm(f);
    double k = size / std::max(1.0, fm.capHeight());  // letter height = capital height in mm
    f.setLetterSpacing(QFont::AbsoluteSpacing, spacing / k);
    QPainterPath path;
    path.addText(0, 0, f, QString::fromStdString(text));
    std::vector<std::vector<facet::V2>> out;
    for (const QPolygonF& poly : path.toSubpathPolygons()) {
      std::vector<facet::V2> o;
      for (const QPointF& q : poly) o.push_back({q.x() * k, -q.y() * k});
      if (o.size() > 2) out.push_back(std::move(o));
    }
    return out;
  });

  QCommandLineParser cli;
  QCommandLineOption selftestOpt("selftest", "Drive the UI with synthetic input, check results, save a screenshot into <dir>.", "dir");
  cli.addOption(selftestOpt);
  QCommandLineOption tplOpt("template", "Start from a design template (screenshot checks).", "key");
  QCommandLineOption selOpt("select", "Select a node id after loading (screenshot checks).", "id");
  cli.addOption(tplOpt);
  cli.addOption(selOpt);
  QCommandLineOption shot("shot", "Render one frame of the default design to <png> and quit (for automated checks).", "png");
  cli.addOption(shot);
  cli.addPositionalArgument("file", "Design to open (.facet)");
  cli.process(app);

  MainWindow w;
  if (!cli.positionalArguments().isEmpty()) {
    QString err;
    w.document()->open(cli.positionalArguments().first(), &err);
  }
  if (cli.isSet(tplOpt)) w.document()->newFromTemplate(cli.value(tplOpt).toStdString());
  if (cli.isSet(selOpt)) w.document()->select(cli.value(selOpt));
  w.show();
  if (cli.isSet(selftestOpt)) return selftest(w, cli.value(selftestOpt));

  if (cli.isSet(shot)) {
    const QString out = cli.value(shot);
    auto* timer = new QTimer(&w);
    QObject::connect(timer, &QTimer::timeout, &w, [&w, out, timer] {
      static int ticks = 0;
      if ((!w.viewport()->ready() || !w.document()->resultMatchesNodes()) && ++ticks < 400) return;
      timer->stop();
      w.viewport()->frameAll();
      QTimer::singleShot(900, &w, [&w, out] {
        w.grab().save(out);
        const auto& s = w.document()->result().stats;
        std::printf("shot %s  metal %.3f g  stones %d  %.3f ct  %.0f ms  %s\n", qPrintable(out), s.metalGrams, s.stones, s.carats, s.ms, s.watertight ? "watertight" : "NOT watertight");
        QApplication::quit();
      });
    });
    timer->start(50);
  }
  return app.exec();
}
