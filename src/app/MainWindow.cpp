#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTabBar>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <array>
#include <memory>

#include "Document.h"
#include "GemLibrary.h"
#include "Icons.h"
#include "LayersPanel.h"
#include "ScrubField.h"
#include "Viewport.h"
#include "core/builder_util.h"
#include "core/data.h"

using namespace facet;

static QString qs(const std::string& s) { return QString::fromStdString(s); }

static bool showIf(const Node& n, const std::string& cond) {
  if (cond.empty()) return true;
  bool neg = cond.find("!=") != std::string::npos;
  auto pos = cond.find(neg ? "!=" : "=");
  std::string key = cond.substr(0, pos), want = cond.substr(pos + (neg ? 2 : 1));
  std::string have;
  auto it = n.p.find(key);
  if (it != n.p.end()) {
    if (auto d = std::get_if<double>(&it->second)) { char b[32]; std::snprintf(b, sizeof b, "%g", *d); have = b; }
    else if (auto s = std::get_if<std::string>(&it->second)) have = *s;
    else have = std::get<bool>(it->second) ? "1" : "0";
  }
  return (have == want) != neg;
}


// ---------------------------------------------------------------- window

QList<QPointer<MainWindow>>& MainWindow::windows() {
  static QList<QPointer<MainWindow>> w;
  return w;
}
MainWindow* MainWindow::newWindow() {
  auto* w = new MainWindow;
  w->setAttribute(Qt::WA_DeleteOnClose);
  if (windows().size() > 1 && windows()[windows().size() - 2]) w->move(windows()[windows().size() - 2]->pos() + QPoint(32, 32));
  w->show();
  return w;
}

MainWindow::MainWindow() : doc_(new Document(this)) {
  windows().append(this);
  setWindowTitle("Facet");
  resize(1720, 1060);
  setDockNestingEnabled(true);

  auto* centre = new QWidget;
  auto* cl = new QVBoxLayout(centre);
  cl->setContentsMargins(0, 0, 0, 0);
  cl->setSpacing(0);
  view_ = new Viewport(doc_);
  auto* header = new QWidget;
  header->setObjectName("vpHeader");
  auto* hl = new QHBoxLayout(header);
  hl->setContentsMargins(8, 4, 8, 4);
  auto addSeg = [&](QStringList names, std::function<void(int)> on, int checked) {
    auto* box = new QWidget;
    box->setObjectName("seg");
    auto* l = new QHBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    QList<QPushButton*> btns;
    for (int i = 0; i < names.size(); i++) {
      auto* b = new QPushButton(names[i]);
      b->setCheckable(checked >= 0);
      b->setChecked(i == checked);
      l->addWidget(b);
      btns << b;
      connect(b, &QPushButton::clicked, this, [=] {
        if (checked >= 0) for (auto* o : btns) o->setChecked(o == b);
        on(i);
      });
    }
    hl->addWidget(box);
  };
  addSeg({"Material", "Studio", "Clay"}, [this](int i) { view_->setShading(Viewport::Shading(i)); }, 0);
  addSeg({"Top", "Front", "Right", "Persp", "Frame"}, [this](int i) {
    const QVector3D d[] = {{0, 0, 1}, {0, -1, 0}, {1, 0, 0}, {0.55f, -0.75f, 0.35f}};
    if (i < 4) view_->viewFrom(d[i]); else view_->frameAll();
  }, -1);
  hl->addSpacing(10);
  hl->addWidget(new QLabel("CPlane"));
  cplane_ = new QComboBox;
  cplane_->addItems({"Auto", "Top", "Front", "Right"});
  cplane_->setToolTip("Construction plane for drawing. Auto follows the view (Top / Front / Right), like Rhino.");
  hl->addWidget(cplane_);
  hl->addWidget(new QLabel("Snap"));
  snap_ = new QComboBox;
  snap_->addItems({"Off", "0.05", "0.1", "0.25", "0.5", "1"});
  snap_->setCurrentText("0.25");
  snap_->setToolTip("Grid snap for drawing and moving (hold Alt to ignore)");
  hl->addWidget(snap_);
  auto* gum = new QPushButton("Gumball");
  gum->setCheckable(true);
  gum->setChecked(true);
  gum->setObjectName("toggle");
  gum->setToolTip("Drag the arrows to move, rings to rotate (5° steps, Shift = free), boxes to scale");
  hl->addWidget(gum);
  hl->addStretch();
  prompt_ = new QLabel;
  prompt_->setObjectName("prompt");
  connect(cplane_, &QComboBox::currentTextChanged, this, [this](const QString& t) { view_->setCPlaneMode(t.toLower()); });
  connect(snap_, &QComboBox::currentTextChanged, this, [this](const QString& t) { view_->setSnap(t == "Off" ? 0 : t.toDouble()); });
  connect(gum, &QPushButton::toggled, view_, &Viewport::setGumball);
  cl->addWidget(header);
  cl->addWidget(prompt_);
  cl->addWidget(view_, 1);
  setCentralWidget(centre);
  setPrompt({});

  history_ = new QTreeWidget;
  history_->setHeaderHidden(true);
  history_->setColumnCount(2);
  history_->header()->setStretchLastSection(false);
  history_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  history_->setColumnWidth(1, 28);
  history_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
  history_->setContextMenuPolicy(Qt::CustomContextMenu);
  auto* histDock = new QDockWidget("History", this);
  histDock->setObjectName("history");
  histDock->setWidget(history_);
  layers_ = new LayersPanel(doc_);
  auto* layerDock = new QDockWidget("Layers", this);
  layerDock->setObjectName("layers");
  layerDock->setWidget(layers_);
  props_ = new QScrollArea;
  props_->setWidgetResizable(true);
  auto* propDock = new QDockWidget("Properties", this);
  propDock->setObjectName("properties");
  propDock->setWidget(props_);
  info_ = new QTextBrowser;
  auto* infoDock = new QDockWidget("Info", this);
  infoDock->setObjectName("info");
  infoDock->setWidget(info_);
  production_ = new QTextBrowser;
  auto* prodDock = new QDockWidget("Production", this);
  prodDock->setObjectName("production");
  prodDock->setWidget(production_);
  // right column: [History | Layers] over Properties over [Info | Production]: split first, tab after
  addDockWidget(Qt::RightDockWidgetArea, histDock);
  splitDockWidget(histDock, propDock, Qt::Vertical);
  splitDockWidget(propDock, infoDock, Qt::Vertical);
  tabifyDockWidget(histDock, layerDock);
  tabifyDockWidget(infoDock, prodDock);
  histDock->raise();
  infoDock->raise();
  resizeDocks({histDock, propDock, infoDock}, {240, 540, 250}, Qt::Vertical);
  resizeDocks({propDock}, {380}, Qt::Horizontal);

  library_ = new GemLibrary;
  auto* libScroll = new QScrollArea;
  libScroll->setWidgetResizable(true);
  libScroll->setWidget(library_);
  libDock_ = new QDockWidget("Gem Library", this);
  libDock_->setObjectName("gemlibrary");
  libDock_->setWidget(libScroll);
  addDockWidget(Qt::LeftDockWidgetArea, libDock_);
  resizeDocks({libDock_}, {300}, Qt::Horizontal);
  connect(library_, &GemLibrary::createAtOrigin, this, [this] { doc_->addNodeWith("gem", library_->params(), false); });
  connect(library_, &GemLibrary::placeOnMetal, this, [this] { runBuilder("gemsOnSurface", library_->params()); });
  connect(library_, &GemLibrary::placeOnCurve, this, [this] { runBuilder("gemsOnCurve", library_->params()); });
  connect(library_, &GemLibrary::applyToSelected, this, [this] {
    Node* n = doc_->node(doc_->selected());
    if (!n || !n->p.count("cut")) { statusBar()->showMessage("Select a gem object first (Gem, Gems on Curve, Gems on Surface, Custom Gem…)", 5000); return; }
    auto p = library_->params();
    if (n->type == "customGem") { p.erase("shape"); p.erase("L"); p.erase("W"); }
    doc_->setParams(doc_->selected(), p);
    refreshProperties();
  });

  coords_ = new QLabel;
  coords_->setObjectName("coords");
  status_ = new QLabel;
  statusBar()->addWidget(coords_);
  statusBar()->addWidget(status_, 1);

  buildMenus();
  buildToolbar();
  buildRibbon();

  connect(history_, &QTreeWidget::itemSelectionChanged, this, [this] {
    auto items = history_->selectedItems();
    if (!items.isEmpty()) doc_->select(items[0]->data(0, Qt::UserRole).toString());
  });
  connect(history_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* it, int col) {
    QString id = it->data(0, Qt::UserRole).toString();
    if (col == 0) if (Node* n = doc_->node(id); n && qs(n->name) != it->text(0)) doc_->renameNode(id, it->text(0));
  });
  connect(history_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it, int col) {
    if (col != 1) return;
    QString id = it->data(0, Qt::UserRole).toString();
    if (Node* n = doc_->node(id)) doc_->setVisible(id, !n->visible);
  });
  connect(history_, &QTreeWidget::customContextMenuRequested, this, [this](QPoint pt) {
    auto* it = history_->itemAt(pt);
    if (!it) return;
    QString id = it->data(0, Qt::UserRole).toString();
    QMenu m;
    m.addAction("Edit (F5)", [=] { doc_->select(id); });
    m.addAction("Rename", [=] { history_->editItem(it, 0); });
    m.addAction("Duplicate", [=] { doc_->duplicateNode(id); });
    m.addAction(doc_->node(id) && doc_->node(id)->visible ? "Hide" : "Show", [=] { doc_->setVisible(id, !doc_->node(id)->visible); });
    auto* lm = m.addMenu("Move to layer");
    for (auto& l : doc_->layers()) lm->addAction(l.name, [=] { doc_->assignLayer(id, l.id); });
    if (Node* n = doc_->node(id); n && n->p.count("metal") && n->str("metal") != "cutter") {
      auto* mm = m.addMenu("Metal");
      for (auto& [k, mt] : metals()) mm->addAction(qs(mt.label), [=, key = k] { doc_->setParam(id, "metal", key); refreshProperties(); });
    }
    m.addSeparator();
    m.addAction("Delete", [=] { doc_->removeNode(id); });
    m.exec(history_->viewport()->mapToGlobal(pt));
  });
  connect(view_, &Viewport::picked, this, &MainWindow::onPicked);
  connect(view_, &Viewport::drawn, this, &MainWindow::onDrawn);
  connect(view_, &Viewport::surfacePoint, this, &MainWindow::onSurfacePoint);
  connect(view_, &Viewport::finishTool, this, &MainWindow::finishCommand);
  connect(view_, &Viewport::cancelTool, this, &MainWindow::cancelCommand);
  connect(view_, &Viewport::cursorMoved, this, [this](const V3& p, const QString& plane) {
    coords_->setText(QString("X %1   Y %2   Z %3   ·   CPlane %4").arg(p.x, 0, 'f', 2).arg(p.y, 0, 'f', 2).arg(p.z, 0, 'f', 2).arg(plane[0].toUpper() + plane.mid(1)));
  });
  connect(view_, &Viewport::xformEdited, this, [this](const QString& id, const std::string& xf, double s, bool live) {
    doc_->setParams(id, {{"_xf", xf}, {"_s", s}}, live);
    if (!live) refreshProperties();
  });
  connect(doc_, &Document::structureChanged, this, [this] { refreshHistory(); refreshProperties(); refreshTitle(); refreshInfo(); });
  connect(doc_, &Document::paramsChanged, this, &MainWindow::refreshTitle);
  connect(doc_, &Document::designLoaded, this, [this] { frameNext_ = true; });
  connect(doc_, &Document::evaluated, this, [this] {
    refreshProduction();
    refreshStatus();
    refreshInfo();
    if (frameNext_ && doc_->resultMatchesNodes()) { frameNext_ = false; view_->frameAll(); }
  });
  refreshHistory();
  refreshProperties();
  refreshTitle();
}

