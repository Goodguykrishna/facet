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

// Simple line icons for builders (drawn, so no image assets to ship).
static QIcon builderIcon(const std::string& type) {
  QPixmap pm(64, 64);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(QColor(225, 225, 225), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  if (type == "ringRail") { p.drawEllipse(QPointF(32, 32), 22, 22); p.setPen(QPen(QColor(120, 160, 230), 3)); p.drawLine(32, 4, 32, 14); }
  else if (type == "profilePlacer") { p.drawEllipse(QPointF(32, 34), 20, 20); p.setBrush(QColor(225, 225, 225)); p.drawRoundedRect(QRectF(25, 6, 14, 14), 5, 5); }
  else if (type == "sweep1") { p.drawEllipse(QPointF(32, 32), 24, 24); p.drawEllipse(QPointF(32, 32), 15, 15); }
  else if (type == "gemOnRail") { QPolygonF g{{14, 26}, {22, 14}, {42, 14}, {50, 26}, {32, 52}}; p.drawPolygon(g); p.drawLine(14, 26, 50, 26); }
  else if (type == "head") { p.drawLine(18, 52, 22, 18); p.drawLine(46, 52, 42, 18); p.drawLine(26, 52, 29, 22); p.drawLine(38, 52, 35, 22); p.drawEllipse(QPointF(32, 22), 9, 6); }
  return QIcon(pm);
}

MainWindow::MainWindow() : doc_(new Document(this)) {
  setWindowTitle("Facet");
  resize(1600, 1000);
  setDockNestingEnabled(true);

  // centre: viewport header + viewport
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
  addSeg({"Front", "Right", "Top", "Perspective", "Frame"}, [this](int i) {
    const QVector3D d[] = {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, {0.55f, -0.75f, 0.35f}};
    if (i < 4) view_->viewFrom(d[i]); else view_->frameAll();
  }, -1);
  hl->addStretch();
  cl->addWidget(header);
  cl->addWidget(view_, 1);
  setCentralWidget(centre);

  // right: History (Matrix "Dynamic Commands") + Properties; bottom-right: Production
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

  production_ = new QTextBrowser;
  auto* prodDock = new QDockWidget("Production", this);
  prodDock->setObjectName("production");
  prodDock->setWidget(production_);
  addDockWidget(Qt::RightDockWidgetArea, prodDock);
  tabifyDockWidget(propDock, prodDock);
  propDock->raise();
  resizeDocks({histDock, propDock}, {260, 640}, Qt::Vertical);
  resizeDocks({histDock}, {340}, Qt::Horizontal);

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
    if (col == 0) { if (Node* n = doc_->node(id); n && qs(n->name) != it->text(0)) doc_->renameNode(id, it->text(0)); }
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
    m.addAction(doc_->node(id) && doc_->node(id)->visible ? "Hide" : "Show", [=] { doc_->setVisible(id, !doc_->node(id)->visible); });
    m.addSeparator();
    m.addAction("Delete", [=] { doc_->removeNode(id); });
    m.exec(history_->viewport()->mapToGlobal(pt));
  });
  connect(view_, &Viewport::picked, this, [this](const QString& id) { doc_->select(id); });
  connect(doc_, &Document::structureChanged, this, [this] { refreshHistory(); refreshProperties(); refreshTitle(); });
  connect(doc_, &Document::paramsChanged, this, &MainWindow::refreshTitle);
  connect(doc_, &Document::evaluated, this, [this] {
    refreshProduction();
    refreshStatus();
    static bool first = true;
    if (first) { first = false; QTimer::singleShot(50, view_, [this] { view_->frameAll(); }); }
  });
  refreshHistory();
  refreshProperties();
  refreshTitle();
}

