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

#include "Document.h"
#include "ScrubField.h"
#include "Viewport.h"
#include "core/data.h"

using namespace facet;

static QString qs(const std::string& s) { return QString::fromStdString(s); }

// ---------------------------------------------------------------- icons (drawn: no image assets to ship)

static QIcon builderIcon(const std::string& type) {
  static std::map<std::string, QIcon> cache;
  if (auto it = cache.find(type); it != cache.end()) return it->second;
  QPixmap pm(64, 64);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QPen pen(QColor(226, 226, 226), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  QPen accent(QColor(122, 162, 232), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  p.setPen(pen);
  auto gem = [&](QPointF c, double s) { QPolygonF g{{c.x() - s, c.y() - s * 0.25}, {c.x() - s * 0.6, c.y() - s * 0.8}, {c.x() + s * 0.6, c.y() - s * 0.8}, {c.x() + s, c.y() - s * 0.25}, {c.x(), c.y() + s}}; p.drawPolygon(g); };
  const std::string& t = type;
  if (t == "ringRail") { p.drawEllipse(QPointF(32, 32), 22, 22); p.setPen(accent); p.drawLine(32, 4, 32, 14); }
  else if (t == "profilePlacer") { p.drawEllipse(QPointF(32, 34), 20, 20); p.setBrush(QColor(226, 226, 226)); p.drawRoundedRect(QRectF(25, 6, 14, 14), 5, 5); }
  else if (t == "sweep1") { p.drawEllipse(QPointF(32, 32), 24, 24); p.drawEllipse(QPointF(32, 32), 15, 15); }
  else if (t == "gemOnRail") { p.drawEllipse(QPointF(32, 40), 18, 18); p.setPen(accent); gem({32, 14}, 9); }
  else if (t == "gem") { p.setPen(accent); gem({32, 30}, 18); }
  else if (t == "gemsOnCurve") { QPainterPath c; c.moveTo(6, 48); c.quadTo(32, 8, 58, 48); p.drawPath(c); p.setPen(accent); for (QPointF q : {QPointF(12, 38), QPointF(32, 24), QPointF(52, 38)}) p.drawEllipse(q, 5, 5); }
  else if (t == "halo") { p.setPen(accent); for (int i = 0; i < 12; i++) { double a = i * 30 * DEG; p.drawEllipse(QPointF(32 + 22 * std::cos(a), 32 + 22 * std::sin(a)), 3.5, 3.5); } p.setPen(pen); gem({32, 31}, 11); }
  else if (t == "head") { p.drawLine(18, 52, 22, 18); p.drawLine(46, 52, 42, 18); p.drawLine(26, 52, 29, 22); p.drawLine(38, 52, 35, 22); p.drawEllipse(QPointF(32, 22), 9, 6); }
  else if (t == "prongPlacer") { p.setPen(accent); for (int x : {14, 32, 50}) p.drawEllipse(QPointF(x, 32), 7, 7); p.setPen(pen); for (int x : {23, 41}) { p.drawLine(x, 18, x, 46); } }
  else if (t == "bezel") { p.drawRoundedRect(QRectF(12, 16, 40, 32), 14, 14); p.setPen(accent); gem({32, 30}, 10); }
  else if (t == "bail") { p.drawEllipse(QRectF(22, 4, 20, 26)); p.setPen(accent); gem({32, 44}, 13); }
  else if (t == "jumpRing") { p.drawEllipse(QPointF(32, 32), 18, 18); p.drawEllipse(QPointF(32, 32), 12, 12); }
  else if (t == "earringPost") { p.setPen(accent); gem({32, 20}, 12); p.setPen(pen); p.drawLine(32, 34, 32, 60); }
  else if (t == "chain") { for (int i = 0; i < 4; i++) p.drawEllipse(QRectF(4 + i * 14, i % 2 ? 26 : 22, 18, i % 2 ? 12 : 20)); }
  else if (t == "sphere") { p.drawEllipse(QPointF(32, 32), 20, 20); p.drawArc(QRectF(12, 24, 40, 16), 0, -180 * 16); }
  else if (t == "box") { p.drawRect(QRectF(12, 22, 30, 28)); p.drawLine(12, 22, 22, 12); p.drawLine(42, 22, 52, 12); p.drawLine(22, 12, 52, 12); p.drawLine(52, 12, 52, 40); p.drawLine(42, 50, 52, 40); }
  else if (t == "cylinder") { p.drawEllipse(QRectF(14, 8, 36, 12)); p.drawLine(14, 14, 14, 50); p.drawLine(50, 14, 50, 50); p.drawArc(QRectF(14, 44, 36, 12), 0, -180 * 16); }
  else if (t == "torus") { p.drawEllipse(QRectF(6, 18, 52, 28)); p.drawEllipse(QRectF(20, 27, 24, 10)); }
  else if (t == "pipe") { QPainterPath c; c.moveTo(8, 50); c.cubicTo(20, 0, 44, 64, 56, 14); QPen w(QColor(226, 226, 226), 8, Qt::SolidLine, Qt::RoundCap); p.setPen(w); p.drawPath(c); }
  else if (t == "text") { QFont f("Georgia", 34, QFont::Bold); p.setFont(f); p.drawText(QRectF(0, 0, 64, 64), Qt::AlignCenter, "Aa"); }
  else if (t == "boolean") { p.drawEllipse(QPointF(24, 32), 16, 16); p.setPen(accent); p.drawEllipse(QPointF(40, 32), 16, 16); }
  else if (t == "transform") { p.drawLine(32, 6, 32, 58); p.drawLine(6, 32, 58, 32); p.drawLine(32, 6, 26, 12); p.drawLine(32, 6, 38, 12); p.drawLine(58, 32, 52, 26); p.drawLine(58, 32, 52, 38); }
  else if (t == "mirror") { p.setPen(accent); p.drawLine(32, 4, 32, 60); p.setPen(pen); gem({16, 30}, 9); gem({48, 30}, 9); }
  else if (t == "polarArray") { for (int i = 0; i < 6; i++) { double a = i * 60 * DEG; p.drawEllipse(QPointF(32 + 18 * std::cos(a), 32 + 18 * std::sin(a)), 6, 6); } }
  else if (t == "linearArray") { for (int i = 0; i < 4; i++) p.drawEllipse(QPointF(10 + i * 15, 32), 6, 6); }
  else if (t == "twist") { QPainterPath c; c.moveTo(20, 6); c.cubicTo(50, 20, 14, 44, 44, 58); p.drawPath(c); QPainterPath d; d.moveTo(44, 6); d.cubicTo(14, 20, 50, 44, 20, 58); p.drawPath(d); }
  else if (t == "taper") { QPolygonF q{{14, 56}, {50, 56}, {40, 8}, {24, 8}}; p.drawPolygon(q); }
  else if (t == "circle") { p.setPen(accent); p.drawEllipse(QPointF(32, 32), 22, 22); }
  else if (t == "ellipse") { p.setPen(accent); p.drawEllipse(QRectF(6, 16, 52, 32)); }
  else if (t == "rectangle") { p.setPen(accent); p.drawRoundedRect(QRectF(8, 16, 48, 32), 8, 8); }
  else if (t == "polygon") { p.setPen(accent); QPolygonF h; for (int i = 0; i < 6; i++) { double a = (90 + i * 60) * DEG; h << QPointF(32 + 22 * std::cos(a), 32 + 22 * std::sin(a)); } p.drawPolygon(h); }
  else if (t == "arc") { p.setPen(accent); p.drawArc(QRectF(10, 10, 44, 44), 30 * 16, 210 * 16); }
  else if (t == "line") { p.setPen(accent); p.drawLine(10, 54, 54, 10); }
  else if (t == "spline") { p.setPen(accent); QPainterPath c; c.moveTo(6, 44); c.cubicTo(20, 0, 40, 64, 58, 18); p.drawPath(c); }
  else if (t == "offsetCurve") { p.drawEllipse(QPointF(32, 32), 14, 14); p.setPen(accent); p.drawEllipse(QPointF(32, 32), 24, 24); }
  else { p.setFont(QFont("Helvetica", 28, QFont::Bold)); p.drawText(QRectF(0, 0, 64, 64), Qt::AlignCenter, qs(type.substr(0, 1)).toUpper()); }
  return cache[type] = QIcon(pm);
}

/** Top-view drawing of a real gem template: outline + crown facet edges (Matrix-style shape picker). */
static QIcon gemThumb(const std::string& shape, const std::string& cut) {
  static std::map<std::string, QIcon> cache;
  std::string key = shape + "|" + cut;
  if (auto it = cache.find(key); it != cache.end()) return it->second;
  const GemShape& gs = gemShape(shape);
  auto [L, W] = gs.presets[gs.presets.size() / 2];
  const GemTemplate& t = gemTemplate({cut, shape, L, W, cut == "cabochon" ? 45.0 : gs.depth, "diamond"});
  QPixmap pm(72, 72);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  double s = 58 / std::max(L, W);
  auto P = [&](uint32_t i) { return QPointF(36 + t.mesh.pos[i * 3] * s, 36 - t.mesh.pos[i * 3 + 1] * s); };
  QPolygonF outline;
  for (auto& q : t.outline) outline << QPointF(36 + q.x * s, 36 - q.y * s);
  QLinearGradient g(0, 0, 72, 72);
  g.setColorAt(0, QColor(236, 242, 252));
  g.setColorAt(1, QColor(150, 175, 215));
  p.setBrush(g);
  p.setPen(QPen(QColor(250, 250, 255), 1.4));
  p.drawPolygon(outline);
  p.setPen(QPen(QColor(70, 95, 140, 150), 0.8));
  for (size_t k = 0; k < t.mesh.tri.size(); k += 3) {
    auto a = t.mesh.tri[k], b = t.mesh.tri[k + 1], c = t.mesh.tri[k + 2];
    double nz = (t.mesh.pos[b * 3] - t.mesh.pos[a * 3]) * (t.mesh.pos[c * 3 + 1] - t.mesh.pos[a * 3 + 1]) - (t.mesh.pos[b * 3 + 1] - t.mesh.pos[a * 3 + 1]) * (t.mesh.pos[c * 3] - t.mesh.pos[a * 3]);
    if (nz <= 0) continue;  // crown-facing triangles only
    p.drawLine(P(a), P(b)); p.drawLine(P(b), P(c)); p.drawLine(P(c), P(a));
  }
  return cache[key] = QIcon(pm);
}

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

MainWindow::MainWindow() : doc_(new Document(this)) {
  setWindowTitle("Facet");
  resize(1680, 1040);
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
  addSeg({"Top", "Front", "Right", "Perspective", "Frame"}, [this](int i) {
    const QVector3D d[] = {{0, 0, 1}, {0, -1, 0}, {1, 0, 0}, {0.55f, -0.75f, 0.35f}};
    if (i < 4) view_->viewFrom(d[i]); else view_->frameAll();
  }, -1);
  hl->addStretch();
  cl->addWidget(header);
  cl->addWidget(view_, 1);
  setCentralWidget(centre);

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
  addDockWidget(Qt::RightDockWidgetArea, histDock);

  props_ = new QScrollArea;
  props_->setWidgetResizable(true);
  auto* propDock = new QDockWidget("Properties", this);
  propDock->setObjectName("properties");
  propDock->setWidget(props_);
  addDockWidget(Qt::RightDockWidgetArea, propDock);
  splitDockWidget(histDock, propDock, Qt::Vertical);

  info_ = new QTextBrowser;
  auto* infoDock = new QDockWidget("Info", this);
  infoDock->setObjectName("info");
  infoDock->setWidget(info_);
  addDockWidget(Qt::RightDockWidgetArea, infoDock);
  splitDockWidget(propDock, infoDock, Qt::Vertical);

  production_ = new QTextBrowser;
  auto* prodDock = new QDockWidget("Production", this);
  prodDock->setObjectName("production");
  prodDock->setWidget(production_);
  addDockWidget(Qt::RightDockWidgetArea, prodDock);
  tabifyDockWidget(infoDock, prodDock);
  infoDock->raise();
  resizeDocks({histDock, propDock, infoDock}, {220, 520, 280}, Qt::Vertical);
  resizeDocks({histDock}, {360}, Qt::Horizontal);

  status_ = new QLabel;
  statusBar()->addWidget(status_, 1);

  buildMenus();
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
    m.addSeparator();
    m.addAction("Delete", [=] { doc_->removeNode(id); });
    m.exec(history_->viewport()->mapToGlobal(pt));
  });
  connect(view_, &Viewport::picked, this, [this](const QString& id) { doc_->select(id); });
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

void MainWindow::buildMenus() {
  auto* file = menuBar()->addMenu("&File");
  file->addAction("New", QKeySequence::New, this, [this] { if (confirmDiscard()) doc_->newDesign(); });
  auto* tpl = file->addMenu("New from template");
  for (auto& t : templates()) {
    auto* a = tpl->addAction(qs(t.label), this, [this, k = t.key] { if (confirmDiscard()) doc_->newFromTemplate(k); });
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
  auto* add = menuBar()->addMenu("&Add");
  QMap<QString, QMenu*> sub;
  for (auto& b : builders()) {
    QString cat = qs(b.category);
    if (!sub.contains(cat)) sub[cat] = add->addMenu(cat);
    sub[cat]->addAction(builderIcon(b.type), qs(b.label), this, [this, t = b.type] { doc_->addNode(t); });
  }
  auto* view = menuBar()->addMenu("&View");
  view->addAction("Top", QKeySequence(Qt::Key_7), this, [this] { view_->viewFrom({0, 0, 1}); });
  view->addAction("Front", QKeySequence(Qt::Key_1), this, [this] { view_->viewFrom({0, -1, 0}); });
  view->addAction("Right", QKeySequence(Qt::Key_3), this, [this] { view_->viewFrom({1, 0, 0}); });
  view->addAction("Frame all", QKeySequence(Qt::Key_F), this, [this] { view_->frameAll(); });
  auto* help = menuBar()->addMenu("&Help");
  help->addAction("About Facet", this, [this] {
    QMessageBox::about(this, "Facet", "<b>Facet</b> 0.3<br>Parametric jewellery CAD for Mac and Windows.<br><br>Geometry: Manifold (Apache-2.0). UI: Qt (LGPL-3.0).");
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
  for (auto& c : categories_) ribbonTabs_->addTab(c);
  top->addWidget(ribbonTabs_);
  top->addStretch();
  auto* tplBtn = new QToolButton;
  tplBtn->setText("Templates ▾");
  tplBtn->setObjectName("tplBtn");
  tplBtn->setPopupMode(QToolButton::InstantPopup);
  auto* tplMenu = new QMenu(tplBtn);
  for (auto& t : templates()) {
    auto* a = tplMenu->addAction(qs(t.label + "  —  " + t.description), this, [this, k = t.key] { if (confirmDiscard()) doc_->newFromTemplate(k); });
    Q_UNUSED(a);
  }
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
  for (auto& b : builders()) {
    if (qs(b.category) != categories_.value(i)) continue;
    auto* a = ribbonBar_->addAction(builderIcon(b.type), qs(b.label), this, [this, t = b.type] { doc_->addNode(t); });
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
  if (!confirmDiscard()) return;
  QString f = QFileDialog::getOpenFileName(this, "Open design", {}, "Facet design (*.facet)");
  if (f.isEmpty()) return;
  QString err;
  if (!doc_->open(f, &err)) QMessageBox::warning(this, "Facet", err);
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

void MainWindow::closeEvent(QCloseEvent* e) { confirmDiscard() ? e->accept() : e->ignore(); }
void MainWindow::keyPressEvent(QKeyEvent* e) {
  if (e->key() == Qt::Key_F5) { props_->setFocus(); return; }
  if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && !doc_->selected().isEmpty()) { doc_->removeNode(doc_->selected()); return; }
  QMainWindow::keyPressEvent(e);
}