// ---------------------------------------------------------------- commands

void MainWindow::setPrompt(const QString& text) {
  prompt_->setText(text.isEmpty() ? QString() : "▶  " + text + "     <span style='color:#9a9a9a'>Enter = finish · Esc = cancel</span>");
  prompt_->setVisible(!text.isEmpty());
}

bool MainWindow::fits(const Node& n, const ParamDef& pd) const {
  Kind k = doc_->kindOf(n);
  if (pd.accepts == Kind::None) return k == Kind::Curve || k == Kind::Solid || k == Kind::Gems;
  return k == pd.accepts || (pd.accepts == Kind::Curve && k == Kind::Profiles);
}

void MainWindow::startDraw(Viewport::Tool tool, const std::string& type, const QString& prompt) {
  cancelCommand();
  drawType_ = type;
  view_->setTool(tool);
  view_->setFocus();
  setPrompt(prompt + QString("  ·  drawing on the %1 plane").arg(view_->cplane()));
}

void MainWindow::runBuilder(const std::string& type, std::map<std::string, Value> preset) {
  // drawing tools: the designer clicks the shape in the viewport
  static const std::map<std::string, std::pair<Viewport::Tool, QString>> draw = {
      {"drawnCurve", {Viewport::Tool::Curve, "Click points for a smooth curve: click the first point again to close"}},
      {"circle", {Viewport::Tool::Circle, "Click the centre, then the radius"}},
      {"ellipse", {Viewport::Tool::Ellipse, "Click the centre, then a corner"}},
      {"rectangle", {Viewport::Tool::Rectangle, "Click one corner, then the opposite corner"}},
      {"polygon", {Viewport::Tool::Polygon, "Click the centre, then a corner"}},
      {"arc", {Viewport::Tool::Arc, "Click the centre, the start, then the end"}},
      {"line", {Viewport::Tool::Line, "Click the start, then the end"}},
  };
  if (auto it = draw.find(type); it != draw.end() && preset.empty()) { startDraw(it->second.first, type, it->second.second); return; }
  if (type == "gemsOnSurface") {
    cancelCommand();
    pending_ = Pending{type, preset};
    double L = preset.count("L") ? std::get<double>(preset["L"]) : 1.5;
    view_->setPlaceRadius(L / 2);
    view_->setTool(Viewport::Tool::PlaceGems);
    view_->setFocus();
    setPrompt("Click on the metal wherever you want a stone. Each click adds one");
    return;
  }
  const BuilderDef* def = builder(type);
  if (!def) return;
  cancelCommand();
  Pending p{type, preset};
  Node* s = doc_->node(doc_->selected());
  bool usedSelection = false;
  for (auto& pd : def->params) {
    if (pd.kind != PKind::Ref && pd.kind != PKind::RefList) continue;
    if (preset.count(pd.key)) continue;
    if (!usedSelection && s && fits(*s, pd)) { p.params[pd.key] = s->id; usedSelection = true; continue; }  // Matrix: pre-select, then run
    if (type == "bail" && pd.key == "target") { p.todo.push_back(pd); continue; }
    p.todo.push_back(pd);
  }
  pending_ = p;
  promptNext();
}