void MainWindow::buildMenus() {
  auto* file = menuBar()->addMenu("&File");
  file->addAction("New", QKeySequence::New, this, [this] { if (confirmDiscard()) doc_->newDesign(); });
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
  edit->addAction("Delete", QKeySequence(Qt::Key_X), this, [this] { if (!doc_->selected().isEmpty()) doc_->removeNode(doc_->selected()); });
  auto* add = menuBar()->addMenu("&Add");
  for (auto& b : builders()) add->addAction(builderIcon(b.type), qs(b.category + " ▸ " + b.label), this, [this, t = b.type] { doc_->addNode(t); });
  auto* view = menuBar()->addMenu("&View");
  view->addAction("Front", QKeySequence(Qt::Key_1), this, [this] { view_->viewFrom({0, -1, 0}); });
  view->addAction("Right", QKeySequence(Qt::Key_3), this, [this] { view_->viewFrom({1, 0, 0}); });
  view->addAction("Top", QKeySequence(Qt::Key_7), this, [this] { view_->viewFrom({0, 0, 1}); });
  view->addAction("Frame all", QKeySequence(Qt::Key_F), this, [this] { view_->frameAll(); });
  auto* help = menuBar()->addMenu("&Help");
  help->addAction("About Facet", this, [this] {
    QMessageBox::about(this, "Facet", "<b>Facet</b> 0.2<br>Parametric jewellery CAD for Mac and Windows.<br><br>"
                                      "Geometry: Manifold (Apache-2.0). UI: Qt (LGPL-3.0).");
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
  ribbonTabs_ = new QTabBar;
  ribbonTabs_->setObjectName("ribbonTabs");
  ribbonTabs_->setDrawBase(false);
  for (auto& b : builders()) if (!categories_.contains(qs(b.category))) categories_ << qs(b.category);
  for (auto& c : categories_) ribbonTabs_->addTab(c);
  ribbonBar_ = new QToolBar;
  ribbonBar_->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
  ribbonBar_->setIconSize(QSize(30, 30));
  v->addWidget(ribbonTabs_);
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
    auto* hint = new QLabel("Pick a builder from the ribbon, or click part of the design.\n\nDrag a value to scrub it live · click to type · Shift = fine · ⌘Z undo");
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

  const bool isGem = n->type == "gemOnRail";
  const GemShape& shape = gemShape(n->str("shape"));
  for (auto& pd : def->params) {
    QWidget* field = nullptr;
    if (isGem && pd.key == "W" && shape.ratio == 1 && n->str("shape") != "heart") continue;
    if (isGem && (pd.key == "depth" || pd.key == "stone") && n->str("cut") == "pearl") continue;
    if (n->type == "head" && pd.key == "overall" && n->flag("autoHeight")) continue;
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
            QString d = QString::number(s.toCirc(v) / PI, 'f', 2);
            return (s.fmt ? qs(s.fmt(v)) : QString::number(v, 'g', 6)) + "   (Ø " + d + " mm)";
          };
        }
        connect(f, &ScrubField::changed, this, [this, id, key = pd.key](double v, bool live) { doc_->setParam(id, key, v, live); });
        field = f;
        break;
      }
      case PKind::Enum: {
        auto* c = new QComboBox;
        for (auto& [k, label] : pd.options) c->addItem(qs(label), qs(k));
        c->setCurrentIndex(std::max(0, c->findData(qs(n->str(pd.key)))));
        connect(c, &QComboBox::activated, this, [this, id, c, key = pd.key, type = n->type](int) {
          std::string v = c->currentData().toString().toStdString();
          Node* nn = doc_->node(id);
          if (!nn) return;
          if (type == "ringRail" && key == "region")  // keep the same physical size when switching region
            doc_->setParam(id, "size", convertSize(nn->num("size"), nn->str("region"), v), true);
          if (type == "gemOnRail" && key == "shape") {  // new shape: sensible preset + proportions
            const GemShape& gs = gemShape(v);
            auto [L, W] = gs.presets[gs.presets.size() / 2];
            doc_->setParam(id, "L", L, true);
            doc_->setParam(id, "W", W, true);
            doc_->setParam(id, "depth", gs.depth, true);
          }
          doc_->setParam(id, key, v);
          QTimer::singleShot(0, this, &MainWindow::refreshProperties);
        });
        field = c;
        break;
      }
      case PKind::Bool: {
        auto* c = new QCheckBox;
        c->setChecked(n->flag(pd.key));
        connect(c, &QCheckBox::toggled, this, [this, id, key = pd.key](bool on) {
          doc_->setParam(id, key, on);
          QTimer::singleShot(0, this, &MainWindow::refreshProperties);
        });
        field = c;
        break;
      }
      case PKind::Ref: {
        auto* c = new QComboBox;
        c->addItem("— none —", QString());
        for (auto& x : doc_->nodes()) if (x.id != n->id && builder(x.type) && builder(x.type)->out == pd.accepts) c->addItem(qs(x.name), qs(x.id));
        c->setCurrentIndex(std::max(0, c->findData(qs(n->str(pd.key)))));
        connect(c, &QComboBox::activated, this, [this, id, c, key = pd.key](int) { doc_->setParam(id, key, c->currentData().toString().toStdString()); });
        field = c;
        break;
      }
      case PKind::RefList: {
        auto* l = new QListWidget;
        auto chosen = n->list(pd.key);
        for (auto& x : doc_->nodes()) {
          if (!builder(x.type) || builder(x.type)->out != pd.accepts) continue;
          auto* it = new QListWidgetItem(qs(x.name), l);
          it->setData(Qt::UserRole, qs(x.id));
          it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
          it->setCheckState(std::find(chosen.begin(), chosen.end(), x.id) != chosen.end() ? Qt::Checked : Qt::Unchecked);
        }
        l->setMaximumHeight(22 * std::max(2, l->count()) + 6);
        connect(l, &QListWidget::itemChanged, this, [this, id, l, key = pd.key](QListWidgetItem*) {
          QStringList ids;
          for (int i = 0; i < l->count(); i++) if (l->item(i)->checkState() == Qt::Checked) ids << l->item(i)->data(Qt::UserRole).toString();
          doc_->setParam(id, key, ids.join(',').toStdString());
        });
        field = l;
        break;
      }
      case PKind::Text: break;
    }
    if (!field) continue;
    if (!pd.tip.empty()) field->setToolTip(qs(pd.tip));
    form->addRow(qs(pd.label), field);

    // Matrix-style size chart right after the shape
    if (isGem && pd.key == "shape" && n->str("cut") == "diamond") {
      auto* chart = new QComboBox;
      chart->addItem("Size chart…");
      for (auto [L, W] : shape.presets) {
        GemSpec s{"diamond", n->str("shape"), L, W, n->num("depth"), n->str("stone")};
        double ct = gemTemplate(s).carat;
        chart->addItem(L == W ? QString("%1 mm   %2 ct").arg(L, 0, 'f', 2).arg(ct, 0, 'f', 3) : QString("%1 × %2 mm   %3 ct").arg(L, 0, 'f', 2).arg(W, 0, 'f', 2).arg(ct, 0, 'f', 3),
                       QVariantList{L, W});
      }
      connect(chart, &QComboBox::activated, this, [this, id, chart](int i) {
        if (i == 0) return;
        auto lw = chart->itemData(i).toList();
        doc_->setParam(id, "L", lw[0].toDouble(), true);
        doc_->setParam(id, "W", lw[1].toDouble());
        QTimer::singleShot(0, this, &MainWindow::refreshProperties);
      });
      form->addRow("", chart);
    }
  }
  props_->setWidget(page);
}