void MainWindow::promptNext() {
  if (!pending_) return;
  Pending& p = *pending_;
  if (p.idx >= p.todo.size()) {
    std::string type = p.type;
    auto params = p.params;
    pending_.reset();
    view_->setTool(Viewport::Tool::Select);
    setPrompt({});
    doc_->addNodeWith(type, params, false);
    return;
  }
  const ParamDef& pd = p.todo[p.idx];
  int candidates = 0;
  for (auto& n : doc_->nodes()) candidates += fits(n, pd);
  if (!candidates) {
    QString what = pd.accepts == Kind::Curve ? "a curve" : pd.accepts == Kind::Gems ? "gems" : pd.accepts == Kind::Solid ? "a solid" : pd.accepts == Kind::Profiles ? "profiles" : "an object";
    statusBar()->showMessage(QString("%1 needs %2: make one first (left toolbar or ribbon)").arg(qs(builder(p.type)->label), what), 6000);
    pending_.reset();
    view_->setTool(Viewport::Tool::Select);
    setPrompt({});
    return;
  }
  view_->setTool(Viewport::Tool::Pick);
  view_->setFocus();
  QString label = qs(pd.label).toLower();
  setPrompt(pd.kind == PKind::RefList ? QString("%1: click %2 one by one").arg(qs(builder(p.type)->label), label)
                                      : QString("%1: click the %2").arg(qs(builder(p.type)->label), label));
}

void MainWindow::onPicked(const QString& id) {
  if (!pending_ || view_->tool() != Viewport::Tool::Pick) { doc_->select(id); return; }
  Pending& p = *pending_;
  const ParamDef& pd = p.todo[p.idx];
  Node* n = doc_->node(id);
  if (!n || !fits(*n, pd)) { statusBar()->showMessage("That object can't be used here: pick " + qs(pd.label).toLower(), 3000); return; }
  if (pd.kind == PKind::RefList) {
    if (p.list.contains(id)) p.list.removeAll(id); else p.list << id;
    doc_->select(id);
    setPrompt(QString("%1: %2 picked. Click more, Enter when done").arg(qs(builder(p.type)->label)).arg(p.list.size()));
    return;
  }
  p.params[pd.key] = n->id;
  p.idx++;
  promptNext();
}

void MainWindow::finishCommand() {
  if (pending_ && view_->tool() == Viewport::Tool::Pick) {
    Pending& p = *pending_;
    const ParamDef& pd = p.todo[p.idx];
    if (pd.kind == PKind::RefList && !p.list.isEmpty()) {
      p.params[pd.key] = p.list.join(',').toStdString();
      p.list.clear();
      p.idx++;
      promptNext();
    }
    return;
  }
  pending_.reset();
  placingNode_.clear();
  view_->setTool(Viewport::Tool::Select);
  setPrompt({});
}

void MainWindow::cancelCommand() {
  pending_.reset();
  placingNode_.clear();
  drawType_.clear();
  if (view_->tool() != Viewport::Tool::Select) view_->setTool(Viewport::Tool::Select);
  setPrompt({});
}

void MainWindow::onDrawn(Viewport::Tool tool, const std::vector<V3>& pts, const QString& plane) {
  const Frame pf = planeFrame(plane.toStdString(), {0, 0, 0});
  auto loc = [&](V3 q) { return V2{dot(q, pf.x), dot(q, pf.y)}; };
  const std::string pl = plane.toStdString();
  std::map<std::string, Value> p;
  std::string type;
  switch (tool) {
    case Viewport::Tool::Curve:
    case Viewport::Tool::Polyline:
    case Viewport::Tool::Line: {
      std::vector<V3> q = pts;
      bool closed = q.size() > 3 && len(q.front() - q.back()) < 1e-6;
      if (closed) q.pop_back();
      QStringList s;
      for (auto& v : q) s << QString("%1 %2 %3").arg(v.x, 0, 'g', 6).arg(v.y, 0, 'g', 6).arg(v.z, 0, 'g', 6);
      type = "drawnCurve";
      p = {{"points", s.join("; ").toStdString()}, {"style", std::string(tool == Viewport::Tool::Curve ? "interp" : "poly")}, {"closed", closed}};
      break;
    }
    case Viewport::Tool::Circle:
      type = "circle";
      p = {{"plane", pl}, {"cx", pts[0].x}, {"cy", pts[0].y}, {"cz", pts[0].z}, {"d", std::max(0.2, 2 * len(pts[1] - pts[0]))}};
      break;
    case Viewport::Tool::Ellipse: {
      V2 a = loc(pts[0]), b = loc(pts[1]);
      type = "ellipse";
      p = {{"plane", pl}, {"cx", pts[0].x}, {"cy", pts[0].y}, {"cz", pts[0].z}, {"w", std::max(0.2, 2 * std::fabs(b.x - a.x))}, {"h", std::max(0.2, 2 * std::fabs(b.y - a.y))}};
      break;
    }
    case Viewport::Tool::Rectangle: {
      V2 a = loc(pts[0]), b = loc(pts[1]);
      V3 c = (pts[0] + pts[1]) * 0.5;
      type = "rectangle";
      p = {{"plane", pl}, {"cx", c.x}, {"cy", c.y}, {"cz", c.z}, {"w", std::max(0.2, std::fabs(b.x - a.x))}, {"h", std::max(0.2, std::fabs(b.y - a.y))}, {"r", 0.0}};
      break;
    }
    case Viewport::Tool::Polygon: {
      V2 c = loc(pts[0]), q = loc(pts[1]);
      type = "polygon";
      p = {{"plane", pl}, {"cx", pts[0].x}, {"cy", pts[0].y}, {"cz", pts[0].z}, {"sides", 6.0}, {"d", std::max(0.2, 2 * std::hypot(q.x - c.x, q.y - c.y))},
           {"rot", std::atan2(q.y - c.y, q.x - c.x) / DEG - 90}};
      break;
    }
    case Viewport::Tool::Arc: {
      V2 c = loc(pts[0]), a = loc(pts[1]), b = loc(pts[2]);
      double a0 = std::atan2(a.y - c.y, a.x - c.x) / DEG, a1 = std::atan2(b.y - c.y, b.x - c.x) / DEG;
      if (a1 <= a0) a1 += 360;
      type = "arc";
      p = {{"plane", pl}, {"cx", pts[0].x}, {"cy", pts[0].y}, {"cz", pts[0].z}, {"d", std::max(0.2, 2 * std::hypot(a.x - c.x, a.y - c.y))}, {"a0", a0}, {"a1", a1}};
      break;
    }
    default: return;
  }
  drawType_.clear();
  view_->setTool(Viewport::Tool::Select);
  setPrompt({});
  doc_->addNodeWith(type, p, false);
}

void MainWindow::onSurfacePoint(const V3& h, const V3& n) {
  if (!pending_ || pending_->type != "gemsOnSurface") return;
  QString pt = QString("%1 %2 %3 %4 %5 %6").arg(h.x, 0, 'g', 7).arg(h.y, 0, 'g', 7).arg(h.z, 0, 'g', 7).arg(n.x, 0, 'g', 6).arg(n.y, 0, 'g', 6).arg(n.z, 0, 'g', 6);
  if (placingNode_.isEmpty() || !doc_->node(placingNode_)) {
    auto params = pending_->params;
    params["points"] = pt.toStdString();
    placingNode_ = doc_->addNodeWith("gemsOnSurface", params, false);
  } else {
    std::string cur = doc_->node(placingNode_)->str("points");
    doc_->setParam(placingNode_, "points", (cur.empty() ? "" : cur + "; ") + pt.toStdString());
  }
  int count = int(QString::fromStdString(doc_->node(placingNode_)->str("points")).count(';')) + 1;
  setPrompt(QString("%1 stone%2 placed. Keep clicking on the metal, Enter when done").arg(count).arg(count == 1 ? "" : "s"));
}

void MainWindow::buildToolbar() {
  auto* tb = new QToolBar("Tools", this);
  tb->setObjectName("leftTools");
  tb->setOrientation(Qt::Vertical);
  tb->setIconSize(QSize(24, 24));
  tb->setMovable(false);
  addToolBar(Qt::LeftToolBarArea, tb);
  auto add = [&](QIcon icon, QString tip, std::function<void()> f) { auto* a = tb->addAction(icon, tip, this, f); a->setToolTip(tip); return a; };
  add(toolIcon("select"), "Select (Esc)", [this] { cancelCommand(); });
  tb->addSeparator();
  add(builderIcon("drawnCurve"), "Curve: click points (smooth)", [this] { startDraw(Viewport::Tool::Curve, "drawnCurve", "Click points for a smooth curve: click the first point again to close"); });
  add(toolIcon("polyline"), "Polyline: click points (straight)", [this] { startDraw(Viewport::Tool::Polyline, "drawnCurve", "Click points for a polyline: click the first point again to close"); });
  add(builderIcon("line"), "Line", [this] { startDraw(Viewport::Tool::Line, "line", "Click the start, then the end"); });
  add(builderIcon("circle"), "Circle", [this] { runBuilder("circle"); });
  add(builderIcon("arc"), "Arc", [this] { runBuilder("arc"); });
  add(builderIcon("ellipse"), "Ellipse", [this] { runBuilder("ellipse"); });
  add(builderIcon("rectangle"), "Rectangle", [this] { runBuilder("rectangle"); });
  add(builderIcon("polygon"), "Polygon", [this] { runBuilder("polygon"); });
  add(builderIcon("offsetCurve"), "Offset curve", [this] { runBuilder("offsetCurve"); });
  tb->addSeparator();
  add(builderIcon("ringFromCurve"), "Ring from curve: turn any closed curve into a ring", [this] { runBuilder("ringFromCurve"); });
  add(builderIcon("extrude"), "Extrude curve", [this] { runBuilder("extrude"); });
  add(builderIcon("revolve"), "Revolve profile", [this] { runBuilder("revolve"); });
  add(builderIcon("loft"), "Loft curves", [this] { runBuilder("loft"); });
  add(builderIcon("pipe"), "Pipe along curve", [this] { runBuilder("pipe"); });
  add(builderIcon("profilePlacer"), "Place profile on curve", [this] { runBuilder("profilePlacer"); });
  add(builderIcon("sweep1"), "Sweep profiles along a curve", [this] { runBuilder("sweep1"); });
  tb->addSeparator();
  add(builderIcon("sphere"), "Sphere / bead", [this] { runBuilder("sphere"); });
  add(builderIcon("box"), "Box", [this] { runBuilder("box"); });
  add(builderIcon("cylinder"), "Cylinder / cone", [this] { runBuilder("cylinder"); });
  add(builderIcon("torus"), "Torus", [this] { runBuilder("torus"); });
  add(builderIcon("text"), "Text", [this] { runBuilder("text"); });
  tb->addSeparator();
  add(toolIcon("union"), "Boolean union", [this] { runBuilder("boolean", {{"op", std::string("union")}}); });
  add(toolIcon("difference"), "Boolean difference", [this] { runBuilder("boolean", {{"op", std::string("difference")}}); });
  add(toolIcon("intersection"), "Boolean intersection", [this] { runBuilder("boolean", {{"op", std::string("intersection")}}); });
  tb->addSeparator();
  add(builderIcon("mirror"), "Mirror", [this] { runBuilder("mirror"); });
  add(builderIcon("polarArray"), "Polar array", [this] { runBuilder("polarArray"); });
  add(builderIcon("linearArray"), "Linear array", [this] { runBuilder("linearArray"); });
  add(builderIcon("twist"), "Twist", [this] { runBuilder("twist"); });
  add(builderIcon("taper"), "Taper", [this] { runBuilder("taper"); });
  tb->addSeparator();
  add(toolIcon("library"), "Gem library (⌘G)", [this] { libDock_->setVisible(!libDock_->isVisible()); });
  add(toolIcon("place"), "Place gems on metal (click)", [this] { runBuilder("gemsOnSurface", library_->params()); });
}

void MainWindow::buildMenus() {
  auto* file = menuBar()->addMenu("&File");
  file->addAction("New", QKeySequence::New, this, [this] { if (confirmDiscard()) doc_->newDesign(); });
  file->addAction("New Window", QKeySequence("Ctrl+Shift+N"), this, [] { MainWindow::newWindow(); });
  auto* tpl = file->addMenu("New from template");
  for (auto& t : templates()) {
    auto* a = tpl->addAction(qs(t.label), this, [this, k = t.key] {
      MainWindow* w = doc_->nodes().empty() && !doc_->dirty() ? this : MainWindow::newWindow();
      w->doc_->newFromTemplate(k);
    });
    a->setToolTip(qs(t.description));
  }
  file->addAction("Open…", QKeySequence::Open, this, [this] { openFile(); });
  file->addAction("Save", QKeySequence::Save, this, [this] { saveFile(false); });
  file->addAction("Save As…", QKeySequence::SaveAs, this, [this] { saveFile(true); });
  file->addSeparator();
  file->addAction("Export STL for printing (metal)…", QKeySequence("Ctrl+E"), this, [this] { exportStl(false); });
  file->addAction("Export STL with stones…", this, [this] { exportStl(true); });
  file->addAction("Save viewport image…", this, [this] { saveImage(); });
  auto* edit = menuBar()->addMenu("&Edit");
  edit->addAction("Undo", QKeySequence::Undo, doc_, &Document::undo);
  edit->addAction("Redo", QKeySequence::Redo, doc_, &Document::redo);
  edit->addSeparator();
  edit->addAction("Duplicate", QKeySequence("Ctrl+D"), this, [this] { if (!doc_->selected().isEmpty()) doc_->duplicateNode(doc_->selected()); });
  edit->addAction("Delete", QKeySequence(Qt::Key_X), this, [this] { if (!doc_->selected().isEmpty()) doc_->removeNode(doc_->selected()); });
  edit->addAction("Reset move/rotate/scale", this, [this] { if (!doc_->selected().isEmpty()) { doc_->setParams(doc_->selected(), {{"_xf", std::string()}, {"_s", 1.0}}); refreshProperties(); } });
  auto* add = menuBar()->addMenu("&Add");
  QMap<QString, QMenu*> sub;
  for (auto& b : builders()) {
    QString cat = qs(b.category);
    if (!sub.contains(cat)) sub[cat] = add->addMenu(cat);
    sub[cat]->addAction(builderIcon(b.type), qs(b.label), this, [this, t = b.type] { runBuilder(t); });
  }
  auto* view = menuBar()->addMenu("&View");
  view->addAction("Top", QKeySequence(Qt::Key_7), this, [this] { view_->viewFrom({0, 0, 1}); });
  view->addAction("Front", QKeySequence(Qt::Key_1), this, [this] { view_->viewFrom({0, -1, 0}); });
  view->addAction("Right", QKeySequence(Qt::Key_3), this, [this] { view_->viewFrom({1, 0, 0}); });
  view->addAction("Frame all", QKeySequence(Qt::Key_F), this, [this] { view_->frameAll(); });
  view->addSeparator();
  view->addAction("Gem library", QKeySequence("Ctrl+G"), this, [this] { libDock_->setVisible(!libDock_->isVisible()); });
  auto* win = menuBar()->addMenu("&Window");
  connect(win, &QMenu::aboutToShow, this, [win] {
    win->clear();
    win->addAction("New Window", QKeySequence("Ctrl+Shift+N"), [] { MainWindow::newWindow(); });
    win->addSeparator();
    for (auto& w : MainWindow::windows()) if (w) win->addAction(w->windowTitle(), [p = QPointer<MainWindow>(w)] { if (p) { p->raise(); p->activateWindow(); } });
  });
  auto* help = menuBar()->addMenu("&Help");
  help->addAction("About Facet", this, [this] {
    QMessageBox::about(this, "Facet", "<b>Facet</b> 0.4<br>Parametric jewellery CAD for Mac and Windows.<br><br>Geometry: Manifold (Apache-2.0). UI: Qt (LGPL-3.0).");
  });
}