void MainWindow::refreshProduction() {
  const Result& r = doc_->result();
  QString h = "<style>td{padding:2px 8px} th{text-align:left;padding:6px 8px 2px;color:#9a9a9a;font-weight:600} .r{text-align:right}</style><table width='100%'>";
  h += QString("<tr><th colspan=3>Metal (one solid, %1)</th></tr>").arg(r.stats.watertight ? "watertight ✓" : "<span style='color:#e05a4a'>NOT watertight</span>");
  for (auto& [k, g] : r.stats.gramsByMetal) h += QString("<tr><td>%1</td><td class=r>%2 g</td><td class=r>%3 dwt</td></tr>").arg(qs(metal(k).label)).arg(g, 0, 'f', 3).arg(g / GRAMS_PER_DWT, 0, 'f', 2);
  h += QString("<tr><td>Volume</td><td class=r>%1 mm³</td><td></td></tr>").arg(r.stats.metalVolume, 0, 'f', 1);
  h += "<tr><th colspan=3>Same design in every alloy</th></tr>";
  for (auto& [k, m] : metals()) h += QString("<tr><td>%1</td><td class=r>%2 g</td><td class=r>%3 dwt</td></tr>").arg(qs(m.label)).arg(r.stats.metalVolume / 1000 * m.density, 0, 'f', 3).arg(r.stats.metalVolume / 1000 * m.density / GRAMS_PER_DWT, 0, 'f', 2);
  h += "<tr><th colspan=3>Stones</th></tr>";
  for (auto& p : r.parts) {
    if (p.role != Part::Gem) continue;
    QString name;
    for (auto& n : doc_->nodes()) if (n.id == p.nodeId) name = qs(n.name);
    h += QString("<tr><td>%1 — %2 ×%3</td><td class=r>%4 ct</td><td></td></tr>").arg(name, qs(stone(p.material).label)).arg(p.count).arg(p.weight, 0, 'f', 3);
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
  else QTimer::singleShot(300, view_, [this] { view_->frameAll(); });
}
bool MainWindow::saveFile(bool as) {
  QString f = doc_->path();
  if (as || f.isEmpty()) f = QFileDialog::getSaveFileName(this, "Save design", f.isEmpty() ? "ring.facet" : f, "Facet design (*.facet)");
  if (f.isEmpty()) return false;
  if (!f.endsWith(".facet")) f += ".facet";
  QString err;
  if (!doc_->save(f, &err)) { QMessageBox::warning(this, "Facet", err); return false; }
  return true;
}
void MainWindow::exportStl(bool withGems) {
  if (!doc_->result().stats.watertight && QMessageBox::warning(this, "Facet", "The metal is not one watertight solid yet. Export anyway?", QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
  QString base = doc_->path().isEmpty() ? "ring" : QFileInfo(doc_->path()).completeBaseName();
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
  if (e->key() == Qt::Key_F5) { /* edit selected = focus properties */ props_->setFocus(); return; }
  QMainWindow::keyPressEvent(e);
}