void MainWindow::buildRibbon() {
  auto* ribbon = new QToolBar("Ribbon", this);
  ribbon->setObjectName("ribbon");
  ribbon->setMovable(false);
  ribbon->setFloatable(false);
  auto* box = new QWidget;
  auto* v = new QVBoxLayout(box);
  v->setContentsMargins(6, 2, 6, 2);
  v->setSpacing(2);
  auto* top = new QHBoxLayout;
  ribbonTabs_ = new QTabBar;
  ribbonTabs_->setObjectName("ribbonTabs");
  ribbonTabs_->setDrawBase(false);
  for (auto& b : builders()) if (!categories_.contains(qs(b.category))) categories_ << qs(b.category);
  for (auto& c : categories_) ribbonTabs_->addTab(c.toUpper());
  top->addWidget(ribbonTabs_);
  top->addStretch();
  auto* tplBtn = new QToolButton;
  tplBtn->setText("Templates ▾");
  tplBtn->setObjectName("tplBtn");
  tplBtn->setPopupMode(QToolButton::InstantPopup);
  auto* tplMenu = new QMenu(tplBtn);
  for (auto& t : templates())
    tplMenu->addAction(qs(t.label + "  —  " + t.description), this, [this, k = t.key] {
      MainWindow* w = doc_->nodes().empty() && !doc_->dirty() ? this : MainWindow::newWindow();
      w->doc_->newFromTemplate(k);
    });
  tplBtn->setMenu(tplMenu);
  top->addWidget(tplBtn);
  ribbonBar_ = new QToolBar;
  ribbonBar_->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
  ribbonBar_->setIconSize(QSize(30, 30));
  v->addLayout(top);
  v->addWidget(ribbonBar_);
  ribbon->addWidget(box);
  addToolBar(Qt::TopToolBarArea, ribbon);
  connect(ribbonTabs_, &QTabBar::currentChanged, this, &MainWindow::showCategory);
  showCategory(0);
}

void MainWindow::showCategory(int i) {
  ribbonBar_->clear();
  const QString cat = categories_.value(i);
  if (cat == "Gems") ribbonBar_->addAction(toolIcon("library"), "Gem Library", this, [this] { libDock_->show(); libDock_->raise(); })->setToolTip("Choose cut style + shape visually, set sizes, then create / place / apply");
  for (auto& b : builders()) {
    if (qs(b.category) != cat && std::find(b.alsoIn.begin(), b.alsoIn.end(), cat.toStdString()) == b.alsoIn.end()) continue;
    auto* a = ribbonBar_->addAction(builderIcon(b.type), qs(b.label), this, [this, t = b.type] {
      std::map<std::string, Value> p;
      if (t == "gemsOnSurface" || t == "gemsOnCurve" || t == "autoPave" || t == "gem") p = library_->params();  // stones come from the Gem Library
      if (t == "gem") { doc_->addNodeWith("gem", p, false); return; }
      runBuilder(t, p);
    });
    a->setToolTip(qs(b.label + "\n" + b.prompt));
  }
}

void MainWindow::refreshHistory() {
  QSignalBlocker block(history_);
  history_->clear();
  const auto& nodes = doc_->nodes();
  for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {  // newest at top, like Matrix
    auto* item = new QTreeWidgetItem(history_);
    item->setText(0, qs(it->name));
    item->setIcon(0, builderIcon(it->type));
    item->setText(1, it->visible ? "●" : "○");
    item->setTextAlignment(1, Qt::AlignCenter);
    item->setToolTip(1, it->visible ? "Hide" : "Show");
    item->setData(0, Qt::UserRole, qs(it->id));
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    if (qs(it->id) == doc_->selected()) item->setSelected(true);
  }
}

void MainWindow::refreshProperties() {
  auto* page = new QWidget;
  auto* form = new QFormLayout(page);
  form->setLabelAlignment(Qt::AlignRight);
  form->setContentsMargins(10, 10, 10, 10);
  form->setVerticalSpacing(5);
  Node* n = doc_->node(doc_->selected());
  const BuilderDef* def = n ? builder(n->type) : nullptr;
  if (!n || !def) {
    auto* hint = new QLabel("Pick a tool from the ribbon (Rings, Gems, Settings, Curves, Findings, Solids, Transform) or start from a template (top right).\n\n"
                            "Every tool stays editable in History. Drag a value to scrub it live, click to type, Shift for fine steps, ⌘Z to undo.");
    hint->setWordWrap(true);
    hint->setObjectName("hint");
    form->addRow(hint);
    props_->setWidget(page);
    return;
  }
  const QString id = qs(n->id);
  auto* title = new QLabel(qs(def->label));
  title->setObjectName("propTitle");
  form->addRow(title);
  auto* prompt = new QLabel(qs(def->prompt));
  prompt->setObjectName("hint");
  prompt->setWordWrap(true);
  form->addRow(prompt);
  auto later = [this] { QTimer::singleShot(0, this, &MainWindow::refreshProperties); };

  const bool hasGem = n->p.count("cut") && n->p.count("shape");
  for (auto& pd : def->params) {
    if (!showIf(*n, pd.showIf)) continue;
    if (hasGem && pd.key == "W") {
      const GemShape& gs = gemShape(n->str("shape"));
      bool square = gs.ratio == 1 && n->str("shape") != "heart" && n->str("shape") != "trillion" && n->str("shape") != "triangle";
      if (square || n->str("cut") == "pearl") continue;
    }
    QWidget* field = nullptr;
    switch (pd.kind) {
      case PKind::Number: {
        double mn = pd.min, mx = pd.max, st = pd.step;
        if (n->type == "ringRail" && pd.key == "size") { const auto& s = sizeSystem(n->str("region")); mn = s.min; mx = s.max; st = s.step; }
        auto* f = new ScrubField(mn, mx, st, qs(pd.unit));
        f->setValue(n->num(pd.key));
        if (n->type == "ringRail" && pd.key == "size") {
          std::string region = n->str("region");
          f->format = [region](double v) {
            const auto& s = sizeSystem(region);
            return (s.fmt ? qs(s.fmt(v)) : QString::number(v, 'g', 6)) + "   (Ø " + QString::number(s.toCirc(v) / PI, 'f', 2) + " mm)";
          };
        }
        connect(f, &ScrubField::changed, this, [this, id, key = pd.key, later](double v, bool live) {
          doc_->setParam(id, key, v, live);
          if (!live && (key == "rows")) later();
        });
        field = f;
        break;
      }
      case PKind::Text: {
        auto* e = new QLineEdit(qs(n->str(pd.key)));
        connect(e, &QLineEdit::textEdited, this, [this, id, key = pd.key](const QString& t) { doc_->setParam(id, key, t.toStdString(), true); });
        connect(e, &QLineEdit::editingFinished, this, [this, id, e, key = pd.key] { doc_->setParam(id, key, e->text().toStdString()); });
        field = e;
        break;
      }
      case PKind::Enum: {
        if (hasGem && pd.key == "shape") {  // visual gem library
          auto* lib = new QListWidget;
          lib->setViewMode(QListView::IconMode);
          lib->setIconSize(QSize(46, 46));
          lib->setGridSize(QSize(66, 72));
          lib->setResizeMode(QListView::Adjust);
          lib->setMovement(QListView::Static);
          lib->setWordWrap(true);
          lib->setObjectName("gemLib");
          std::string cut = n->str("cut") == "pearl" ? "diamond" : n->str("cut");
          for (auto& [k, gs] : gemShapes()) {
            auto* it = new QListWidgetItem(gemThumb(k, gs.step && cut == "rose" ? "diamond" : cut), qs(gs.label), lib);
            it->setData(Qt::UserRole, qs(k));
            if (k == n->str("shape")) it->setSelected(true);
          }
          lib->setFixedHeight(72 * 3 + 8);
          connect(lib, &QListWidget::itemClicked, this, [this, id, later](QListWidgetItem* it) {
            std::string v = it->data(Qt::UserRole).toString().toStdString();
            const GemShape& gs = gemShape(v);
            auto [L, W] = gs.presets[gs.presets.size() / 2];
            Node* nn = doc_->node(id);
            if (nn && nn->type == "gemsOnCurve") { W = L / gs.ratio; L = std::min(L, 3.0); W = L / gs.ratio; }
            doc_->setParam(id, "L", L, true);
            doc_->setParam(id, "W", W, true);
            doc_->setParam(id, "depth", gs.depth, true);
            doc_->setParam(id, "shape", v);
            later();
          });
          form->addRow(qs(pd.label), lib);
          // size chart (Matrix "Preset Gem Size List") with real carats from the geometry
          if (n->str("cut") == "diamond") {
            const GemShape& gs = gemShape(n->str("shape"));
            auto* chart = new QComboBox;
            chart->addItem("Size chart…");
            for (auto [L, W] : gs.presets) {
              double ct = gemTemplate({"diamond", n->str("shape"), L, W, n->num("depth"), n->str("stone")}).carat;
              chart->addItem(L == W ? QString("%1 mm   %2 ct").arg(L, 0, 'f', 2).arg(ct, 0, 'f', 3)
                                    : QString("%1 × %2 mm   %3 ct").arg(L, 0, 'f', 2).arg(W, 0, 'f', 2).arg(ct, 0, 'f', 3),
                             QVariantList{L, W});
            }
            connect(chart, &QComboBox::activated, this, [this, id, chart, later](int i) {
              if (i == 0) return;
              auto lw = chart->itemData(i).toList();
              doc_->setParam(id, "L", lw[0].toDouble(), true);
              doc_->setParam(id, "W", lw[1].toDouble());
              later();
            });
            form->addRow("", chart);
          }
          continue;
        }
        auto* c = new QComboBox;
        for (auto& [k, label] : pd.options) c->addItem(qs(label), qs(k));
        c->setCurrentIndex(std::max(0, c->findData(qs(n->str(pd.key)))));
        connect(c, &QComboBox::activated, this, [this, id, c, key = pd.key, type = n->type, later](int) {
          std::string v = c->currentData().toString().toStdString();
          Node* nn = doc_->node(id);
          if (!nn) return;
          if (type == "ringRail" && key == "region") doc_->setParam(id, "size", convertSize(nn->num("size"), nn->str("region"), v), true);
          if (key == "cut" && v == "cabochon") doc_->setParam(id, "depth", 45.0, true);
          if (key == "cut" && v == "rose") doc_->setParam(id, "depth", 35.0, true);
          if (key == "cut" && v == "diamond") doc_->setParam(id, "depth", gemShape(nn->str("shape")).depth, true);
          doc_->setParam(id, key, v);
          later();
        });
        field = c;
        break;
      }
      case PKind::Bool: {
        auto* c = new QCheckBox;
        c->setChecked(n->flag(pd.key));
        connect(c, &QCheckBox::toggled, this, [this, id, key = pd.key, later](bool on) { doc_->setParam(id, key, on); later(); });
        field = c;
        break;
      }
      case PKind::Ref:
      case PKind::RefList: {
        auto fits = [&](const Node& x) {
          if (x.id == n->id) return false;
          Kind k = doc_->kindOf(x);
          return pd.accepts == Kind::None ? (k == Kind::Curve || k == Kind::Solid || k == Kind::Gems) : k == pd.accepts;
        };
        if (pd.kind == PKind::Ref) {
          auto* c = new QComboBox;
          c->addItem("— none —", QString());
          for (auto& x : doc_->nodes()) if (fits(x)) c->addItem(builderIcon(x.type), qs(x.name), qs(x.id));
          c->setCurrentIndex(std::max(0, c->findData(qs(n->str(pd.key)))));
          connect(c, &QComboBox::activated, this, [this, id, c, key = pd.key](int) { doc_->setParam(id, key, c->currentData().toString().toStdString()); });
          field = c;
        } else {
          auto* l = new QListWidget;
          auto chosen = n->list(pd.key);
          for (auto& x : doc_->nodes()) {
            if (!fits(x)) continue;
            auto* it = new QListWidgetItem(builderIcon(x.type), qs(x.name), l);
            it->setData(Qt::UserRole, qs(x.id));
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
            it->setCheckState(std::find(chosen.begin(), chosen.end(), x.id) != chosen.end() ? Qt::Checked : Qt::Unchecked);
          }
          l->setMaximumHeight(24 * std::max(2, l->count()) + 6);
          connect(l, &QListWidget::itemChanged, this, [this, id, l, key = pd.key](QListWidgetItem*) {
            QStringList ids;
            for (int i = 0; i < l->count(); i++) if (l->item(i)->checkState() == Qt::Checked) ids << l->item(i)->data(Qt::UserRole).toString();
            doc_->setParam(id, key, ids.join(',').toStdString());
          });
          field = l;
        }
        break;
      }
    }
    if (!field) continue;
    if (!pd.tip.empty()) field->setToolTip(qs(pd.tip));
    form->addRow(qs(pd.label), field);
  }
  // ---- placement: the gumball's values, editable exactly + layer (every object, Rhino-style)
  {
    double sc;
    bool ident;
    Frame f = nodeXform(*n, sc, ident);
    auto* sec = new QLabel("POSITION · ROTATION · SCALE");
    sec->setObjectName("section");
    form->addRow(sec);
    auto vals = std::make_shared<std::array<double, 7>>(std::array<double, 7>{f.o.x, f.o.y, f.o.z, std::atan2(f.y.z, f.z.z) / DEG,
                                                                              std::asin(std::clamp(-f.x.z, -1.0, 1.0)) / DEG, std::atan2(f.x.y, f.x.x) / DEG, sc});
    const char* labels[7] = {"Move X", "Move Y", "Move Z", "Rotate X", "Rotate Y", "Rotate Z", "Scale"};
    for (int i = 0; i < 7; i++) {
      auto* fld = i < 3 ? new ScrubField(-300, 300, 0.01, "mm") : i < 6 ? new ScrubField(-180, 180, 0.5, "°") : new ScrubField(0.05, 20, 0.01, "");
      fld->setValue((*vals)[i]);
      connect(fld, &ScrubField::changed, this, [this, id, vals, i](double v, bool live) {
        (*vals)[i] = v;
        Frame g = placement({(*vals)[0], (*vals)[1], (*vals)[2]}, (*vals)[3], (*vals)[4], (*vals)[5]);
        doc_->setParams(id, {{"_xf", xformString(g)}, {"_s", (*vals)[6]}}, live);
      });
      form->addRow(labels[i], fld);
    }
    auto* layer = new QComboBox;
    for (auto& l : doc_->layers()) layer->addItem(l.name, l.id);
    layer->setCurrentIndex(std::max(0, layer->findData(doc_->layerOf(*n))));
    connect(layer, &QComboBox::activated, this, [this, id, layer](int) { doc_->assignLayer(id, layer->currentData().toString()); });
    form->addRow("Layer", layer);
  }
  props_->setWidget(page);
}

// ---------------------------------------------------------------- info: the numbers a designer checks

void MainWindow::refreshInfo() {
  const Result& r = doc_->result();
  Node* n = doc_->node(doc_->selected());
  auto row = [](QString k, QString v) { return QString("<tr><td>%1</td><td class=r>%2</td></tr>").arg(k, v); };
  auto mm = [](double v) { return QString::number(v, 'f', 2) + " mm"; };
  QString h = "<style>td{padding:2px 8px} th{text-align:left;padding:7px 8px 2px;color:#9a9a9a;font-weight:600} .r{text-align:right}</style><table width='100%'>";
  // whole design
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  auto grow = [&](V3 p) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; };
  auto partBounds = [&](const Part& p, V3& a, V3& b) {
    a = {1e9, 1e9, 1e9}; b = {-1e9, -1e9, -1e9};
    auto g2 = [&](V3 q) { a = {std::min(a.x, q.x), std::min(a.y, q.y), std::min(a.z, q.z)}; b = {std::max(b.x, q.x), std::max(b.y, q.y), std::max(b.z, q.z)}; };
    if (p.role == Part::Line) for (size_t i = 0; i < p.lines.size(); i += 3) g2({p.lines[i], p.lines[i + 1], p.lines[i + 2]});
    else for (auto& f : p.role == Part::Gem ? p.frames : std::vector<Frame>{Frame{}}) for (size_t i = 0; i < p.mesh.pos.size(); i += 3) g2(f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}));
  };
  for (auto& p : r.parts) { if (p.role == Part::Line) continue; V3 a, b; partBounds(p, a, b); grow(a); grow(b); }
  h += "<tr><th colspan=2>Whole design</th></tr>";
  if (lo.x < hi.x) h += row("Size X × Y × Z", QString("%1 × %2 × %3 mm").arg(hi.x - lo.x, 0, 'f', 2).arg(hi.y - lo.y, 0, 'f', 2).arg(hi.z - lo.z, 0, 'f', 2));
  h += row("Metal", QString("%1 g · %2 mm³").arg(r.stats.metalGrams, 0, 'f', 3).arg(r.stats.metalVolume, 0, 'f', 1));
  h += row("Stones", QString("%1 · %2 ct").arg(r.stats.stones).arg(r.stats.carats, 0, 'f', 3));
  if (n) {
    h += QString("<tr><th colspan=2>%1</th></tr>").arg(qs(n->name).toHtmlEscaped());
    if (n->type == "ringRail") {
      const SizeSystem& s = sizeSystem(n->str("region"));
      double c = s.toCirc(n->num("size"));
      h += row("Inner diameter", mm(c / PI));
      h += row("Inner circumference", mm(c));
      for (auto& [k, sys] : sizeSystems()) {
        double v = sys.fromCirc(c);
        if (v < sys.min - 0.5 || v > sys.max + 0.5) continue;
        h += row(qs(sys.label), sys.fmt ? qs(sys.fmt(std::round(v / sys.step) * sys.step)) : QString::number(v, 'f', sys.step < 0.1 ? 2 : 1));
      }
    }
    for (auto& p : r.parts) {
      if (p.nodeId != n->id) continue;
      V3 a, b;
      partBounds(p, a, b);
      if (p.role == Part::Line) {
        double L = 0;
        for (size_t i = 0; i + 5 < p.lines.size(); i += 6) L += len(V3{p.lines[i + 3] - p.lines[i], p.lines[i + 4] - p.lines[i + 1], p.lines[i + 5] - p.lines[i + 2]});
        h += row("Curve length", mm(L));
        h += row("Extent", QString("%1 × %2 × %3 mm").arg(b.x - a.x, 0, 'f', 2).arg(b.y - a.y, 0, 'f', 2).arg(b.z - a.z, 0, 'f', 2));
      } else if (p.role == Part::Metal) {
        double area = 0;
        for (size_t t = 0; t < p.mesh.tri.size(); t += 3) {
          auto P = [&](uint32_t i) { return V3{p.mesh.pos[i * 3], p.mesh.pos[i * 3 + 1], p.mesh.pos[i * 3 + 2]}; };
          area += len(cross(P(p.mesh.tri[t + 1]) - P(p.mesh.tri[t]), P(p.mesh.tri[t + 2]) - P(p.mesh.tri[t]))) / 2;
        }
        h += row("Size X × Y × Z", QString("%1 × %2 × %3 mm").arg(b.x - a.x, 0, 'f', 2).arg(b.y - a.y, 0, 'f', 2).arg(b.z - a.z, 0, 'f', 2));
        h += row("Volume", QString("%1 mm³").arg(p.volume, 0, 'f', 2));
        h += row("Surface area", QString("%1 mm²").arg(area, 0, 'f', 1));
        h += row(qs(metal(p.material).label), QString("%1 g · %2 dwt").arg(p.weight, 0, 'f', 3).arg(p.weight / GRAMS_PER_DWT, 0, 'f', 2));
        for (const char* k : {"au18y", "au14y", "au22", "pt950", "ag925"})
          if (k != p.material) h += row(qs(metal(k).label), QString("%1 g").arg(p.volume / 1000 * metal(k).density, 0, 'f', 3));
      } else if (p.role == Part::Gem) {
        // gem specs straight from the template geometry
        double L = 0, W = 0;
        for (size_t i = 0; i < p.mesh.pos.size(); i += 3) { L = std::max(L, 2.0 * std::fabs(double(p.mesh.pos[i + 1]))); W = std::max(W, 2.0 * std::fabs(double(p.mesh.pos[i]))); }
        double zmin = 1e9, zmax = -1e9;
        for (size_t i = 2; i < p.mesh.pos.size(); i += 3) { zmin = std::min(zmin, double(p.mesh.pos[i])); zmax = std::max(zmax, double(p.mesh.pos[i])); }
        h += row("Stone", QString("%1 ×%2").arg(qs(stone(p.material).label)).arg(p.count));
        h += row("Length × width", QString("%1 × %2 mm").arg(L, 0, 'f', 2).arg(W, 0, 'f', 2));
        h += row("Total depth", QString("%1 mm (%2 %)").arg(zmax - zmin, 0, 'f', 2).arg((zmax - zmin) / std::max(W, 1e-9) * 100, 0, 'f', 1));
        h += row("Crown height", mm(zmax));
        h += row("Pavilion depth", mm(-zmin));
        h += row("Weight each", QString("%1 ct").arg(p.weight / p.count, 0, 'f', 3));
        h += row("Weight total", QString("%1 ct").arg(p.weight, 0, 'f', 3));
      }
    }
  }
  info_->setHtml(h + "</table>");
}

void MainWindow::refreshProduction() {
  const Result& r = doc_->result();
  QString h = "<style>td{padding:2px 8px} th{text-align:left;padding:6px 8px 2px;color:#9a9a9a;font-weight:600} .r{text-align:right}</style><table width='100%'>";
  h += QString("<tr><th colspan=3>Metal (one solid, %1)</th></tr>").arg(r.stats.watertight ? "watertight ✓" : "<span style='color:#e05a4a'>NOT watertight</span>");
  for (auto& [k, g] : r.stats.gramsByMetal) h += QString("<tr><td>%1</td><td class=r>%2 g</td><td class=r>%3 dwt</td></tr>").arg(qs(metal(k).label)).arg(g, 0, 'f', 3).arg(g / GRAMS_PER_DWT, 0, 'f', 2);
  h += QString("<tr><td>Volume</td><td class=r>%1 mm³</td><td></td></tr>").arg(r.stats.metalVolume, 0, 'f', 1);
  h += "<tr><th colspan=3>Same design in every alloy</th></tr>";
  for (auto& [k, m] : metals()) h += QString("<tr><td>%1</td><td class=r>%2 g</td><td class=r>%3 dwt</td></tr>").arg(qs(m.label)).arg(r.stats.metalVolume / 1000 * m.density, 0, 'f', 3).arg(r.stats.metalVolume / 1000 * m.density / GRAMS_PER_DWT, 0, 'f', 2);
  h += "<tr><th colspan=3>Stones (gem report)</th></tr>";
  for (auto& p : r.parts) {
    if (p.role != Part::Gem) continue;
    QString name;
    for (auto& nn : doc_->nodes()) if (nn.id == p.nodeId) name = qs(nn.name);
    h += QString("<tr><td>%1 — %2 ×%3</td><td class=r>%4 ct</td><td></td></tr>").arg(name.toHtmlEscaped(), qs(stone(p.material).label)).arg(p.count).arg(p.weight, 0, 'f', 3);
  }
  h += QString("<tr><td><b>Total</b></td><td class=r><b>%1 ct</b></td><td></td></tr>").arg(r.stats.carats, 0, 'f', 3);
  for (auto& e : r.stats.errors) h += QString("<tr><td colspan=3 style='color:#e0a83a'>⚠ %1</td></tr>").arg(qs(e).toHtmlEscaped());
  production_->setHtml(h + "</table>");
}

void MainWindow::refreshStatus() {
  const Stats& s = doc_->result().stats;
  QStringList parts;
  for (auto& [k, g] : s.gramsByMetal) parts << QString("%1 <b>%2 g</b>").arg(qs(metal(k).label)).arg(g, 0, 'f', 2);
  parts << QString("<b>%1</b> stone%2 · <b>%3 ct</b>").arg(s.stones).arg(s.stones == 1 ? "" : "s").arg(s.carats, 0, 'f', 2);
  parts << QString("%1k tris").arg(s.tris / 1000.0, 0, 'f', 1);
  parts << QString("rebuild %1 ms").arg(s.ms, 0, 'f', 0);
  parts << (s.watertight ? "<span style='color:#7fc97f'>✓ print-ready solid</span>" : "<span style='color:#e05a4a'>✗ not watertight</span>");
  if (!s.errors.empty()) parts << QString("<span style='color:#e0a83a'>⚠ %1</span>").arg(qs(s.errors.front()).toHtmlEscaped());
  status_->setText(parts.join("   ·   "));
}

void MainWindow::refreshTitle() {
  QString name = doc_->path().isEmpty() ? "Untitled" : QFileInfo(doc_->path()).completeBaseName();
  setWindowTitle(name + (doc_->dirty() ? " •" : "") + " — Facet");
  setWindowFilePath(doc_->path());
  setWindowModified(doc_->dirty());
}

bool MainWindow::confirmDiscard() {
  if (!doc_->dirty()) return true;
  auto b = QMessageBox::question(this, "Facet", "Save changes to this design first?", QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
  if (b == QMessageBox::Save) return saveFile(false);
  return b == QMessageBox::Discard;
}
void MainWindow::openFile() {
  QString f = QFileDialog::getOpenFileName(this, "Open design", {}, "Facet design (*.facet)");
  if (f.isEmpty()) return;
  MainWindow* w = doc_->nodes().empty() && !doc_->dirty() ? this : MainWindow::newWindow();  // keep this design open
  QString err;
  if (!w->doc_->open(f, &err)) QMessageBox::warning(w, "Facet", err);
}
bool MainWindow::saveFile(bool as) {
  QString f = doc_->path();
  if (as || f.isEmpty()) f = QFileDialog::getSaveFileName(this, "Save design", f.isEmpty() ? "design.facet" : f, "Facet design (*.facet)");
  if (f.isEmpty()) return false;
  if (!f.endsWith(".facet")) f += ".facet";
  QString err;
  if (!doc_->save(f, &err)) { QMessageBox::warning(this, "Facet", err); return false; }
  return true;
}
void MainWindow::exportStl(bool withGems) {
  if (!doc_->result().stats.watertight && QMessageBox::warning(this, "Facet", "The metal is not one watertight solid yet. Export anyway?", QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
  QString base = doc_->path().isEmpty() ? "design" : QFileInfo(doc_->path()).completeBaseName();
  QString f = QFileDialog::getSaveFileName(this, "Export STL", base + (withGems ? "-with-stones.stl" : ".stl"), "STL mesh (*.stl)");
  if (f.isEmpty()) return;
  QString err;
  if (!doc_->exportStl(f, withGems, &err)) QMessageBox::warning(this, "Facet", err);
  else statusBar()->showMessage("Exported " + f, 4000);
}
void MainWindow::saveImage() {
  QString f = QFileDialog::getSaveFileName(this, "Save image", "render.png", "PNG image (*.png)");
  if (!f.isEmpty()) view_->grabFramebuffer().save(f);
}

void MainWindow::closeEvent(QCloseEvent* e) {
  if (!confirmDiscard()) { e->ignore(); return; }
  windows().removeAll(this);
  e->accept();
}
void MainWindow::keyPressEvent(QKeyEvent* e) {
  if (e->key() == Qt::Key_Escape) { cancelCommand(); doc_->select({}); return; }
  if (e->key() == Qt::Key_F5) { props_->setFocus(); return; }
  if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && !doc_->selected().isEmpty()) { doc_->removeNode(doc_->selected()); return; }
  QMainWindow::keyPressEvent(e);
}
