#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <numeric>
#include <QDoubleSpinBox>
#include <QDateTime>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QBuffer>
#include <QDrag>
#include <QMouseEvent>
#include <optional>
#include <QPrintDialog>
#include <QPrinter>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QTextBrowser>
#include <QProgressDialog>
#include <QPushButton>
#include <QClipboard>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QSaveFile>
#include <QtConcurrent/QtConcurrentRun>
#include <QShortcut>
#include <QRegularExpression>
#include <QSettings>
#include <QInputDialog>
#include <QJsonDocument>
#include <QScrollArea>
#include <QJsonObject>
#include <QScreen>
#include <QStatusBar>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QTabBar>
#include <QRadioButton>
#include <QButtonGroup>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QWidgetAction>
#include <QStackedWidget>
#include <QResizeEvent>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <array>
#include <memory>

#include "Document.h"
#include "GemLibrary.h"
#include "Icons.h"
#include "Areas.h"
#include "BlenderUI.h"
#include "LayersPanel.h"
#include "ProductionPanel.h"
#include "RenderStudio.h"
#include "Preferences.h"
#include "ScrubField.h"
#include "Viewport.h"
#include "core/analysis.h"
#include "core/builder_util.h"
#include "core/data.h"
#include "core/exchange.h"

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
    if (auto d = std::get_if<double>(&it->second)) have = numText(*d, 6);  // conditions are written with '.
    else if (auto s = std::get_if<std::string>(&it->second)) have = *s;
    else have = std::get<bool>(it->second) ? "1" : "0";
  }
  // "kind=radius|diameter": any of the alternatives
  bool match = false;
  for (size_t i = 0, j; i <= want.size(); i = j + 1) {
    j = want.find('|', i);
    if (j == std::string::npos) j = want.size();
    match |= have == want.substr(i, j - i);
  }
  return match != neg;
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

QWidget* MainWindow::buildViewports() {
  // the centre is a tree of 3D-view areas (split, join, maximise); each workspace keeps its own arrangement
  areas_ = new AreaHost([this] { return makeView(); }, [this](Viewport* v) { retireView(v); });
  connect(areas_, &AreaHost::changed, this, &MainWindow::syncViews);
  connect(areas_, &AreaHost::titleChanged, this, [this](ViewArea* x) { if (viewBtn_ && viewBtn_->menu() == x->menu()) viewBtn_->setText(x->title()); });
  areas_->load(AreaHost::preset("single"));
  return areas_;
}

Viewport* MainWindow::makeView() {
  auto* v = new Viewport(doc_);
  v->setGemWire(QSettings().value("display/gemsWireOverlay", false).toBool());  // off: stones follow the shading
  if (view_) v->copySettings(*view_);  // a new area works like the one it came from
  else v->setWallLimit(production_ ? production_->rules().minWall : 0.6);
  wireViewport(v);
  views_.push_back(v);
  return v;
}

void MainWindow::retireView(Viewport* v) {
  std::erase(views_, v);
  if (view_ == v) view_ = views_.empty() ? nullptr : views_.front();
}

void MainWindow::syncViews() {
  // views_ / panes_ in reading order; one of them is always the active view
  views_.clear();
  panes_.clear();
  for (ViewArea* a : areas_->areas()) { views_.push_back(a->view()); panes_.push_back(a); }
  if (ViewArea* m = areas_->maximized()) view_ = m->view();
  if (std::find(views_.begin(), views_.end(), view_) == views_.end()) view_ = views_.empty() ? nullptr : views_.front();
  const auto all = areas_->areas();
  for (ViewArea* a : all) {
    a->setActive(a->view() == view_);
    a->setHeaderShown(true);  // Blender: every 3D view has its header
  }
  viewBtn_->hide();
}

void MainWindow::setActiveView(Viewport* v) {
  view_ = v;
  for (ViewArea* a : areas_->areas()) a->setActive(a->view() == v);
}

void MainWindow::wireViewport(Viewport* v) {
  connect(v, &Viewport::activated, this, &MainWindow::setActiveView);
  connect(v, &Viewport::picked, this, &MainWindow::onPicked);
  connect(v, &Viewport::drawn, this, &MainWindow::onDrawn);
  connect(v, &Viewport::surfacePoint, this, &MainWindow::onSurfacePoint);
  connect(v, &Viewport::finishTool, this, &MainWindow::finishCommand);
  connect(v, &Viewport::contextMenu, this, [this](QPoint at) { if (objectMenu_) objectMenu_->exec(at); });
  connect(v, &Viewport::cancelTool, this, &MainWindow::escape);
  connect(v, &Viewport::measured, this, [this](const QString& t) { setPrompt(t + "   ·   click again to measure more"); });
  connect(v, &Viewport::modalInfo, this, [this](const QString& t) { setPrompt(t); });
  connect(v, &Viewport::cursorMoved, this, [this, v](const V3& p, const QString& plane, const QString& snap) {
    coords_->setVisible(v->tool() != Viewport::Tool::Select && v->tool() != Viewport::Tool::Pick);  // coordinates only while drawing
    coords_->setText(QString("x %1   y %2   z %3   ·   %4%5").arg(p.x, 0, 'f', 3).arg(p.y, 0, 'f', 3).arg(p.z, 0, 'f', 3).arg(plane[0].toUpper() + plane.mid(1))
                         .arg(snap.isEmpty() ? QString() : QString("   ·   <span style='color:#ffd84a'>%1</span>").arg(snap)));
  });
  connect(v, &Viewport::handleEdited, this, [this](const QString& id, const std::string& key, double val, bool live) {
    Node* n = doc_->node(id);
    const BuilderDef* def = n ? builder(n->type) : nullptr;
    if (!def) return;
    for (auto& pd : def->params)
      if (pd.key == key) {
        double mn = pd.min, mx = pd.max, st = pd.step;
        if (n->type == "ringRail" && key == "size") { const auto& sz = sizeSystem(n->str("region")); mn = sz.min; mx = sz.max; st = sz.step; }
        val = std::clamp(std::round(val / st) * st, mn, mx);
        setPrompt(QString("<b>%1</b> = %2 %3   ·   Shift = fine   ·   Enter to accept").arg(qs(pd.label)).arg(val, 0, 'g', 6).arg(qs(pd.unit)));
      }
    doc_->setParam(id, key, val, live);
    if (!live) { refreshProperties(); setPrompt({}); }
  });
  connect(v, &Viewport::textParamEdited, this, [this](const QString& id, const std::string& key, const std::string& text, bool live) {
    if (!doc_->editing().isEmpty() && doc_->editing() != id) doc_->acceptEdit();
    doc_->setParam(id, key, text, live);
    if (!live) { refreshProperties(); setPrompt("Drag points to reshape  ·  ⌥-click the curve to add a point  ·  Delete removes the point under the mouse"); }
  });
  connect(v, &Viewport::xformEdited, this, [this](const QString& id, const std::string& xf, double s, bool live) {
    if (!doc_->editing().isEmpty() && doc_->editing() != id) doc_->acceptEdit();  // moving something else ends the open command
    doc_->setParams(id, {{"_xf", xf}, {"_s", s}}, live);
    if (!live) refreshProperties();
  });
}

void MainWindow::maximizeView(int index) {
  if (index < 0) { areas_->maximize(nullptr); return; }
  if (index >= int(views_.size())) return;
  Viewport* v = views_[size_t(index)];
  areas_->maximize(areas_->areaOf(v));
  setActiveView(v);
}

void MainWindow::toggleMaximize() {
  ViewArea* a = areas_->areaOf(view_);
  areas_->maximize(areas_->maximized() == a ? nullptr : a);
}

MainWindow::MainWindow() : doc_(new Document(this)) {
  setAcceptDrops(true);  // drop a .facet to open it, a mesh to import it
  windows().append(this);
  doc_->enableRecovery(Document::defaultRecoveryDir(), prefs::autosaveMinutes() * 60000);  // unsaved work survives a crash
  setWindowTitle("Facet");
  resize(1760, 1080);
  setDockNestingEnabled(true);

  // centre: prompt bar (Matrix command line) over the four viewports
  auto* centre = new QWidget;
  auto* cl = new QVBoxLayout(centre);
  cl->setContentsMargins(0, 0, 0, 0);
  cl->setSpacing(0);
  // MatrixGold's centre: the views, then a row with the view menu and the object snaps, the command history,
  // and the command line with its prompt ("Command:" when idle, the step to take while a command runs)
  viewBtn_ = new QToolButton;  // the view's menu when one view fills the centre (its own header is hidden then)
  viewBtn_->setObjectName("viewTitle");
  viewBtn_->setPopupMode(QToolButton::InstantPopup);
  viewBtn_->setToolTip("Choose the view, split it, maximise (Ctrl+Space)");
  viewBtn_->hide();
  QWidget* areasW = buildViewports();
  auto* snapRow = new QWidget;
  snapRow->setObjectName("snapRow");
  auto* sr = new QHBoxLayout(snapRow);
  sr->setContentsMargins(6, 2, 8, 2);
  sr->setSpacing(10);
  sr->addWidget(viewBtn_);
  osnapMask_ = Viewport::End | Viewport::Mid | Viewport::Cen | Viewport::Quad | Viewport::GemPt | Viewport::Int | Viewport::Origin;
  for (auto [name, bit, tip] : std::vector<std::tuple<const char*, int, const char*>>{
           {"End", Viewport::End, "Curve and line ends"}, {"Near", Viewport::Near, "Anywhere on a curve"}, {"Mid", Viewport::Mid, "Middle of a segment"},
           {"Centre", Viewport::Cen, "Centre of a circle or arc"}, {"Quad", Viewport::Quad, "Quadrant points of circles"}, {"Intersection", Viewport::Int, "Where two curves cross"},
           {"Perp", Viewport::Perp, "Square off from the last point onto a curve"}, {"Tan", Viewport::Tan, "Touch a curve from the last point"},
           {"Gem", Viewport::GemPt, "Gem centres"}, {"Origin", Viewport::Origin, "The world centre (0, 0, 0)"}}) {
    auto* cb = new QCheckBox(name);
    cb->setObjectName("snapKind");
    cb->setToolTip(QString("Object snap: ") + tip);
    cb->setChecked(osnapMask_ & bit);
    connect(cb, &QCheckBox::toggled, this, [this, bit](bool on) {
      osnapMask_ = on ? (osnapMask_ | bit) : (osnapMask_ & ~bit);
      if (osnapBtn_->isChecked()) for (auto* w : views_) w->setOsnap(osnapMask_);
    });
    sr->addWidget(cb);
  }
  sr->addStretch();
  snapPanel_ = snapRow;  // shown from the 3D view header's snapping popover (Blender's magnet)
  cmdHistory_ = new QPlainTextEdit;
  cmdHistory_->setObjectName("cmdHistory");
  cmdHistory_->setReadOnly(true);
  cmdHistory_->setMaximumBlockCount(300);
  cmdHistory_->setFocusPolicy(Qt::NoFocus);
  cmdHistory_->setPlaceholderText("What you do appears here (Blender's Info editor; MatrixGold's command history)");
  promptBar_ = new QWidget;
  promptBar_->setObjectName("promptBar");
  auto* pb = new QHBoxLayout(promptBar_);
  pb->setContentsMargins(6, 2, 8, 2);
  promptLabel_ = new QLabel("Command:");
  promptLabel_->setObjectName("prompt");
  pb->addWidget(promptLabel_);
  cmdLine_ = new QLineEdit;
  cmdLine_->setObjectName("cmdLine");
  cmdLine_->setPlaceholderText("type a command, or a value while editing (size 9)");
  cmdLine_->hide();  // / opens it
  connect(cmdLine_, &QLineEdit::returnPressed, this, [this] {
    const QString t = cmdLine_->text().trimmed();
    cmdLine_->clear();
    cmdLine_->hide();
    if (view_) view_->setFocus();
    if (!t.isEmpty()) cmdHistory_->appendPlainText("Command: " + t);
    runCommandLine(t);
  });
  cmdLine_->installEventFilter(this);  // its Enter ends there (eventFilter): the window must not also read it as Accept
  pb->addWidget(cmdLine_, 1);
  promptButtons_ = new QHBoxLayout;
  pb->addLayout(promptButtons_);
  escBtn_ = new QPushButton("Cancel  Esc");
  escBtn_->setObjectName("promptBtn");
  escBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);  // never a bar across the window
  connect(escBtn_, &QPushButton::clicked, this, &MainWindow::escape);
  pb->addStretch(0);  // takes the room while the command line is hidden (the line has stretch 1 when shown)
  pb->addWidget(escBtn_);
  // Blender: the tool-settings strip under the 3D view's header carries the command line; the Info editor sits below
  cl->addWidget(areasW, 1);
  auto* infoArea = new QWidget;
  infoArea->setObjectName("infoArea");
  auto* il = new QVBoxLayout(infoArea);
  il->setContentsMargins(0, 0, 0, 0);
  il->setSpacing(0);
  auto* infoHead = new QWidget;
  infoHead->setObjectName("areaHeader");
  auto* ih = new QHBoxLayout(infoHead);
  ih->setContentsMargins(6, 2, 6, 2);
  ih->setSpacing(6);
  auto* infoIcon = new QLabel;
  infoIcon->setPixmap(svgIcon("info-circle", QColor(200, 200, 200)).pixmap(14, 14));
  ih->addWidget(infoIcon);
  auto* infoTitle = new QLabel("Info");
  infoTitle->setObjectName("areaTitle");
  ih->addWidget(infoTitle);
  promptBar_->layout()->setContentsMargins(6, 0, 0, 0);
  ih->addWidget(promptBar_, 1);  // the command line: its prompt, what you type, Accept / Cancel
  auto* clearInfo = new QToolButton;
  clearInfo->setObjectName("headerBtn");
  clearInfo->setText("Clear");
  connect(clearInfo, &QToolButton::clicked, cmdHistory_, &QPlainTextEdit::clear);
  ih->addWidget(clearInfo);
  il->addWidget(infoHead);
  cmdHistory_->setFixedHeight(58);
  il->addWidget(cmdHistory_);
  cl->addWidget(infoArea);
  // the Render workspace swaps everything under the top bar for the studio (Blender's workspaces, KeyShot's layout)
  centreStack_ = new QStackedWidget;
  centreStack_->addWidget(centre);
  studio_ = new RenderStudio(doc_);
  centreStack_->addWidget(studio_);
  setCentralWidget(centreStack_);
  connect(studio_, &RenderStudio::renderRequested, this, [this] { openRender()->start(); });
  connect(studio_, &RenderStudio::outputRequested, this, [this] { openRender(); });
  connect(studio_, &RenderStudio::batchRequested, this, [this] { openRender()->askBatch(); });
  connect(studio_, &RenderStudio::turntableRequested, this, [this] { openRender()->askTurntable(); });

  // right column: [History | Layers] / Properties / [Info | Metal Weights | Gem Report]
  history_ = new QTreeWidget;
  history_->setHeaderHidden(true);
  history_->setColumnCount(3);
  history_->header()->setStretchLastSection(false);
  history_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  history_->setColumnWidth(1, 28);
  history_->setColumnWidth(2, 24);
  history_->setEditTriggers(QAbstractItemView::NoEditTriggers);  // double-click = Edit (F5); rename from the ⋮ menu
  history_->setContextMenuPolicy(Qt::CustomContextMenu);
  auto dock = [this](const char* title, const char* id, QWidget* w) {
    auto* d = new QDockWidget(title, this);
    d->setObjectName(id);
    d->setWidget(w);
    return d;
  };
  // Matrix's Dynamic Commands: search + All / Selected / Visible over the list of commands, newest on top
  auto* histBox = new QWidget;
  auto* hv = new QVBoxLayout(histBox);
  hv->setContentsMargins(0, 2, 0, 0);
  hv->setSpacing(4);
  histFilter_ = new QLineEdit;
  histFilter_->setObjectName("panelFilter");
  histFilter_->setPlaceholderText("Search");
  histFilter_->setClearButtonEnabled(true);
  histFilter_->addAction(svgIcon("search", QColor(140, 140, 146)), QLineEdit::LeadingPosition);
  // Blender's Outliner header holds the search and the filter (see areaHeader); the list fills the area
  auto* modes = new QHBoxLayout;
  modes->setSpacing(10);
  histShow_ = new QButtonGroup(this);
  int mi = 0;
  for (const char* m : {"All", "Selected", "Visible"}) {
    auto* r = new QRadioButton(m);
    r->setObjectName("histMode");
    r->setChecked(mi == 0);
    histShow_->addButton(r, mi++);
    modes->addWidget(r);
  }
  modes->addStretch();
  {  // the All / Selected / Visible choice lives in the header's filter menu (Blender's funnel)
    auto* holder = new QWidget(histBox);
    holder->setLayout(modes);
    holder->hide();
  }
  hv->addWidget(history_, 1);
  connect(histFilter_, &QLineEdit::textChanged, this, [this] { refreshHistory(); });
  connect(histShow_, &QButtonGroup::idClicked, this, [this] { refreshHistory(); });
  auto* histDock = dock("Dynamic Commands", "history", histBox);
  layers_ = new LayersPanel(doc_);
  props_ = new QScrollArea;
  props_->setWidgetResizable(true);
  props_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // the panel fits its width; never scroll sideways
  info_ = new QTextBrowser;
  metalTable_ = new QTableWidget;
  gemTable_ = new QTableWidget;
  gemTable_->setObjectName("gemTable");
  for (auto* t : {metalTable_, gemTable_}) {
    t->verticalHeader()->hide();
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->horizontalHeader()->setStretchLastSection(true);
    t->setShowGrid(false);
    t->setAlternatingRowColors(true);
  }
  auto* metalBox = new QWidget;
  auto* mv = new QVBoxLayout(metalBox);
  mv->setContentsMargins(0, 0, 0, 0);
  auto* unitBtn = new QPushButton("Show pennyweight (dwt)");
  unitBtn->setCheckable(true);
  connect(unitBtn, &QPushButton::toggled, this, [this](bool on) { dwt_ = on; refreshProduction(); });
  mv->addWidget(metalTable_);
  mv->addWidget(unitBtn);
  auto* gemBox = new QWidget;
  auto* gvb = new QVBoxLayout(gemBox);
  gvb->setContentsMargins(0, 0, 0, 0);
  auto* csv = new QPushButton("Export CSV…");
  connect(csv, &QPushButton::clicked, this, &MainWindow::exportGemCsv);
  auto* pick = new QPushButton("Select");
  pick->setObjectName("gemReportSelect");
  pick->setToolTip("Select the stones of the highlighted rows in the view (double-click a row does the same)");
  auto selectRows = [this] {  // MatrixGold: pick stones straight from the report
    QStringList ids;
    for (auto* it : gemTable_->selectedItems()) { const QString id = it->data(Qt::UserRole).toString(); if (!id.isEmpty() && !ids.contains(id)) ids << id; }
    if (!ids.isEmpty()) doc_->setSelection(ids);
  };
  connect(pick, &QPushButton::clicked, this, selectRows);
  connect(gemTable_, &QTableWidget::itemDoubleClicked, this, selectRows);
  auto* gemButtons = new QHBoxLayout;
  gemButtons->addWidget(pick);
  gemButtons->addWidget(csv, 1);
  gvb->addWidget(gemTable_);
  gvb->addLayout(gemButtons);
  production_ = new ProductionPanel;
  auto* prodScroll = new QScrollArea;
  prodScroll->setWidgetResizable(true);
  prodScroll->setWidget(production_);

  library_ = new GemLibrary;
  auto* libScroll = new QScrollArea;
  libScroll->setWidgetResizable(true);
  libScroll->setWidget(library_);
  // Blender's Properties editor: one panel, one topic at a time behind a column of icon tabs
  propsEd_ = new PropertiesEditor;
  propsEd_->addPage("object", svgIcon("adjustments"), "Object: the selected command's settings and placement", props_);
  propsEd_->addPage("library", svgIcon("diamonds"), "Gem Library: shape, cut, size", libScroll);
  propsEd_->addPage("info", svgIcon("info-circle"), "Info: sizes and measurements", info_);
  propsEd_->addPage("metalweights", svgIcon("report-analytics"), "Metal Weights in every alloy", metalBox);
  propsEd_->addPage("gemreport", svgIcon("report"), "Gem Report: the stone list", gemBox);
  propsEd_->addPage("production", svgIcon("clipboard-list"), "Production Check", prodScroll);
  propsEd_->setCurrent("object");
  auto* propDock = dock("Properties", "properties", propsEd_);
  // MatrixGold's left column: Quick Commands, Layers, Display Modes
  quickPanel_ = new QuickCommandsPanel;
  auto* quickDock = dock("Quick Commands", "quick", quickPanel_);
  projects_ = new ProjectsPanel;
  connect(projects_, &ProjectsPanel::open, this, [](const QString& f) { MainWindow::openPath(f); });
  auto* projDock = dock("Projects", "projects", projects_);
  recentPanel_ = new RecentCommandsPanel;
  connect(recentPanel_, &RecentCommandsPanel::run, this, &MainWindow::runCommand);
  auto* recentDock = dock("Recent", "recent", recentPanel_);
  connect(quickPanel_, &QuickCommandsPanel::run, this, [this](const QString& id) { runCommand(id); });
  auto* layerDock = dock("Layers", "layers", layers_);
  auto* display = new DisplayModesPanel;
  auto sphere = [](QColor hi, QColor lo, bool glossy) {
    QPixmap pm(68, 68);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QRadialGradient g(QPointF(26, 24), 40, QPointF(22, 20));
    g.setColorAt(0, glossy ? QColor(255, 255, 255) : hi.lighter(115));
    g.setColorAt(glossy ? 0.18 : 0.0, hi);
    g.setColorAt(1, lo);
    p.setBrush(g);
    p.setPen(QPen(QColor(0, 0, 0, 90), 1));
    p.drawEllipse(QRectF(4, 4, 60, 60));
    return QIcon(pm);
  };
  auto shade = [this](Viewport::Shading s) {
    return [this, s](bool all) {
      if (all || !view_) for (auto* v : views_) v->setShading(s);
      else view_->setShading(s);
    };
  };
  auto ghost = [](bool see) {  // wire / ghost: a ring drawn as lines, its back half faint when ghosted
    QPixmap pm(68, 68);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    if (see) { p.setBrush(QColor(222, 186, 92, 110)); p.setPen(Qt::NoPen); p.drawEllipse(QRectF(4, 4, 60, 60)); }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(222, 186, 92), 2));
    p.drawEllipse(QRectF(4, 4, 60, 60));
    p.drawEllipse(QRectF(4, 24, 60, 20));
    p.drawEllipse(QRectF(24, 4, 20, 60));
    return QIcon(pm);
  };
  display->addMode("Material", sphere(QColor(222, 186, 92), QColor(70, 50, 15), true), shade(Viewport::Shading::Material), true);
  display->addMode("Studio", sphere(QColor(236, 236, 240), QColor(120, 120, 130), true), shade(Viewport::Shading::Studio));
  display->addMode("Clay", sphere(QColor(170, 170, 172), QColor(70, 70, 74), false), shade(Viewport::Shading::Clay));
  display->addMode("Ghosted", ghost(true), shade(Viewport::Shading::Ghosted));
  display->addMode("Wire", ghost(false), shade(Viewport::Shading::Wireframe));
  // MatrixGold draws stones as see-through wireframes while modelling; the shaded stone stays one click away
  auto* displayBox = new QWidget;
  auto* dv = new QVBoxLayout(displayBox);
  dv->setContentsMargins(0, 0, 0, 6);
  dv->setSpacing(2);
  dv->addWidget(display);
  gemWireBox_ = new QCheckBox("Gems as wireframe");
  gemWireBox_->setObjectName("aidCheck");
  gemWireBox_->setToolTip("Show stones as their facet edges (see-through, like MatrixGold), or as shaded stones");
  gemWireBox_->setChecked(QSettings().value("display/gemsWireOverlay", false).toBool());
  connect(gemWireBox_, &QCheckBox::toggled, this, [this](bool on) {
    QSettings().setValue("display/gemsWireOverlay", on);
    for (auto* v : views_) v->setGemWire(on);
  });
  auto* gwRow = new QHBoxLayout;
  gwRow->setContentsMargins(10, 0, 6, 0);
  gwRow->addWidget(gemWireBox_);
  dv->addLayout(gwRow);
  auto* displayDock = dock("Display Modes", "display", displayBox);
  // Blender's right column: the Outliner (Dynamic Commands, or the Layers as collections) above the Properties
  // editor. MatrixGold's left panels have Blender homes instead: Quick Commands = Q favourites and the sidebar,
  // Display Modes = the header's shading buttons, Projects = the splash and File ▸ Open Recent.
  outlinerStack_ = new QStackedWidget;
  outlinerStack_->setObjectName("outlinerStack");
  outlinerStack_->addWidget(histBox);
  layerDock->setWidget(new QWidget);
  outlinerStack_->addWidget(layers_);
  projDock->setWidget(new QWidget);
  outlinerStack_->addWidget(projects_);  // MatrixGold's Projects (job bags, search): the Outliner's third display mode
  histDock->setWidget(outlinerStack_);
  for (auto* d : {histDock, propDock, quickDock, projDock, recentDock, layerDock, displayDock}) {
    docks_[d->objectName()] = d;
    d->setFeatures(QDockWidget::NoDockWidgetFeatures);  // areas: they don't float or close
    if (d == histDock || d == propDock) addDockWidget(Qt::RightDockWidgetArea, d);
    else d->hide();
  }
  histDock->setTitleBarWidget(areaHeader("outliner"));
  propDock->setTitleBarWidget(areaHeader("properties"));
  connect(library_, &GemLibrary::createAtOrigin, this, [this] { doc_->addNodeWith("gem", library_->params(), false); });
  connect(library_, &GemLibrary::placeOnMetal, this, [this] { runBuilder("gemsOnSurface", library_->params()); });
  connect(library_, &GemLibrary::placeOnCurve, this, [this] { runBuilder("gemsOnCurve", library_->params()); });
  connect(library_, &GemLibrary::applyToSelected, this, [this] {
    Node* n = doc_->node(doc_->selected());
    if (!n || !n->p.count("cut")) { setPrompt("Select a gem object first (Gem, Gems on Curve, Gems on Surface, Custom Gem…)"); return; }
    auto p = library_->params();
    if (n->type == "customGem") { p.erase("shape"); p.erase("L"); p.erase("W"); }
    doc_->setParams(doc_->selected(), p);
    refreshProperties();
  });

  buildCommands();
  ribbon_ = new Ribbon(this);  // the command registry's search and drag sources; Blender's top bar replaces it on screen
  ribbon_->build(cmds_, {});
  ribbon_->hide();
  connect(ribbon_, &Ribbon::run, this, &MainWindow::runCommand);
  buildTopBar();
  setMenuWidget(topBar_);
  buildMenus();
  buildToolbar();
  buildStatusBar();
  buildKeymap();
  applyKeyboard();
  setPrompt({});

  connect(history_, &QTreeWidget::itemSelectionChanged, this, [this] {
    if (refreshingHistory_) return;
    auto items = history_->selectedItems();
    if (items.size() == 1 && !items[0]->data(0, Qt::UserRole).toString().startsWith("group:")) {
      const QString id = items[0]->data(0, Qt::UserRole).toString();
      if (!pending_ && !doc_->editing().isEmpty() && doc_->editing() != id) doc_->acceptEdit();  // as a click in the view does
      doc_->select(id);
      return;
    }
    QStringList ids;  // ⌘ / Shift click in the list: several; a group row brings its members
    for (auto* it : items) {
      const QString d = it->data(0, Qt::UserRole).toString();
      if (d.startsWith("group:")) { for (auto& m : doc_->groupMembers(d.mid(6))) if (!ids.contains(m)) ids << m; }
      else if (!ids.contains(d)) ids << d;
    }
    if (!ids.isEmpty()) {
      const QString cur = history_->currentItem() ? history_->currentItem()->data(0, Qt::UserRole).toString() : QString();
      if (ids.contains(cur)) { ids.removeAll(cur); ids << cur; }  // the clicked row is the active one
      doc_->setSelection(ids);
    }
  });
  history_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  connect(history_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* it, int col) {
    if (refreshingHistory_) return;
    QString id = it->data(0, Qt::UserRole).toString();
    if (col == 0) if (Node* n = doc_->node(id); n && qs(n->name) != it->text(0)) doc_->renameNode(id, it->text(0));
  });
  // MatrixGold's ⋮ on each entry (and right-click): Edit, Style, Rename, Duplicate, Hide, layer, metal, Delete.
  // With several rows selected, everything but Edit / Rename applies to all of them.
  auto rowMenu = [this](QTreeWidgetItem* it, QPoint global) {
    QString id = it->data(0, Qt::UserRole).toString();
    QStringList ids = doc_->selection().contains(id) ? doc_->selection() : QStringList{id};
    QMenu m;
    m.addAction(svgIcon("adjustments"), "Edit (F5)", [=] { doc_->select(id); editSelected(); });
    m.addAction("Rename", [=] { history_->editItem(it, 0); });
    m.addAction(svgIcon("copy"), ids.size() > 1 ? QString("Duplicate %1").arg(ids.size()) : QString("Duplicate"), [=] { doc_->duplicateNodes(ids); });
    const bool shown = doc_->node(id) && doc_->node(id)->visible;
    m.addAction(svgIcon(shown ? "eye-off" : "eye"), shown ? "Hide" : "Show", [=] { doc_->setVisible(ids, !shown); });
    auto* lm = m.addMenu(svgIcon("stack-2"), "Move to layer");
    for (auto& l : doc_->layers()) lm->addAction(l.name, [=] { for (auto& x : ids) doc_->assignLayer(x, l.id); });
    if (Node* n = doc_->node(id); n && n->p.count("metal") && n->str("metal") != "cutter") {
      auto* mm = m.addMenu(svgIcon("palette"), "Metal");
      for (auto& [k, mt] : metals()) mm->addAction(qs(mt.label), [=, key = k] {
        for (auto& x : ids) if (Node* nx = doc_->node(x); nx && nx->p.count("metal") && nx->str("metal") != "cutter") doc_->setParam(x, "metal", key);
        refreshProperties();
      });
    }
    m.addSeparator();
    m.addAction(svgIcon("trash"), ids.size() > 1 ? QString("Delete %1").arg(ids.size()) : QString("Delete"), [=] { doc_->removeNodes(ids); });
    m.exec(global);
  };
  auto groupMenu = [this](const QString& g, QPoint global) {
    const QStringList members = doc_->groupMembers(g);
    bool anyShown = false;
    for (auto& m : members) if (Node* n = doc_->node(m)) anyShown |= n->visible;
    QMenu m;
    m.addAction(svgIcon("pointer"), "Select the group", this, [this, members] { doc_->setSelection(members); });
    m.addAction(svgIcon("stack-2"), "Ungroup   ⇧⌘G", this, [this, members] { doc_->ungroup(members); });
    m.addAction(svgIcon(anyShown ? "eye-off" : "eye"), anyShown ? "Hide the group" : "Show the group", this, [this, members, anyShown] { doc_->setVisible(members, !anyShown); });
    m.addAction(svgIcon("copy"), "Duplicate the group", this, [this, members] { doc_->duplicateNodes(members); });
    m.addSeparator();
    m.addAction(svgIcon("trash"), QString("Delete the group (%1)").arg(members.size()), this, [this, members] { doc_->removeNodes(members); });
    m.exec(global);
  };
  // MatrixGold: pointing at a step lights its objects up in the view
  history_->setMouseTracking(true);
  history_->viewport()->installEventFilter(this);  // leaving the list clears it
  connect(history_, &QTreeWidget::itemEntered, this, [this](QTreeWidgetItem* it) {
    const QString id = it ? it->data(0, Qt::UserRole).toString() : QString();
    const QStringList ids = id.startsWith("group:") ? doc_->groupMembers(id.mid(6)) : QStringList{id};
    for (auto* v : views_) v->setHover(ids);
  });
  connect(history_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* it) { histCollapsed_.remove(it->data(0, Qt::UserRole).toString().mid(6)); });
  connect(history_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* it) { histCollapsed_.insert(it->data(0, Qt::UserRole).toString().mid(6)); });
  connect(history_, &QTreeWidget::itemClicked, this, [this, rowMenu, groupMenu](QTreeWidgetItem* it, int col) {
    QString id = it->data(0, Qt::UserRole).toString();
    if (id.startsWith("group:")) {
      const QStringList members = doc_->groupMembers(id.mid(6));
      if (col == 1) { bool any = false; for (auto& m : members) if (Node* n = doc_->node(m)) any |= n->visible; doc_->setVisible(members, !any); }
      if (col == 2) groupMenu(id.mid(6), QCursor::pos());
      return;
    }
    if (col == 1) { if (Node* n = doc_->node(id)) doc_->setVisible(id, !n->visible); }
    if (col == 2) rowMenu(it, QCursor::pos());
  });
  connect(history_, &QTreeWidget::customContextMenuRequested, this, [this, rowMenu, groupMenu](QPoint pt) {
    auto* it = history_->itemAt(pt);
    if (!it) return;
    const QString d = it->data(0, Qt::UserRole).toString();
    if (d.startsWith("group:")) groupMenu(d.mid(6), history_->viewport()->mapToGlobal(pt));
    else rowMenu(it, history_->viewport()->mapToGlobal(pt));
  });
  // never leave the window without keyboard focus: when the focused widget disappears (panels rebuild),
  // macOS stops delivering shortcuts until the user clicks. Give focus back to the active view.
  connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
    if (now || !isActiveWindow()) return;
    QTimer::singleShot(0, this, [this] { if (!QApplication::focusWidget() && isActiveWindow() && view_) view_->setFocus(); });
  });
  connect(doc_, &Document::editChanged, this, [this] {
    if (!pending_ && view_ && view_->tool() == Viewport::Tool::Select) setPrompt({});
    // an accepted command's values become "last time's" for Shift + the command
    if (doc_->editing().isEmpty() && !lastEditing_.isEmpty())
      if (Node* n = doc_->node(lastEditing_))
        if (const BuilderDef* def = builder(n->type)) {
          std::map<std::string, Value> keep;
          for (auto& pd : def->params)
            if (pd.kind != PKind::Ref && pd.kind != PKind::RefList && n->p.count(pd.key)) keep[pd.key] = n->p.at(pd.key);
          lastParams_[n->type] = keep;
        }
    lastEditing_ = doc_->editing();
  });
  connect(history_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it, int col) { if (col == 0) { doc_->select(it->data(0, Qt::UserRole).toString()); editSelected(); } });
  connect(doc_, &Document::structureChanged, this, [this] { refreshHistory(); refreshProperties(); refreshTitle(); refreshInfo(); });
  connect(doc_, &Document::paramsChanged, this, &MainWindow::refreshTitle);
  connect(doc_, &Document::designLoaded, this, [this] { frameNext_ = true; });
  connect(doc_, &Document::layersChanged, this, [this] {
    QSignalBlocker b(layerBox_);
    QList<QPair<QString, QVariant>> items{{"Layer: auto by type", QString()}};
    for (auto& l : doc_->layers()) items.append({"Layer: " + l.name, l.id});
    syncCombo(layerBox_, items);
    layerBox_->setCurrentIndex(std::max(0, layerBox_->findData(doc_->currentLayer())));
  });
  connect(production_, &ProductionPanel::checkRequested, this, &MainWindow::productionCheck);
  connect(production_, &ProductionPanel::showPlaces, this, [this](const std::vector<V3>& fails, const std::vector<V3>& warns) {
    for (auto* v : views_) v->setMarkers(fails, warns);
  });
  connect(production_, &ProductionPanel::focusPlace, this, [this](const V3& at) {
    for (auto* v : views_) v->focusOn(at, 12);
    view_->setFocus();
  });
  connect(production_, &ProductionPanel::rulesChanged, this, [this] { for (auto* v : views_) v->setWallLimit(production_->rules().minWall); });
  for (auto* v : views_) v->setWallLimit(production_->rules().minWall);
  connect(doc_, &Document::evaluated, this, [this] {
    if (checkedFor_ && doc_->resultPtr() != checkedFor_) { checkedFor_.reset(); production_->markStale(); }
    refreshProduction();
    refreshStatus();
    refreshInfo();
    if (frameNext_ && doc_->resultMatchesNodes()) { frameNext_ = false; for (auto* v : views_) v->frameAll(); }
  });
  emit doc_->layersChanged();
  refreshHistory();
  refreshProperties();
  refreshTitle();

  // workspaces: switcher in the top bar; start where the last session left off
  workspaceBox_ = new QComboBox;
  workspaceBox_->setObjectName("workspaceBox");
  workspaceBox_->setToolTip("Workspace: views and panels arranged for a kind of work (Ctrl+PgUp / Ctrl+PgDn)");
  workspaceBox_->setMinimumContentsLength(8);
  workspaceBox_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  connect(workspaceBox_, &QComboBox::activated, this, [this](int i) {
    const QString d = workspaceBox_->itemData(i).toString();
    if (d == "act:save") newWorkspace();
    else if (d == "act:reset") resetWorkspace();
    else if (d == "act:delete") deleteWorkspace();
    else if (d.startsWith("ws:")) applyWorkspace(d.mid(3));
    refreshWorkspaceBox();
  });
  workspaceBox_->hide();  // the top bar's tabs are the workspaces (Blender)
  buildTopMenus();
  wsTabs_ = new QTabBar;
  wsTabs_->setObjectName("wsTabs");
  wsTabs_->setDrawBase(false);
  wsTabs_->setExpanding(false);
  wsTabs_->setContextMenuPolicy(Qt::CustomContextMenu);
  wsTabs_->setToolTip("Workspaces: views and panels arranged for a kind of work (Ctrl+PgUp / Ctrl+PgDn). Right-click to save, reset or delete.");
  connect(wsTabs_, &QTabBar::tabBarClicked, this, [this](int i) { if (i >= 0) applyWorkspace(wsTabs_->tabData(i).toString()); refreshWorkspaceBox(); });
  connect(wsTabs_, &QTabBar::customContextMenuRequested, this, [this](QPoint at) {
    QMenu m;
    m.addAction("Save as New Workspace…", this, [this] { newWorkspace(); refreshWorkspaceBox(); });
    m.addAction("Reset This Workspace", this, [this] { resetWorkspace(); refreshWorkspaceBox(); });
    if (QSettings().value("workspaces/user").toStringList().contains(workspace_)) m.addAction("Delete This Workspace…", this, [this] { deleteWorkspace(); refreshWorkspaceBox(); });
    m.exec(wsTabs_->mapToGlobal(at));
  });
  wsSlot_->addWidget(wsTabs_);
  // every 3D view gets Blender's header, toolbar, view name, navigation gizmo and sidebar (new ones as they're split off)
  connect(areas_, &AreaHost::areaMade, this, &MainWindow::decorateArea);
  for (ViewArea* a : areas_->areas()) decorateArea(a);
  connect(doc_, &Document::structureChanged, this, &MainWindow::refreshViewInfo);
  QString start = QSettings().value("workspaces/current", "Model").toString();
  if (!workspaceNames().contains(start)) start = "Model";
  applyWorkspace(start, false);
  applySettings();  // Settings: defaults for new parts, autosave, gem display, prices
}

// ---------------------------------------------------------------- workspaces

namespace {
const QStringList kBuiltinWorkspaces = {"Model", "Stones", "Production", "Four Views", "Render"};
constexpr int kDockStateVersion = 13;  // 13: panels saved while views could force the window past the screen are dropped  // 12: Blender layout (Outliner + Properties only)  // 11: taller Quick Commands  // 10: Display Modes two rows  // 9: wider left column  // 8: Recent Commands panel  // 7: Projects tab beside Quick Commands  // 5: Blender shell (Dynamic Commands + Properties editor; Commands list)
QString wsKey(const QString& name) { return "workspace/" + QString(name).replace('/', '-'); }
}  // namespace

QStringList MainWindow::workspaceNames() const {
  QStringList names = kBuiltinWorkspaces;
  for (const QString& n : QSettings().value("workspaces/user").toStringList()) if (!names.contains(n)) names << n;
  return names;
}

QJsonObject MainWindow::defaultLayout(const QString& ws) const {
  if (ws == "Four Views") return AreaHost::preset("four");
  if (ws == "Production") return AreaHost::preset("pair");
  return AreaHost::preset("single");
}

void MainWindow::defaultDocks(const QString& ws) {
  // Blender's Layout: the Outliner above the Properties editor on the right, the 3D view taking the rest.
  // Each workspace opens the Properties tab its work needs.
  for (auto& [id, d] : docks_) { d->setFloating(false); removeDockWidget(d); d->hide(); }
  auto D = [this](const char* id) { return docks_.at(id); };
  addDockWidget(Qt::RightDockWidgetArea, D("history"));
  splitDockWidget(D("history"), D("properties"), Qt::Vertical);
  D("history")->show();
  D("properties")->show();
  const int side = ws == "Four Views" || ws == "Production" ? 300 : std::clamp(int(width() * 0.175), 240, 320);
  resizeDocks({D("history"), D("properties")}, {240, 760}, Qt::Vertical);
  resizeDocks({D("history")}, {side}, Qt::Horizontal);
  propsEd_->setCurrent(ws == "Stones" ? "library" : ws == "Production" ? "production" : "object");
}

void MainWindow::resizeEvent(QResizeEvent* e) {
  QMainWindow::resizeEvent(e);
  // a smaller window: the right column gives way first (about 17 %, never under 240 px), so the view keeps > 70 %
  // the left column does the same at 15 % (never under 220 px, where its three tabs still read whole)
  for (auto [id, share, floor] : {std::tuple{"history", 0.175, 240}}) {
    auto it = docks_.find(id);
    if (it == docks_.end() || !it->second->isVisible() || it->second->isFloating()) continue;
    const int cap = std::max(floor, int(width() * share));
    if (it->second->width() > cap + 4) resizeDocks({it->second}, {cap}, Qt::Horizontal);
  }
}

void MainWindow::showPanel(const QString& id) {
  if (id == "layers") { auto* d = docks_.at("layers"); d->show(); d->raise(); return; }
  propsEd_->setCurrent(id);
  if (auto it = docks_.find("properties"); it != docks_.end()) { it->second->show(); it->second->raise(); }
}

bool MainWindow::defaultFolded() const {
  return prefs::startFolded();  // MatrixGold shows its command row; Settings can start it folded (⇧Ctrl+F1 toggles)
}

void MainWindow::applySettings() {
  doc_->setNewNodeDefaults({{"metal", prefs::defaultMetal().toStdString()}, {"region", prefs::defaultRegion().toStdString()}});
  doc_->enableRecovery(Document::defaultRecoveryDir(), prefs::autosaveMinutes() * 60000);
  if (gemWireBox_) gemWireBox_->setChecked(QSettings().value("display/gemsWireOverlay", false).toBool());
  if (metalTable_) refreshProduction();
  if (status_) refreshStatus();
  prefs::applyKeys(this);  // the user's shortcuts (Settings ▸ Keys)
  applyKeyboard();
}

void MainWindow::storeWorkspace() {
  if (workspace_.isEmpty() || !areas_ || workspace_ == "Render") return;  // the studio's layout is fixed
  QSettings st;
  const QString k = wsKey(workspace_);
  st.setValue(k + "/layout", QJsonDocument(areas_->save()).toJson(QJsonDocument::Compact));
  st.setValue(k + "/docks", saveState(kDockStateVersion));
  st.setValue(k + "/ribbonOpen", !ribbon_->folded());
  st.setValue(k + "/tab", ribbon_->currentTab());
}

void MainWindow::applyWorkspace(const QString& name, bool storeFirst) {
  if (storeFirst && !workspace_.isEmpty() && name != workspace_) storeWorkspace();
  if (centreStack_) centreStack_->setCurrentIndex(name == "Render" ? 1 : 0);
  if (name == "Render") {
    // the top bar stays; the studio takes the rest of the window (no Outliner / Properties beside it)
    workspace_ = name;
    for (auto& [id, d] : docks_) d->hide();
    studio_->activate(view_);
    QSettings().setValue("workspaces/current", name);
    refreshWorkspaceBox();
    return;
  }
  if (studio_) studio_->deactivate();
  workspace_ = name;
  QSettings st;
  const QString k = wsKey(name);
  const QJsonObject saved = QJsonDocument::fromJson(st.value(k + "/layout").toByteArray()).object();
  areas_->load(saved.isEmpty() ? defaultLayout(name) : saved);
  // several views share the window: their sidebars start closed (Blender's quad view), each with its ‹ tab / N
  {
    const auto all = areas_->areas();
    for (size_t i = all.size() > 1 ? 0 : 1; i < all.size(); i++)
      if (QWidget* sb = all[i]->sidebar()) {
        sb->hide();
        if (auto* h = qobject_cast<QWidget*>(sb->property("handle").value<QObject*>())) h->show();
      }
  }
  const QByteArray docks = st.value(k + "/docks").toByteArray();
  if (docks.isEmpty() || !restoreState(docks, kDockStateVersion)) defaultDocks(name);
  const QVariant open = st.value(k + "/ribbonOpen");
  ribbon_->setFolded(open.isValid() ? !open.toBool() : defaultFolded());
  const QString tabName = st.value(k + "/tab").toString();
  if (!tabName.isEmpty()) ribbon_->setCurrentTab(tabName);
  st.setValue("workspaces/current", name);
  for (auto* v : views_) v->frameAll();
  refreshWorkspaceBox();
}

void MainWindow::resetWorkspace() {
  if (workspace_ == "Render") return;
  QSettings st;
  st.remove(wsKey(workspace_));
  areas_->load(defaultLayout(workspace_));
  defaultDocks(workspace_);
  ribbon_->setFolded(defaultFolded());
  for (auto* v : views_) v->frameAll();
  statusBar()->showMessage("Workspace " + workspace_ + " reset", 3000);
}

void MainWindow::newWorkspace() {
  bool ok = false;
  const QString name = QInputDialog::getText(this, "Save Workspace", "Name for this arrangement of views and panels:", QLineEdit::Normal, {}, &ok).trimmed();
  if (!ok || name.isEmpty()) return;
  if (workspaceNames().contains(name)) { QMessageBox::information(this, "Facet", "There is already a workspace called " + name + "."); return; }
  QSettings st;
  QStringList user = st.value("workspaces/user").toStringList();
  user << name;
  st.setValue("workspaces/user", user);
  workspace_ = name;  // the current arrangement becomes the new workspace
  storeWorkspace();
  st.setValue("workspaces/current", name);
  refreshWorkspaceBox();
}

void MainWindow::deleteWorkspace() {
  if (kBuiltinWorkspaces.contains(workspace_)) return;
  if (QMessageBox::question(this, "Facet", "Delete the workspace " + workspace_ + "?") != QMessageBox::Yes) return;
  QSettings st;
  QStringList user = st.value("workspaces/user").toStringList();
  user.removeAll(workspace_);
  st.setValue("workspaces/user", user);
  st.remove(wsKey(workspace_));
  workspace_.clear();
  applyWorkspace("Model", false);
}

void MainWindow::refreshWorkspaceBox() {
  if (!workspaceBox_) return;
  QSignalBlocker block(workspaceBox_);
  workspaceBox_->clear();
  for (const QString& n : workspaceNames()) workspaceBox_->addItem(svgIcon("layout-2"), n, "ws:" + n);
  workspaceBox_->insertSeparator(workspaceBox_->count());
  workspaceBox_->addItem("Save as New Workspace…", "act:save");
  workspaceBox_->addItem("Reset This Workspace", "act:reset");
  if (!kBuiltinWorkspaces.contains(workspace_)) workspaceBox_->addItem("Delete This Workspace…", "act:delete");
  workspaceBox_->setCurrentIndex(std::max(0, workspaceBox_->findData("ws:" + workspace_)));
  if (wsTabs_) {  // the top bar's tabs mirror the list
    QSignalBlocker b(wsTabs_);
    while (wsTabs_->count()) wsTabs_->removeTab(0);
    for (const QString& n : workspaceNames()) wsTabs_->setTabData(wsTabs_->addTab(n), n);
    for (int i = 0; i < wsTabs_->count(); i++) if (wsTabs_->tabData(i).toString() == workspace_) wsTabs_->setCurrentIndex(i);
  }
}

double MainWindow::mainViewShare() const {
  double best = 0;
  for (auto* v : views_) if (v->isVisible()) best = std::max(best, double(v->width()) * v->height());
  return best / std::max(1.0, double(width()) * height());
}

void MainWindow::buildStatusBar() {
  // Rhino/Matrix-style modelling aids
  coords_ = new QLabel("x 0.000   y 0.000   z 0.000");
  coords_->setObjectName("coords");
  coords_->setTextFormat(Qt::RichText);
  coords_->setToolTip("Cursor position in millimetres");
  coords_->hide();  // only while drawing (see cursorMoved): the bar stays quiet otherwise
  statusBar()->addWidget(coords_);
  layerBox_ = new QComboBox(this);  // current layer lives in the Layers panel (★); kept for the layer list sync
  layerBox_->hide();
  // MatrixGold's status bar: layout · file · design timer, then the modelling aids as named checkboxes
  fileLabel_ = new QLabel("Untitled");
  fileLabel_->setObjectName("fileLabel");
  fileLabel_->setToolTip("The design (File ▸ Save As to name it)");
  // Blender's status bar: what the mouse does now on the left, the design's numbers on the right
  statusHints_ = new QLabel;
  statusHints_->setObjectName("statusHints");
  statusHints_->setTextFormat(Qt::RichText);
  statusHints_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // a narrow window: the hints give way to the design's numbers
  statusBar()->addWidget(statusHints_);
  refreshHints();
  topRight_->addWidget(fileLabel_);
  auto* timerBox = new QWidget;
  auto* tl = new QHBoxLayout(timerBox);
  tl->setContentsMargins(6, 0, 6, 0);
  tl->setSpacing(4);
  auto* timerLbl = new QLabel("Timer");
  timerLbl->setObjectName("statusMuted");
  auto* timePlay = new QToolButton;
  timePlay->setObjectName("timerBtn");
  timePlay->setText("Start timer");
  timePlay->setIcon(svgIcon("player-play"));
  timePlay->setToolButtonStyle(Qt::ToolButtonIconOnly);
  timePlay->setCheckable(true);
  timePlay->setToolTip("Time spent on this design: start / pause (for quoting labour)");
  auto* timeReset = new QToolButton;
  timeReset->setObjectName("timerBtn");
  timeReset->setText("Reset timer");
  timeReset->setIcon(svgIcon("rotate"));
  timeReset->setToolButtonStyle(Qt::ToolButtonIconOnly);
  timeReset->setToolTip("Reset the timer to 0");
  auto* timeLbl = new QLabel("00:00:00");
  timeLbl->setObjectName("timerText");
  auto* tick = new QTimer(this);
  tick->setInterval(1000);
  // the time is the design's own (its job's CAD labour, saved in the .facet): opening another design shows its time
  auto showTime = [this, timeLbl] {
    const int t = doc_->cadSeconds();
    timeLbl->setText(QString("%1:%2:%3").arg(t / 3600, 2, 10, QChar('0')).arg(t / 60 % 60, 2, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0')));
  };
  connect(tick, &QTimer::timeout, timeLbl, [this, showTime] { doc_->addCadSeconds(1); showTime(); });
  connect(doc_, &Document::designLoaded, timeLbl, showTime);
  connect(doc_, &Document::jobChanged, timeLbl, showTime);
  connect(timePlay, &QToolButton::toggled, tick, [tick, timePlay](bool on) { on ? tick->start() : tick->stop(); timePlay->setIcon(svgIcon(on ? "player-pause" : "player-play")); });
  connect(timeReset, &QToolButton::clicked, timeLbl, [this, showTime] { doc_->addCadSeconds(-1); showTime(); });
  tl->addWidget(timerLbl);
  tl->addWidget(timePlay);
  tl->addWidget(timeReset);
  tl->addWidget(timeLbl);
  topRight_->addWidget(timerBox);
  auto* spacer = new QWidget;
  spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  statusBar()->addWidget(spacer, 1);
  auto* aids = new QWidget;
  aids->setObjectName("aids");
  auto* al = new QHBoxLayout(aids);
  al->setContentsMargins(0, 0, 8, 0);
  al->setSpacing(12);
  auto toggle = [al](const QString& text, bool on, const QString& tip) {
    auto* b = new QCheckBox(text);
    b->setObjectName("aidCheck");
    b->setChecked(on);
    b->setToolTip(tip);
    al->addWidget(b);
    return b;
  };
  snapBtn_ = toggle("Grid Snaps", true, "Snap drawing and moving to the grid (Alt = ignore)");
  auto* snapSize = new QComboBox;
  snapSize->setObjectName("statusCombo");
  snapSize->setToolTip("Grid snap step");
  snapSize->addItems({"0.05 mm", "0.1 mm", "0.25 mm", "0.5 mm", "1 mm"});
  snapSize->setCurrentIndex(2);
  al->addWidget(snapSize);
  orthoBtn_ = toggle("Ortho", false, "Draw at 90° steps from the last point");
  osnapBtn_ = toggle("Osnaps", true, "Object snaps (the kinds are under the views)");
  gumballBtn_ = toggle("Gumball", true, "Move / rotate / scale handles on the selection");
  auto* smart = toggle("SmartTrack", false, "Alignment lines through the points you snap to: line up with them along the plane's axes");
  connect(smart, &QCheckBox::toggled, this, [this](bool on) { for (auto* v : views_) v->setSmartTrack(on); });
  auto* proj = toggle("Project", false, "Snapped points drop onto the construction plane");
  connect(proj, &QCheckBox::toggled, this, [this](bool on) { for (auto* v : views_) v->setProject(on); });
  auto* power = toggle("Dynamic Power", true, "Off: change many values without waiting; the design rebuilds once when it is on again");
  connect(power, &QCheckBox::toggled, this, [this](bool on) { doc_->setDynamicPower(on); setPrompt(on ? QString() : QString("Dynamic Power is off: the design updates when you switch it back on")); });
  {  // the aids join the object-snap kinds in the 3D view header's snapping popover
    auto* pop = new QWidget;
    pop->setObjectName("snapPopover");
    auto* pv = new QVBoxLayout(pop);
    pv->setContentsMargins(10, 8, 10, 8);
    pv->setSpacing(6);
    auto* t1 = new QLabel("Snap to");
    t1->setObjectName("popTitle");
    pv->addWidget(t1);
    snapPanel_->setParent(nullptr);
    pv->addWidget(snapPanel_);
    auto* t2 = new QLabel("Drawing aids");
    t2->setObjectName("popTitle");
    pv->addWidget(t2);
    pv->addWidget(aids);
    snapPanel_ = pop;
  }
  auto applySnap = [this, snapSize] {
    double v = snapBtn_->isChecked() ? snapSize->currentText().split(' ')[0].toDouble() : 0;
    for (auto* w : views_) w->setSnap(v);
  };
  connect(snapBtn_, &QAbstractButton::toggled, this, applySnap);
  connect(snapSize, &QComboBox::currentIndexChanged, this, applySnap);
  connect(orthoBtn_, &QAbstractButton::toggled, this, [this](bool on) { for (auto* w : views_) w->setOrtho(on); });
  connect(gumballBtn_, &QAbstractButton::toggled, this, [this](bool on) { for (auto* w : views_) w->setGumball(on); });
  connect(osnapBtn_, &QAbstractButton::toggled, this, [this](bool on) { for (auto* w : views_) w->setOsnap(on ? osnapMask_ : 0); });
  status_ = new QLabel;
  status_->setObjectName("stats");
  status_->setToolTip("Watertight: the printed metal is one closed, valid solid. That alone does not make it ready to cast or print:\nAnalyze ▸ Production Check measures walls, prongs, beads and stones against your process.");
  statusBar()->addPermanentWidget(status_);
  auto* version = new QLabel("Facet " + QApplication::applicationVersion());
  version->setObjectName("statusMuted");
  statusBar()->addPermanentWidget(version);
}

// ---------------------------------------------------------------- commands

void MainWindow::buildCommands() {
  auto add = [this](QString id, QString label, QString icon, QString tab, QString group, bool big, QString tip, std::function<void()> run, bool dialog = false) {
    if (tab != "File" && tab != "View" && tab != "Render") run = [this, id, r = std::move(run)] { noteRecent(id); r(); };  // Recent Commands
    // parametric = it makes a step you can reopen (F5): a builder, or one of the commands that run a builder with a preset
    static const QStringList viaBuilder{"scallopCutter", "microProngCutter", "azureCutter", "library"};
    const bool dyn = builder(id.toStdString()) != nullptr || viaBuilder.contains(id);
    cmds_.push_back({id, label, tip, tab, group, commandIcon(icon.toStdString()), big, std::move(run), dialog, dyn});
  };
  auto b = [this](const char* type) { return [this, type] { runBuilder(type); }; };
  auto withGem = [this](const char* type) { return [this, type] { runBuilder(type, library_->params()); }; };
  // FILE
  add("new", "New", "new", "File", "Design", true, "Start a blank design", [this] { if (confirmDiscard()) doc_->newDesign(); });
  add("open", "Open", "open", "File", "Design", true, "Open a .facet design", [this] { openFile(); }, true);
  add("save", "Save", "save", "File", "Design", true, "Save the design", [this] { saveFile(false); }, true);
  add("saveas", "Save As", "save", "File", "Design", false, "Save under a new name", [this] { saveFile(true); }, true);
  add("jobDetails", "Job Details", "jobDetails", "File", "Design", false, "Customer, designer, job number, status, finger size, tags and notes, saved with the design", [this] { editJobDetails(); }, true);
  add("newwindow", "New Window", "oneView", "File", "Design", false, "Open another design window", [] { MainWindow::newWindow(); }, true);
  // each template shows what it makes (a rendered icon of its main part)
  static const std::map<std::string, QString> tplIcon{{"solitaire", "head"}, {"halo", "halo"}, {"eternity", "eternity"}, {"pendant", "bail"},
                                                      {"necklace", "chain"}, {"tennis", "gemsOnCurve"}, {"stud", "earringPost"}, {"name", "text"},
                                                      {"cluster", "polarArray"}, {"blank", "box"}};
  for (auto& t : templates())
    add(qs("tpl_" + t.key), qs(t.label), tplIcon.count(t.key) ? tplIcon.at(t.key) : QString("templates"), "File", "Templates", false, qs(t.description), [this, k = t.key] {
      MainWindow* w = doc_->nodes().empty() && !doc_->dirty() ? this : MainWindow::newWindow();
      w->doc_->newFromTemplate(k);
    }, true);
  add("import", "Import STL / OBJ / 3MF", "import", "File", "Exchange", true, "Bring in a mesh from Blender, scans, slicers or other CAD", [this] { importMesh(); }, true);
  add("exportstl", "STL for Printing", "export", "File", "Exchange", true, "One watertight solid of all the metal (mm)", [this] { exportStl(false); }, true);
  add("exportstlgems", "STL with Stones", "export", "File", "Exchange", false, "Metal plus stones in one STL", [this] { exportStl(true); }, true);
  add("export3mf", "3MF for Printing", "export", "File", "Exchange", false, "The metal as a 3MF package (mm, named and coloured for its metal), after the production check", [this] { exportStl(false, true); }, true);
  add("export3mfgems", "3MF with Stones", "export", "File", "Exchange", false, "Metal plus one object per stone material, each named and coloured", [this] { exportStl(true, true); }, true);
  add("export3dm", "Rhino / MatrixGold (.3dm)", "export", "File", "Exchange", false, "Metal and stones as named meshes on Metal / Gems layers (mm): opens in Rhino and MatrixGold", [this] {
    if (!waitForCurrentResult("exporting")) return;
    const QString base = doc_->path().isEmpty() ? "design" : QFileInfo(doc_->path()).completeBaseName();
    const QString f = QFileDialog::getSaveFileName(this, "Export for Rhino / MatrixGold", base + ".3dm", "Rhino 3D model (*.3dm)");
    if (f.isEmpty()) return;
    QString err;
    if (!doc_->export3dm(f, true, &err)) QMessageBox::warning(this, "Facet", err);
    else statusBar()->showMessage("Exported " + f, 5000);
  }, true);
  add("exportobj", "OBJ for KeyShot / Blender", "export", "File", "Exchange", false, "Named objects per metal and stone so render materials auto-assign", [this] { exportObj(); }, true);
  add("image", "Save Image", "image", "File", "Exchange", false, "Save the active viewport as PNG", [this] { saveImage(); }, true);
  add("techreport", "Tech Report (PDF)", "techReport", "File", "Report", true, "Views, sizes, stones and weights in every alloy for the bench", [this] { techReport(); }, true);
  add("gemcsv", "Gem Report (CSV)", "gemReport", "File", "Report", false, "Stone list for ordering and setting", [this] { exportGemCsv(); }, true);
  add("undo", "Undo", "undo", "File", "Edit", false, "Undo (⌘Z)", [this] { doc_->undo(); });
  add("redo", "Redo", "redo", "File", "Edit", false, "Redo (⇧⌘Z)", [this] { doc_->redo(); });
  add("duplicate", "Duplicate", "duplicate", "File", "Edit", false, "Copy the selected object with all its settings (⌘D)", [this] { if (!doc_->selection().isEmpty()) doc_->duplicateNodes(doc_->selection()); else setPrompt("Select an object to duplicate"); });
  // GEMS
  add("library", "Gem Library", "library", "Gems", "Gem", true, "Choose cut style and shape visually, set sizes and proportions", [this] { showPanel("library"); });
  add("gem", "Gem", "gem", "Gems", "Gem", true, "A stone at the origin using the Gem Library settings: move it with the gumball", [this] { doc_->addNodeWith("gem", library_->params(), false); });
  add("customGem", "Custom Gem", "customGem", "Gems", "Gem", false, "A gem with exactly the outline of any closed curve", b("customGem"));
  add("gemsOnCurve", "Gems on Curve", "gemsOnCurve", "Gems", "Placement", true, "Stones along any curve: lines, eternity, taper", withGem("gemsOnCurve"));
  add("gemsOnSurface", "Gems on Surface", "gemsOnSurface", "Gems", "Placement", true, "Click on metal to drop stones exactly where you want", withGem("gemsOnSurface"));
  add("gemsBetweenCurves", "Between 2 Curves", "gemsBetweenCurves", "Gems", "Placement", false, "Stones sized to fill the gap between two curves", b("gemsBetweenCurves"));
  add("gemOnRail", "Gem on Ring Rail", "gemOnRail", "Gems", "Placement", false, "A centre stone above 12 o'clock on a ring rail", b("gemOnRail"));
  add("halo", "Halo", "halo", "Gems", "Pavé", true, "Small stones, metal and prongs around any centre shape", b("halo"));
  add("autoPave", "Auto Pavé", "autoPave", "Gems", "Pavé", false, "Fill a region of any surface with packed stones", withGem("autoPave"));
  auto gemNodes = [this](const QStringList& from) { QStringList g; for (auto& id : from) if (Node* n = doc_->node(id); n && n->p.count("shape") && n->p.count("L") && n->p.count("cut")) g << id; return g; };
  add("gemOverride", "Gem Override", "library", "Gems", "Gem", false, "Change size, shape, cut or stone of many stones at once (selects every stone set when fewer than two are selected)", [this, gemNodes] {
    cancelCommand();
    if (gemNodes(doc_->selection()).size() < 2) {
      QStringList all;
      for (auto& n : doc_->nodes()) all << qs(n.id);
      doc_->setSelection(gemNodes(all));
    }
    if (gemNodes(doc_->selection()).size() < 2) { setPrompt("Gem Override needs two or more stone sets in the design"); return; }
    showPanel("object");
    setPrompt("Gem Override: the fields at the top of Properties change every selected stone set");
  });
  add("gemFromScan", "Scanned Gem", "gemFromScan", "Gems", "Gem", false, "Pick a scanned stone (Import an STL / OBJ first): a real gem with its outline and proportions", b("gemFromScan"));
  add("orientToGem", "Orient to Gem", "orientToGem", "Gems", "Gem", false, "Select an object (a head, a cutter, a bezel made at the origin), then Shift-click a stone set: it sits on every stone", [this, gemNodes] {
    cancelCommand();
    const QString gem = doc_->selected();
    QStringList objs = doc_->selection();
    objs.removeAll(gem);
    const Part* gp = nullptr;
    for (auto& p : doc_->result().parts) if (qs(p.nodeId) == gem && p.role == Part::Gem && !p.frames.empty()) gp = &p;
    if (objs.isEmpty() || !gp) { setPrompt("Orient to Gem: select the object first, then Shift-click the stones it should sit on"); return; }
    std::vector<Frame> frames = gp->frames;
    // each object goes onto the first stone; copies go onto the others (all one undo step each)
    QStringList placed;
    for (size_t k = 0; k < frames.size(); k++) {
      QStringList ids = k == 0 ? objs : doc_->duplicateNodes(objs);
      for (auto& id : ids)
        if (Node* n = doc_->node(id)) {
          double sc; bool ident;
          nodeXform(*n, sc, ident);
          doc_->setParams(id, {{"_xf", xformString(frames[k])}, {"_s", sc}});
        }
      placed << ids;
    }
    doc_->setSelection(placed);
    setPrompt(QString("Placed on %1 stone(s)").arg(frames.size()));
  });
  add("proxyGem", "Proxy Gem", "gem", "Gems", "Gem", false, "Select stone sets, the base one last: the others follow its shape, size and cut", [this, gemNodes] {
    cancelCommand();
    const QStringList g = gemNodes(doc_->selection());
    if (g.size() < 2 || !g.contains(doc_->selected())) { setPrompt("Proxy Gem: Shift-click the stone sets to link, the base one last (it is the one they follow)"); return; }
    doc_->makeProxies(doc_->selected(), g);
    setPrompt(QString("%1 stone set(s) now follow <b>%2</b>: change it and they change too").arg(g.size() - 1).arg(qs(doc_->node(doc_->selected())->name)));
  });
  add("gemSprings", "Gem Springs", "gemsOnSurface", "Gems", "Pavé", false, "Stones placed by hand push apart to an even gap (the Production Check's stone spacing)", [this] {
    cancelCommand();
    Node* n = doc_->node(doc_->selected());
    if (!n || n->type != "gemsOnSurface") { setPrompt("Gem Springs: select a Gems on Surface group first"); return; }
    std::vector<V3> pts, normals;
    for (const QString& t : qs(n->str("points")).split(';', Qt::SkipEmptyParts)) {
      const QStringList c = t.simplified().split(' ');
      if (c.size() < 6) continue;
      pts.push_back({c[0].toDouble(), c[1].toDouble(), c[2].toDouble()});
      normals.push_back(norm(V3{c[3].toDouble(), c[4].toDouble(), c[5].toDouble()}));
    }
    if (pts.size() < 2) { setPrompt("Gem Springs needs two or more stones"); return; }
    const double gap = production_ ? production_->rules().minStoneGap : 0.15;
    const double dia = std::max(n->num("L"), n->num("W"));
    const int left = facet::bu::springApart(pts, normals, dia + gap, 80);
    QStringList out;
    for (size_t i = 0; i < pts.size(); i++)
      out << QString("%1 %2 %3 %4 %5 %6").arg(pts[i].x, 0, 'g', 9).arg(pts[i].y, 0, 'g', 9).arg(pts[i].z, 0, 'g', 9).arg(normals[i].x, 0, 'g', 9).arg(normals[i].y, 0, 'g', 9).arg(normals[i].z, 0, 'g', 9);
    doc_->setParam(qs(n->id), "points", out.join("; ").toStdString());
    setPrompt(left ? QString("Gem Springs: %1 pair(s) still too close: there isn't room for all the stones").arg(left)
                   : QString("Gem Springs: every stone at least %1 mm from its neighbours").arg(gap, 0, 'f', 2));
  });
  add("gemOffsetCurve", "Gem Offset Curve", "gemOffsetCurve", "Gems", "Pavé", false, "A curve following a girdle at a distance", b("gemOffsetCurve"));
  // SETTINGS
  add("head", "Head", "head", "Settings", "Heads", true, "Prong head on any stone: prongs, basket, rails", b("head"));
  add("prongPlacer", "Prong Placer", "prongPlacer", "Settings", "Prongs", true, "Shared or 2/4/6 prongs for lines and groups of stones", b("prongPlacer"));
  add("prongsOnSurface", "Prongs on Surface", "prongsOnSurface", "Settings", "Prongs", false, "Click on metal to place individual prongs", [this] {
    cancelCommand();
    pending_ = Pending{"prongsOnSurface"};
    setToolAll(Viewport::Tool::PlaceProngs);
    setPrompt("Click on the metal wherever you want a prong. Each click adds one");
  });
  add("paveBeads", "Pavé Prongs", "paveBeads", "Settings", "Prongs", false, "A bead in every gap between pavé stones", b("paveBeads"));
  add("underBezel", "Under Bezel", "underBezel", "Settings", "Bezels", false, "A tapered collar under the girdle following the pavilion: the stone sits on it", b("underBezel"));
  add("galleryRail", "Gallery Rail", "galleryRail", "Settings", "Heads", false, "Wire rails following the stone's outline under the girdle", b("galleryRail"));
  add("bezel", "Bezel", "bezel", "Settings", "Bezels", true, "Bezel cup for any shape", b("bezel"));
  add("pearlCup", "Pearl Cup", "pearlCup", "Settings", "Pearls", true, "Cup and peg for pearls (optional post)", b("pearlCup"));
  // PAVÉ
  // RING
  add("bangleRail", "Bangle Rail", "bangleRail", "Tools", "Ring Rails", false, "Wrist sizes XS–XL (or your own): the inner oval of a bangle", b("bangleRail"));
  add("ringRail", "Ring Rail", "ringRail", "Tools", "Ring Rails", true, "Finger size in 12 regional systems", b("ringRail"));
  add("outsideRingRail", "Outside Rail", "outsideRail", "Tools", "Ring Rails", false, "Outer rail with top/side/bottom thickness", b("outsideRingRail"));
  add("matchingBand", "Matching Band", "matchingBand", "Tools", "Shank", false, "Pick the ring rail and the engagement ring's parts: a band beside it, cut around its head", b("matchingBand"));
  add("shank", "Shank", "shank", "Tools", "Shank", true, "A whole shank on a ring rail: plain, cathedral, split or bypass, with top and bottom sizes", b("shank"));
  add("ringFromCurve", "Ring from Curve", "ringFromCurve", "Tools", "Shank", true, "Turn any closed curve into a ring band", b("ringFromCurve"));
  add("profilePlacer", "Profile Placer", "profilePlacer", "Tools", "Shank", false, "Cross-section at a point on a curve", b("profilePlacer"));
  add("sweep1", "Sweep 1", "sweep1", "Surface", "Sweep", false, "Sweep profiles along a curve", b("sweep1"));
  add("sweep2", "Sweep 2", "sweep2", "Surface", "Sweep", false, "Pick two rails: the profile spans the gap between them, so the width follows both curves", b("sweep2"));
  add("signet", "Signet Ring", "ringRail", "Tools", "Shank", false, "Flat-top signet / award ring", b("signet"));
  add("scoop", "Scoop", "scoop", "Tools", "Shank", true, "Hollow out the inside to save metal", b("scoop"));
  // CURVES
  add("drawnCurve", "Curve", "drawnCurve", "Curve", "Draw", true, "Click points for a smooth curve", [this] { startDraw(Viewport::Tool::Curve, "drawnCurve", "Click points for a smooth curve (or type x,y Enter for each): click the first point again to close"); });
  add("polyline", "Polyline", "polyline", "Curve", "Draw", false, "Click points for straight segments", [this] { startDraw(Viewport::Tool::Polyline, "drawnCurve", "Click points for a polyline: click the first point again to close"); });
  add("line", "Line", "line", "Curve", "Draw", false, "Two clicks", [this] { startDraw(Viewport::Tool::Line, "line", "Click the start, then the end  ·  or type 0,0 Enter, then a length (12 Enter) or a point (@12,0 Enter)"); });
  add("circle", "Circle", "circle", "Curve", "Draw", true, "Centre, then radius", b("circle"));
  add("arc", "Arc", "arc", "Curve", "Draw", false, "Centre, start, end", b("arc"));
  add("ellipse", "Ellipse", "ellipse", "Curve", "Draw", false, "Centre, then a corner", b("ellipse"));
  add("rectangle", "Rectangle", "rectangle", "Curve", "Draw", false, "Corner to corner", b("rectangle"));
  add("polygon", "Polygon", "polygon", "Curve", "Draw", false, "Centre, then a corner", b("polygon"));
  add("filletCorners", "Fillet Corners", "filletCorners", "Curve", "Edit", false, "Round every sharp corner of a curve to a radius", b("filletCorners"));
  add("blendCurves", "Blend Curves", "blendCurves", "Curve", "Edit", false, "A smooth curve joining the ends of two curves", b("blendCurves"));
  add("curveFrom2Views", "Curve from 2 Views", "curveFrom2Views", "Curve", "Edit", false, "A 3D curve from one drawn in Top and one drawn in Front", b("curveFrom2Views"));
  add("projectCurve", "Project", "projectCurve", "Curve", "Edit", false, "Drop a curve onto the metal's surface", b("projectCurve"));
  add("changeSeam", "Change Seam", "changeSeam", "Curve", "Edit", false, "Move where a closed curve starts", b("changeSeam"));
  add("rebuildCurve", "Rebuild", "rebuildCurve", "Curve", "Edit", false, "Even, smooth points (clean up a hand-drawn or imported curve)", b("rebuildCurve"));
  add("flipCurve", "Flip", "flipCurve", "Curve", "Edit", false, "Reverse a curve's direction", b("flipCurve"));
  add("offsetCurve", "Offset", "offsetCurve", "Curve", "Edit", true, "Parallel copy of a closed curve", b("offsetCurve"));
  add("curveOnObject", "Curve on Object", "curveOnObject", "Curve", "Edit", false, "Project a curve onto a surface", b("curveOnObject"));
  // SOLIDS
  add("extrude", "Extrude", "extrude", "Surface", "From Curves", true, "Closed curve → plate; open → wall", b("extrude"));
  add("revolve", "Revolve", "revolve", "Surface", "From Curves", false, "Spin a profile around an axis", b("revolve"));
  add("loft", "Loft", "loft", "Surface", "From Curves", false, "Solid through several closed curves", b("loft"));
  add("pipe", "Pipe", "pipe", "Solid", "Along Curves", false, "Round wire along a curve", b("pipe"));
  add("sphere", "Sphere", "sphere", "Solid", "Primitives", false, "Beads and balls", b("sphere"));
  add("box", "Box", "box", "Solid", "Primitives", false, "Bars and plates", b("box"));
  add("cylinder", "Cylinder", "cylinder", "Solid", "Primitives", false, "Posts, tubes, cones", b("cylinder"));
  add("torus", "Torus", "torus", "Solid", "Primitives", false, "Round-wire rings", b("torus"));
  add("text", "Text", "text", "Tools", "Text", true, "Solid letters in any installed font", b("text"));
  add("textOnCurve", "Text on Curve", "textOnCurve", "Tools", "Text", false, "Letters that follow a curve: names around a pendant, inscriptions along a band", b("textOnCurve"));
  add("milgrain", "Milgrain", "milgrain", "Solid", "Along Curves", false, "Tiny beads along a curve", b("milgrain"));
  add("rope", "Rope", "rope", "Solid", "Along Curves", false, "Twisted strands along a curve", b("rope"));
  add("objectsOnCurve", "Objects on Curve", "objectsOnCurve", "Solid", "Along Curves", false, "Copies of an object along a curve", b("objectsOnCurve"));
  add("union", "Union", "union", "Solid", "Boolean", true, "Join solids", [this] { runBuilder("boolean", {{"op", std::string("union")}}); });
  add("difference", "Difference", "difference", "Solid", "Boolean", false, "Cut solids away", [this] { runBuilder("boolean", {{"op", std::string("difference")}}); });
  add("intersection", "Intersection", "intersection", "Solid", "Boolean", false, "Keep the overlap", [this] { runBuilder("boolean", {{"op", std::string("intersection")}}); });
  // TRANSFORM
  add("transform", "Move / Rotate / Scale", "transform", "Transform", "Position", true, "Exact numeric move/rotate/scale as its own history step", b("transform"));
  add("resetxf", "Reset Gumball", "resetxf", "Transform", "Position", false, "Clear the selected object's move/rotate/scale", [this] { if (!doc_->selected().isEmpty()) { doc_->setParams(doc_->selected(), {{"_xf", std::string()}, {"_s", 1.0}}); refreshProperties(); } });
  add("mirror", "Mirror", "mirror", "Transform", "Copies", true, "Mirror image (earring pairs)", b("mirror"));
  add("polarArray", "Polar Array", "polarArray", "Transform", "Copies", false, "Copies around an axis", b("polarArray"));
  add("linearArray", "Linear Array", "linearArray", "Transform", "Copies", false, "Copies in a line", b("linearArray"));
  add("bend", "Bend", "bend", "Transform", "Deform", true, "Bend a flat piece into an arc", b("bend"));
  add("twist", "Twist", "twist", "Transform", "Deform", false, "Twist around Z", b("twist"));
  add("taper", "Taper", "taper", "Transform", "Deform", false, "Scale from bottom to top", b("taper"));
  add("flowCurve", "Flow along Curve", "flowCurve", "Transform", "Deform", false, "Bend a piece to follow a curve", b("flowCurve"));
  // FINDINGS
  add("bail", "Bail", "bail", "Settings", "Bails", true, "Bail on top of a pendant", b("bail"));
  add("jumpRing", "Jump Ring", "jumpRing", "Tools", "Findings", false, "Round or oval jump ring", b("jumpRing"));
  add("earringPost", "Earring Post", "earringPost", "Tools", "Findings", true, "Post behind a stone or part", b("earringPost"));
  add("chain", "Chain", "chain", "Tools", "Findings", true, "Cable, rolo or box chain along a curve", b("chain"));
  // CUTTERS
  add("scallopCutter", "Scallop Cutter", "paveCutter", "Cutters", "Pavé", false, "Pick a row of stones: a U under each one through the band's sides (then Boolean ▸ Difference)", [this] { runBuilder("paveCutter", {{"style", std::string("scallop")}}); });
  add("microProngCutter", "Micro-prong Cutter", "paveCutter", "Cutters", "Pavé", false, "Pick a row of stones: clears the metal around them and leaves a small prong where they meet", [this] { runBuilder("paveCutter", {{"style", std::string("microprong")}}); });
  add("azureCutter", "Azure / Honeycomb", "paveCutter", "Cutters", "Pavé", false, "Pick stones: round (azure) or hexagonal (honeycomb) light holes from the back", [this] { runBuilder("paveCutter", {{"style", std::string("azure")}}); });
  add("gemCutter", "Gem Cutter", "gemCutter", "Cutters", "Seats", true, "Seat cutters for stones (red tools)", b("gemCutter"));
  add("channelCutter", "Channel Cutter", "channelCutter", "Cutters", "Seats", false, "Channel along a line of stones", b("channelCutter"));
  // ANALYZE
  add("measure", "Distance", "measure", "Analyze", "Measure", true, "Click two points (snaps work)", [this] { cancelCommand(); setToolAll(Viewport::Tool::Measure); setPrompt("Click the first point, then the second"); });
  add("cone", "Cone", "cone", "Solid", "Primitives", false, "A cone (a cylinder whose top closes to a point)", [this] { runBuilder("cylinder", {{"d1", 8.0}, {"d2", 0.0}, {"h", 10.0}}); });
  add("objectsOnSurface", "Object on Surface", "objectsOnSurface", "Solid", "Along Curves", false, "Select the object (made at the origin, standing up), then click on the metal where copies go", [this] {
    cancelCommand();
    const QString obj = doc_->selected();
    if (obj.isEmpty()) { setPrompt("Object on Surface: select the object to place first (make it at the origin, standing up Z)"); return; }
    pending_ = Pending{"objectsOnSurface", {{"object", obj.toStdString()}}};
    setToolAll(Viewport::Tool::PlaceProngs);
    setPrompt("Object on Surface: click on the metal wherever a copy goes, Enter when done");
  });
  add("pushPull", "Pull / Push", "pushPull", "Transform", "Deform", false, "Select a solid, then click spots on it: each pulls out (or pushes in) smoothly; Amount and Radius in Properties", [this] {
    cancelCommand();
    const QString obj = doc_->selected();
    if (obj.isEmpty()) { setPrompt("Pull / Push: select the solid to shape first"); return; }
    pending_ = Pending{"pushPull", {{"input", obj.toStdString()}}};
    setToolAll(Viewport::Tool::PlaceProngs);
    setPrompt("Pull / Push: click on the solid where it pulls out, Enter when done (a negative Amount pushes in)");
  });
  add("smartFlow", "Smart Flow", "smartFlow", "Transform", "Deform", false, "Select the flat design, Shift-select the surface it goes on, then click where: it hugs the curve (Auto Base: its own footprint)", [this] {
    cancelCommand();
    const QStringList sel = doc_->selection();
    if (sel.size() < 2) { setPrompt("Smart Flow: select the flat design, then Shift-select the surface it goes on"); return; }
    pending_ = Pending{"smartFlow", {{"input", sel.first().toStdString()}, {"target", sel.last().toStdString()}}};
    setToolAll(Viewport::Tool::PlaceProngs);
    setPrompt("Smart Flow: click on the surface where the design goes");
  });
  add("shear", "Shear", "shear", "Transform", "Deform", false, "Slant a solid: the top moves sideways, the bottom stays", b("shear"));
  add("centerObjects", "Center Objects", "centerObjects", "Transform", "Position", false, "Move the selection so its middle sits on the world centre (0, 0, 0)", [this] {
    const QStringList sel = doc_->selection();
    if (sel.isEmpty()) { setPrompt("Center Objects: select something first"); return; }
    V3 lo, hi;
    if (!view_ || !view_->boundsOf(sel, lo, hi)) return;
    const V3 c = (lo + hi) * 0.5;
    for (auto& id : sel)
      if (Node* n = doc_->node(id)) {
        double sc; bool ident;
        Frame f = nodeXform(*n, sc, ident);
        f.o = f.o - c;
        doc_->setParams(id, {{"_xf", xformString(f)}, {"_s", sc}});
      }
    setPrompt(QString("Centred: moved %1, %2, %3 mm").arg(-c.x, 0, 'f', 3).arg(-c.y, 0, 'f', 3).arg(-c.z, 0, 'f', 3));
  });
  add("mirrorCutter", "Mirror Cutter", "mirrorCutter", "Cutters", "Split", false, "Cut a solid at a plane and mirror the kept half: perfectly symmetric", b("mirrorCutter"));
  add("cutToRail", "Cut to Ring Rail", "cutToRail", "Cutters", "Split", false, "Cut away whatever pokes into the finger hole (optional comfort fit)", b("cutToRail"));
  add("ringResizer", "Ring Resizer", "ringResizer", "Tools", "Ring Rails", false, "Change the finger size of the whole ring: every ring rail, and everything built on it, follows", [this] {
    QStringList rails;
    for (auto& n : doc_->nodes()) if (n.type == "ringRail") rails << qs(n.id);
    if (rails.isEmpty()) { setPrompt("Ring Resizer: this design has no ring rail"); return; }
    Node* r0 = doc_->node(rails.first());
    const SizeSystem& sys = sizeSystem(r0->str("region"));
    bool ok = false;
    const double size = QInputDialog::getDouble(this, "Ring Resizer", QString("New finger size (%1):").arg(qs(sys.label)), r0->num("size"), sys.min, sys.max, 2, &ok);
    if (!ok) return;
    doc_->setParamOn(rails, "size", size);
    setPrompt(QString("Resized to %1 %2: the ring rebuilt around the new size").arg(qs(sys.label)).arg(size));
  });
  add("gemMap", "Gem Map", "gemMap", "Gems", "Report", false, "A page for the setter: every stone keyed by size on a top and a front view, with the key (PDF; also in the Tech Report)", [this] { gemMapPdf(); }, true);
  add("eternity", "Eternity", "eternity", "Tools", "Ring Rails", true, "A whole eternity ring in one go: finger size, stone, full / ¾ / half coverage, shared prong, channel or U-cut", [this] {
    QDialog dlg(this);
    dlg.setWindowTitle("Eternity");
    dlg.setObjectName("eternityDialog");
    auto* form = new QFormLayout(&dlg);
    QSettings st;
    auto* region = new QComboBox;
    for (auto& [k, sys] : sizeSystems()) region->addItem(qs(sys.label), qs(k));
    region->setCurrentIndex(std::max(0, region->findData(st.value("eternity/region", "us"))));
    auto* size = new QDoubleSpinBox;
    size->setDecimals(2);
    size->setSingleStep(0.25);
    auto syncRange = [region, size] { const SizeSystem& sys = sizeSystem(region->currentData().toString().toStdString()); size->setRange(sys.min, sys.max); size->setSingleStep(sys.step); };
    syncRange();
    size->setValue(st.value("eternity/size", 6.5).toDouble());
    connect(region, &QComboBox::currentIndexChanged, &dlg, syncRange);
    auto* shape = new QComboBox;
    for (auto& [k, gs] : gemShapes()) shape->addItem(qs(gs.label), qs(k));
    shape->setCurrentIndex(std::max(0, shape->findData(st.value("eternity/shape", "round"))));
    auto* stone = new QDoubleSpinBox;
    stone->setRange(1.0, 8.0);
    stone->setDecimals(2);
    stone->setSingleStep(0.1);
    stone->setSuffix(" mm");
    stone->setValue(st.value("eternity/stone", 2.2).toDouble());
    auto* coverage = new QComboBox;
    coverage->addItem("Full (all the way round)", "full");
    coverage->addItem("Three-quarter", "threeQuarter");
    coverage->addItem("Half (the top)", "half");
    auto* setting = new QComboBox;
    setting->addItem("Shared prong", "shared");
    setting->addItem("Channel", "channel");
    setting->addItem("U-cut (scallop + shared prongs)", "ucut");
    auto* metalBox = new QComboBox;
    for (auto& [k, mt] : metals()) if (k != "wax") metalBox->addItem(qs(mt.label), qs(k));
    metalBox->setCurrentIndex(std::max(0, metalBox->findData(st.value("eternity/metal", "au18w"))));
    form->addRow("Size system", region);
    form->addRow("Finger size", size);
    form->addRow("Stone shape", shape);
    form->addRow("Stone size", stone);
    form->addRow("Coverage", coverage);
    form->addRow("Setting", setting);
    form->addRow("Metal", metalBox);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(bb);
    if (dlg.exec() != QDialog::Accepted) return;
    EternitySpec e;
    e.region = region->currentData().toString();
    e.size = size->value();
    e.shape = shape->currentData().toString();
    e.stone = stone->value();
    e.coverage = coverage->currentData().toString();
    e.setting = setting->currentData().toString();
    e.metal = metalBox->currentData().toString();
    for (auto [k, v] : std::vector<std::pair<const char*, QVariant>>{{"region", e.region}, {"size", e.size}, {"shape", e.shape}, {"stone", e.stone}, {"metal", e.metal}}) st.setValue(QString("eternity/") + k, v);
    const QStringList ids = addEternity(e);
    setPrompt(QString("Eternity: %1 steps, all live (select one and F5 to change it)").arg(ids.size()));
  }, true);
  // MatrixGold's Mesh category and the Manufacturing tools
  add("meshRepair", "Mesh Repair", "meshRepair", "Mesh", "Repair", true, "Pick an imported mesh or scan: welded, broken faces removed, winding fixed, holes closed", b("meshRepair"));
  add("meshReduce", "Reduce Mesh", "meshReduce", "Mesh", "Repair", true, "Pick a solid: fewer triangles within a tolerance (smaller files)", b("meshReduce"));
  add("meshSmooth", "Smooth / Subdivide", "meshSmooth", "Mesh", "Repair", true, "Pick a solid: facets become a smooth surface, sharp edges kept (Blender's Subdivision Surface)", b("meshSmooth"));
  add("meshCheck", "Check Mesh", "meshCheck", "Mesh", "Repair", true, "Is the selected mesh (or everything) a closed solid? Holes, open edges, pieces", [this] {
    const QStringList sel = doc_->selection();
    QStringList lines;
    for (auto& p : doc_->result().parts) {
      if (p.role != Part::Metal || (!sel.isEmpty() && !sel.contains(qs(p.nodeId)))) continue;
      std::map<std::pair<uint32_t, uint32_t>, int> uses;
      for (size_t t = 0; t + 2 < p.mesh.tri.size(); t += 3)
        for (int k = 0; k < 3; k++) { uint32_t a = p.mesh.tri[t + k], c = p.mesh.tri[t + (k + 1) % 3]; uses[{std::min(a, c), std::max(a, c)}]++; }
      int open = 0, over = 0;
      for (auto& [e, u] : uses) { open += u == 1; over += u > 2; }
      Node* n = doc_->node(qs(p.nodeId));
      lines << QString("<b>%1</b>: %2 triangles, %3").arg(n ? qs(n->name).toHtmlEscaped() : qs(p.nodeId)).arg(p.mesh.tris())
                   .arg(open || over ? QString("<span style='color:#ff8a7a'>%1 open edge(s), %2 over-shared</span> → Mesh Repair").arg(open).arg(over) : QString("closed solid ✓"));
    }
    setPrompt(lines.isEmpty() ? QString("Check Mesh: no metal to check") : lines.join("  ·  "));
  });
  add("sprue", "Sprue", "sprue", "Tools", "Manufacturing", false, "Click on the metal where each casting sprue goes, Enter when done", [this] {
    cancelCommand();
    pending_ = Pending{"sprue"};
    setToolAll(Viewport::Tool::PlaceProngs);
    setPrompt("Sprue: click on the metal where each sprue goes, Enter when done");
  });
  add("ringSupport", "Ring Rail Support", "ringSupport", "Tools", "Manufacturing", false, "Pick the ring rail: spokes across the finger hole that keep a printed ring round", b("ringSupport"));
  // MatrixGold's Dimension category: values that stay in the design and update with it
  add("dimLinear", "Linear", "dimLinear", "Dimension", "Dimension", true, "Click two points, then where the dimension line goes", [this] { startDraw(Viewport::Tool::DimLinear, "dimension", "Linear dimension: click the two points, then where the line goes"); });
  add("dimAngle", "Angle", "dimAngle", "Dimension", "Dimension", true, "Click a point, the corner, then a point on the other side", [this] { startDraw(Viewport::Tool::DimAngle, "dimension", "Angle dimension: a point, the corner, then a point on the other side"); });
  add("dimRadius", "Radius", "dimRadius", "Dimension", "Dimension", true, "Pick a circle or arc: its radius, updating with it", [this] { runBuilder("dimension", {{"kind", std::string("radius")}}); });
  add("dimDiameter", "Diameter", "dimDiameter", "Dimension", "Dimension", true, "Pick a circle: its diameter, updating with it", [this] { runBuilder("dimension", {{"kind", std::string("diameter")}}); });
  add("dimText", "Text Note", "dimText", "Dimension", "Notes", true, "Click where, then type the note", [this] { startDraw(Viewport::Tool::DimText, "dimension", "Text note: click where it goes"); });
  add("angle", "Angle", "angle", "Analyze", "Measure", false, "Click a point, the corner, then a point on the other side", [this] {
    cancelCommand(); setToolAll(Viewport::Tool::Angle); setPrompt("Angle: click a point, then the corner, then a point on the other side");
  });
  add("length", "Length", "length", "Analyze", "Measure", false, "Length of the selected curves", [this] {
    double total = 0;
    int n = 0;
    for (auto& id : doc_->selection()) if (auto it = doc_->result().curveLength.find(id.toStdString()); it != doc_->result().curveLength.end()) { total += it->second; n++; }
    setPrompt(n ? QString("Length <b>%1 mm</b>  ·  %2 curve(s)").arg(total, 0, 'f', 3).arg(n) : QString("Length: select one or more curves first"));
  });
  add("areaVolume", "Area & Volume", "areaVolume", "Analyze", "Measure", false, "Surface area and volume of the selected metal (or all of it)", [this] {
    const QStringList sel = doc_->selection();
    double area = 0, vol = 0;
    int parts = 0;
    for (auto& p : doc_->result().parts) {
      if (p.role != Part::Metal || (!sel.isEmpty() && !sel.contains(qs(p.nodeId)))) continue;
      const auto& m = p.mesh;
      for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
        const V3 a{m.pos[m.tri[t] * 3], m.pos[m.tri[t] * 3 + 1], m.pos[m.tri[t] * 3 + 2]}, b{m.pos[m.tri[t + 1] * 3], m.pos[m.tri[t + 1] * 3 + 1], m.pos[m.tri[t + 1] * 3 + 2]},
                 c{m.pos[m.tri[t + 2] * 3], m.pos[m.tri[t + 2] * 3 + 1], m.pos[m.tri[t + 2] * 3 + 2]};
        area += len(cross(b - a, c - a)) / 2;
        vol += dot(a, cross(b, c)) / 6;  // signed tetrahedra from the origin: exact for a closed solid
      }
      parts++;
    }
    setPrompt(parts ? QString("Area <b>%1 mm²</b>   ·   Volume <b>%2 mm³</b>   ·   %3 %4").arg(area, 0, 'f', 2).arg(std::fabs(vol), 0, 'f', 2).arg(parts).arg(sel.isEmpty() ? "metal part(s), whole design" : "selected part(s)")
                    : QString("Area & Volume: there is no metal to measure"));
  });
  add("thickness", "Thickness", "thickness", "Analyze", "Measure", true, "Click any metal to read its wall thickness", [this] { cancelCommand(); setToolAll(Viewport::Tool::Thickness); setPrompt("Click on the metal to read its thickness"); });
  add("thicknessMap", "Thickness Map", "thicknessMap", "Analyze", "Measure", true, "Colour the whole piece by wall thickness against Production Check's minimum wall (again to turn off)", [this] {
    const bool on = !(view_ && view_->thicknessMap());
    const double minWall = production_ ? production_->rules().minWall : 0.8;
    for (auto* v : views_) v->setThicknessMap(on, minWall);
    setPrompt(on ? QString("Thickness Map: red is thinner than %1 mm (Production Check ▸ minimum wall). Thickness Map again turns it off.").arg(minWall, 0, 'f', 2) : QString("Thickness Map off"));
  });
  add("prodcheck", "Production Check", "production", "Analyze", "Check", true,
      "Walls, prongs, beads and stones against the limits for your casting or printing process", [this] { productionCheck(); }, true);
  add("clash", "Clash Check", "clash", "Analyze", "Check", true, "Stones touching metal or each other", [this] { clashCheck(); }, true);
  add("an_report", "Tech Report", "techReport", "Analyze", "Reports", true, "PDF for the bench and the client", [this] { techReport(); }, true);
  add("an_gems", "Gem Report", "gemReport", "Analyze", "Reports", false, "Show the stone list", [this] { showPanel("gemreport"); });
  add("an_metal", "Metal Weights", "metalWeights", "Analyze", "Reports", false, "Weight in every alloy", [this] { showPanel("metalweights"); });
  // VIEW
  add("render", "Render", "render", "Render", "Render", true, "Photo-real picture from this view: polished metal, diamond fire (F12)", [this] { openRender()->start(); }, true);
  add("v_material", "Material Preview", "material", "View", "Display", true, "Polished metal and stones (Blender's Material Preview)", [this] { for (auto* v : views_) v->setShading(Viewport::Shading::Material); });
  add("v_studio", "Rendered", "studio", "View", "Display", false, "The real render, live in the view", [this] { for (auto* v : views_) v->setShading(Viewport::Shading::Studio); });
  add("v_clay", "Solid", "clay", "View", "Display", false, "Matte, to judge the form (Blender's Solid)", [this] { for (auto* v : views_) v->setShading(Viewport::Shading::Clay); });
  add("v_ghosted", "X-Ray", "ghosted", "View", "Display", false, "See through the metal, edges shown: check what is inside (Alt+Z)", [this] { for (auto* v : views_) v->setShading(Viewport::Shading::Ghosted); });
  add("v_wire", "Wireframe", "wireframe", "View", "Display", false, "Metal as its edges only", [this] { for (auto* v : views_) v->setShading(Viewport::Shading::Wireframe); });
  add("v_one", "1 View", "oneView", "View", "Viewports", true, "One large view", [this] {
    const Viewport::ViewKind k = view_ ? view_->viewKind() : Viewport::ViewKind::Perspective;
    areas_->load(AreaHost::preset("single"));
    if (view_) { view_->setViewKind(k); view_->frameAll(); for (auto* a : areas_->areas()) a->refreshTitle(); }
  });
  add("v_four", "4 Views", "fourViews", "View", "Viewports", true, "Top, Perspective, Front and Right", [this] { areas_->load(AreaHost::preset("four")); for (auto* v : views_) v->frameAll(); });
  auto kind = [this](Viewport::ViewKind k) {
    return [this, k] {
      if (!view_) return;
      view_->setViewKind(k);
      view_->frameAll();
      if (ViewArea* a = areas_->areaOf(view_)) a->refreshTitle();
    };
  };
  add("v_top", "Top", "oneView", "View", "Viewports", false, "The active view looks from the top", kind(Viewport::ViewKind::Top));
  add("v_front", "Front", "oneView", "View", "Viewports", false, "The active view looks from the front", kind(Viewport::ViewKind::Front));
  add("v_right", "Right", "oneView", "View", "Viewports", false, "The active view looks from the right", kind(Viewport::ViewKind::Right));
  add("v_persp", "Perspective", "oneView", "View", "Viewports", false, "The active view in perspective", kind(Viewport::ViewKind::Perspective));
  add("v_splitH", "Split Side by Side", "fourViews", "View", "Areas", false, "Split the active view into two, side by side",
      [this] { areas_->split(areas_->areaOf(view_), Qt::Horizontal); });
  add("v_splitV", "Split Top / Bottom", "fourViews", "View", "Areas", false, "Split the active view into two, one above the other",
      [this] { areas_->split(areas_->areaOf(view_), Qt::Vertical); });
  add("v_join", "Join Area", "oneView", "View", "Areas", false, "Close the active view: its neighbour takes the space", [this] { areas_->close(areas_->areaOf(view_)); });
  add("v_max", "Maximise Area", "frame", "View", "Areas", false, "Show only the active view, or all again (Ctrl+Space)", [this] { toggleMaximize(); });
  for (const char* ws : {"Model", "Stones", "Production", "Four Views", "Render"})
    add(QString("ws_") + QString(ws).toLower().remove(' '), ws, "layers", "View", "Workspaces", false, QString("Switch to the %1 workspace").arg(ws), [this, ws] { applyWorkspace(ws); });
  add("ws_save", "Save Workspace As…", "save", "View", "Workspaces", false, "Keep this arrangement of views and panels as a new workspace", [this] { newWorkspace(); }, true);
  add("ws_reset", "Reset Workspace", "undo", "View", "Workspaces", false, "Put this workspace back to how Facet arranges it", [this] { resetWorkspace(); });
  add("v_frame", "Frame All", "frame", "View", "Viewports", true, "Fit the design in every view", [this] { for (auto* v : views_) v->frameAll(); });
}

void MainWindow::runCommand(const QString& id) {
  for (auto& c : cmds_)
    if (c.id == id) {
      if (c.tab != "File" && c.tab != "View" && id != "undo" && id != "redo") lastCmd_ = id;  // Matrix 9: Enter / Space repeats it
      c.run();
      return;
    }
}

void MainWindow::setPrompt(const QString& text, const std::vector<std::pair<QString, QString>>& suggestions) {
  while (auto* item = promptButtons_->takeAt(0)) { delete item->widget(); delete item; }
  QString t = text;
  if (t.isEmpty()) {
    Node* e = doc_->node(doc_->editing());
    t = e ? QString("<b>%1</b>  ·  adjust it in the panel or the view, then <b>Enter</b> to accept  ·  <b>Esc</b> to cancel").arg(qs(e->name)) : QString();
  }
  promptLabel_->setText(t.isEmpty() ? QString("Press <b>/</b> to type a command") : t);
  if (!t.isEmpty()) {  // MatrixGold's history: every prompt once
    QString plain = t;
    plain.remove(QRegularExpression("<[^>]*>"));
    if (cmdHistory_->document()->lastBlock().text() != plain) cmdHistory_->appendPlainText(plain);
  }
  // quiet when idle (Blender's header shows nothing), gold only while a command needs you
  promptBar_->setProperty("active", !t.isEmpty());
  promptBar_->style()->unpolish(promptBar_);
  promptBar_->style()->polish(promptBar_);
  for (auto& [label, cmd] : suggestions) {
    auto* b = new QPushButton(label);
    b->setObjectName("promptBtn");
    connect(b, &QPushButton::clicked, this, [this, c = cmd] { runCommand(c); });
    promptButtons_->addWidget(b);
  }
  escBtn_->setVisible(!text.isEmpty() || !doc_->editing().isEmpty());
  // the same words where the eyes are: a banner at the top of every 3D view
  const bool waiting = pending_ || !doc_->editing().isEmpty() || (view_ && (view_->tool() != Viewport::Tool::Select || view_->modalActive()));
  std::vector<std::pair<QString, std::function<void()>>> buttons;
  for (auto& [label, cmd] : suggestions) buttons.push_back({label, [this, c = cmd] { runCommand(c); }});
  if (waiting) {
    buttons.push_back({doc_->editing().isEmpty() ? "Done  ⏎" : "Accept  ⏎", [this] { finishCommand(); }});
    buttons.push_back({"Cancel  Esc", [this] { escape(); }});
  }
  const QString html = t.isEmpty() ? QString() : "<span style='font-size:13px'>" + t + "</span>";
  for (auto& b : banners_) {
    if (!b) continue;
    b->show(html, buttons);
    if (auto* a = qobject_cast<ViewArea*>(b->parentWidget())) a->relayoutOverlays();
  }
  // a message that asks nothing ("Finger size set to 9", "Select an object first") goes away by itself
  bannerTimer_.stop();
  if (!t.isEmpty() && !waiting) bannerTimer_.start(suggestions.empty() ? 3500 : 9000);
}

bool MainWindow::fits(const Node& n, const ParamDef& pd) const {
  Kind k = doc_->kindOf(n);
  if (pd.closed && doc_->result().openCurves.count(n.id)) return false;
  if (pending_ && pending_->type == "sweep2" && pd.key == "rail2")  // Sweep 2: the second rail closed or open like the first
    if (auto it = pending_->params.find("rail"); it != pending_->params.end())
      if (auto* first = std::get_if<std::string>(&it->second))
        if (*first == n.id || doc_->result().openCurves.count(*first) != doc_->result().openCurves.count(n.id)) return false;
  if (pd.accepts == Kind::None) return k == Kind::Curve || k == Kind::Solid || k == Kind::Gems;
  if (pd.accepts == Kind::Solid && k == Kind::Gems)  // stones that carry their own metal (halo, pavé) count as a solid
    for (auto& p : doc_->result().parts) if (p.nodeId == n.id && p.role == Part::Metal) return true;
  return k == pd.accepts || (pd.accepts == Kind::Curve && k == Kind::Profiles);
}

void MainWindow::setToolAll(Viewport::Tool t) {
  for (auto* v : views_) v->setTool(t);
  if (view_) view_->setFocus();
  const QString id = t == Viewport::Tool::Select ? "select" : t == Viewport::Tool::Curve ? "drawnCurve" : t == Viewport::Tool::Polyline ? "polyline"
                   : t == Viewport::Tool::Circle ? "circle" : t == Viewport::Tool::Measure ? "measure" : t == Viewport::Tool::Thickness ? "thickness"
                   : t == Viewport::Tool::DimLinear ? "dimLinear" : t == Viewport::Tool::PlaceGems ? "gemsOnSurface" : QString();
  for (auto& s : toolStrips_) if (s && !id.isEmpty()) s->setActive(id);
  refreshHints();
}

void MainWindow::startDraw(Viewport::Tool tool, const std::string& type, const QString& prompt) {
  cancelCommand();
  drawType_ = type;
  setToolAll(tool);
  setPrompt(prompt + "   ·   draw in any view (Top / Front / Right planes)");
}

void MainWindow::runBuilder(const std::string& type, std::map<std::string, Value> preset) {
  static const std::map<std::string, std::pair<Viewport::Tool, QString>> draw = {
      {"drawnCurve", {Viewport::Tool::Curve, "Click points for a smooth curve: click the first point again to close"}},
      {"circle", {Viewport::Tool::Circle, "Click the centre, then the radius  ·  or type it: 0,0 Enter, then 8.65 Enter (d17.3 Enter = diameter)"}},
      {"ellipse", {Viewport::Tool::Ellipse, "Click the centre, then a corner  ·  or type x,y Enter, then x,y Enter"}},
      {"rectangle", {Viewport::Tool::Rectangle, "Click one corner, then the opposite corner  ·  or type 0,0 Enter, then @10,6 Enter"}},
      {"polygon", {Viewport::Tool::Polygon, "Click the centre, then a corner"}},
      {"arc", {Viewport::Tool::Arc, "Click the centre, the start, then the end"}},
      {"line", {Viewport::Tool::Line, "Click the start, then the end"}},
  };
  if (auto it = draw.find(type); it != draw.end() && preset.empty()) { startDraw(it->second.first, type, it->second.second); return; }
  if (type == "gemsOnSurface") {
    cancelCommand();
    bool hasMetal = false;
    for (auto& p : doc_->result().parts) hasMetal |= p.role == Part::Metal;
    if (!hasMetal) { setPrompt("Gems on Surface needs metal to click on: make some first", {{"Ring from Curve", "ringFromCurve"}, {"Box", "box"}, {"Sphere", "sphere"}, {"Template…", "tpl_solitaire"}}); return; }
    pending_ = Pending{type, preset};
    double L = preset.count("L") ? std::get<double>(preset["L"]) : 1.5;
    for (auto* v : views_) v->setPlaceRadius(L / 2);
    setToolAll(Viewport::Tool::PlaceGems);
    setPrompt("Click on the metal wherever you want a stone. Each click adds one. Enter when done");
    return;
  }
  const BuilderDef* def = builder(type);
  if (!def) return;
  cancelCommand();
  // MatrixGold: Shift + the command runs it with the values you used last time
  const bool reuse = (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) && lastParams_.count(type);
  if (reuse)
    for (auto& [k, v] : lastParams_[type])
      if (!preset.count(k)) preset[k] = v;
  Pending p{type, preset};
  Node* s = doc_->node(doc_->selected());
  bool usedSelection = false;
  for (auto& pd : def->params) {
    if (pd.kind != PKind::Ref && pd.kind != PKind::RefList) continue;
    if (preset.count(pd.key)) continue;
    if (!usedSelection && s && fits(*s, pd)) { p.params[pd.key] = s->id; usedSelection = true; continue; }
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
    setToolAll(Viewport::Tool::Select);
    setPrompt({});
    doc_->addNodeWith(type, params, false);
    return;
  }
  const ParamDef& pd = p.todo[p.idx];
  int candidates = 0;
  for (auto& n : doc_->nodes()) candidates += fits(n, pd);
  const QString label = qs(builder(p.type)->label);
  if (!candidates) {
    std::vector<std::pair<QString, QString>> sugg;
    QString what;
    if (pd.accepts == Kind::Curve || pd.accepts == Kind::Profiles) {
      what = pd.accepts == Kind::Profiles ? "profiles placed on a curve" : pd.closed ? "a closed curve" : "a curve";
      sugg = pd.accepts == Kind::Profiles ? std::vector<std::pair<QString, QString>>{{"Profile Placer", "profilePlacer"}} : std::vector<std::pair<QString, QString>>{{"Circle", "circle"}, {"Ellipse", "ellipse"}, {"Curve", "drawnCurve"}, {"Ring Rail", "ringRail"}};
    } else if (pd.accepts == Kind::Gems) {
      what = "stones";
      sugg = {{"Gem", "gem"}, {"Gem Library", "library"}, {"Gems on Curve", "gemsOnCurve"}};
    } else {
      what = pd.accepts == Kind::Solid ? "a solid" : "an object";
      sugg = {{"Box", "box"}, {"Sphere", "sphere"}, {"Ring from Curve", "ringFromCurve"}, {"Extrude", "extrude"}};
    }
    pending_.reset();
    setToolAll(Viewport::Tool::Select);
    setPrompt(QString("<b>%1</b> needs %2 to work on. Make one first:").arg(label, what), sugg);
    return;
  }
  setToolAll(Viewport::Tool::Pick);
  QString pl = qs(pd.label).toLower();
  setPrompt(pd.kind == PKind::RefList ? QString("<b>%1</b>: click %2 one by one, then press Enter").arg(label, pl) : QString("<b>%1</b>: click the %2 in any view").arg(label, pl));
}

void MainWindow::onPicked(const QString& id) {
  if (!pending_ || view_->tool() != Viewport::Tool::Pick) {
    // MatrixGold: clicking another object finishes the open command (its banner and Dynamic Command close)
    if (!doc_->editing().isEmpty() && doc_->editing() != id) doc_->acceptEdit();
    doc_->select(id);
    return;
  }
  Pending& p = *pending_;
  const ParamDef& pd = p.todo[p.idx];
  Node* n = doc_->node(id);
  if (!n || !fits(*n, pd)) {
    const bool open = pd.closed && doc_->result().openCurves.count(n ? n->id : std::string());
    if (p.type == "sweep2" && pd.key == "rail2" && n && doc_->kindOf(*n) == Kind::Curve)
      setPrompt("Sweep 2: the second rail must be closed if the first is, or open if the first is open (and not the same curve)");
    else
      setPrompt(open ? "That curve is open: click a closed curve (circle, ellipse, closed curve…)" : "That object can't be used here: click " + qs(pd.label).toLower());
    return;
  }
  for (auto& [k, v] : p.params)  // e.g. the main solid of a boolean can't also be one of its tools
    if (auto* used = std::get_if<std::string>(&v); used && *used == n->id && k != pd.key) {
      setPrompt("That object is already used by this command: click " + qs(pd.label).toLower());
      return;
    }
  if (pd.kind == PKind::RefList) {
    if (p.list.contains(id)) p.list.removeAll(id); else p.list << id;
    doc_->select(id);
    setPrompt(QString("<b>%1</b>: %2 picked. Click more, Enter when done").arg(qs(builder(p.type)->label)).arg(p.list.size()));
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
  const bool idle = !pending_ && placingNode_.isEmpty() && (!view_ || view_->tool() == Viewport::Tool::Select);
  pending_.reset();
  placingNode_.clear();
  setToolAll(Viewport::Tool::Select);
  if (idle) doc_->acceptEdit();
  setPrompt({});
}

void MainWindow::resetTool() {
  pending_.reset();
  placingNode_.clear();
  drawType_.clear();
  for (auto* v : views_) if (v->tool() != Viewport::Tool::Select) v->setTool(Viewport::Tool::Select);
  setPrompt({});
}

void MainWindow::cancelCommand() {
  doc_->acceptEdit();
  resetTool();
}

void MainWindow::escape() {
  if (cmdLine_->isVisible()) {  // Esc first closes the command line, without cancelling what runs
    cmdLine_->clear();
    cmdLine_->hide();
    if (view_) view_->setFocus();
    return;
  }
  const bool busy = pending_ || !drawType_.empty() || !placingNode_.isEmpty() || (view_ && view_->tool() != Viewport::Tool::Select);
  resetTool();
  if (!doc_->editing().isEmpty()) doc_->cancelEdit();
  else if (!busy) doc_->select({});
}

void MainWindow::editSelected() {
  if (doc_->selected().isEmpty()) { setPrompt("Select an object first, then F5 to edit it"); return; }
  resetTool();
  doc_->beginEdit(doc_->selected());
}

void MainWindow::runCommandLine(const QString& text) {
  if (text.isEmpty()) {  // Enter on an empty command line = accept, like Rhino/Matrix; with nothing open, Matrix 9 repeats
    const bool idle = doc_->editing().isEmpty() && !pending_ && drawType_.empty() && placingNode_.isEmpty();
    if (idle && matrix9Keys() && !lastCmd_.isEmpty()) { cmdHistory_->appendPlainText("Repeat"); runCommand(lastCmd_); return; }
    finishCommand();
    return;
  }
  // a value for the object being edited, or else the selected one: "9" (the value the prompt asks for), "size 9",
  // "L=6.5", "Finger size 9". Typed numbers use a dot or a comma for decimals.
  QString typed = text;
  typed.replace(',', '.');
  if (Node* n = doc_->node(doc_->editing().isEmpty() ? doc_->selected() : doc_->editing()))
    if (const BuilderDef* def = builder(n->type)) {
      static const QRegularExpression bare("^\\s*(-?[0-9]*\\.?[0-9]+)\\s*(mm)?\\s*$");
      static const QRegularExpression kv("^(.*?)[\\s=:]+(-?[0-9]*\\.?[0-9]+)\\s*(mm)?\\s*$");
      const ParamDef* target = nullptr;
      double v = 0;
      if (auto b = bare.match(typed); b.hasMatch()) {
        target = primaryParam(*n);
        v = b.captured(1).toDouble();
      } else if (auto m = kv.match(typed); m.hasMatch()) {
        const QString key = m.captured(1).trimmed();
        if (n->type == "ringRail" && (key.compare("id", Qt::CaseInsensitive) == 0 || key.startsWith("inner", Qt::CaseInsensitive) || key.compare("dia", Qt::CaseInsensitive) == 0)) {
          const SizeSystem& sys = sizeSystem(n->str("region"));  // "id 18": the inner diameter in mm, whatever size system is chosen
          const double d = std::clamp(m.captured(2).toDouble(), 10.0, 30.0), size = std::clamp(sys.fromCirc(d * PI), sys.min, sys.max);
          doc_->setParam(qs(n->id), "size", size);
          lastParam_ = "size";
          refreshProperties();
          setPrompt(QString("Inner diameter <b>%1 mm</b> = %2 %3").arg(d).arg(qs(sys.label)).arg(sys.fmt ? qs(sys.fmt(size)) : QString::number(size, 'g', 4)));
          return;
        }
        for (auto& pd : def->params)
          if (pd.kind == PKind::Number && (qs(pd.key).compare(key, Qt::CaseInsensitive) == 0 || qs(pd.label).startsWith(key, Qt::CaseInsensitive))) { target = &pd; break; }
        v = m.captured(2).toDouble();
      }
      if (target) {
        double lo = target->min, hi = target->max;
        if (n->type == "ringRail" && target->key == "size") { const SizeSystem& sys = sizeSystem(n->str("region")); lo = sys.min; hi = sys.max; }
        const double clamped = std::clamp(v, lo, hi);
        doc_->setParam(qs(n->id), target->key, clamped);
        lastParam_ = qs(target->key);
        refreshProperties();
        setPrompt(QString("%1 set to <b>%2</b>%3").arg(qs(target->label)).arg(clamped).arg(clamped != v ? QString(" (the allowed range is %1 to %2)").arg(lo).arg(hi) : QString()));
        return;
      }
    }
  if (runMatrix9(text)) return;  // Matrix 9 / Rhino names (circle, booleanunion, arraypolar, ze…)
  for (auto& c : cmds_)
    if (c.label.compare(text, Qt::CaseInsensitive) == 0 || c.id.compare(text, Qt::CaseInsensitive) == 0) { runCommand(c.id); return; }
  for (auto& c : cmds_)
    if (c.label.startsWith(text, Qt::CaseInsensitive)) { runCommand(c.id); return; }
  setPrompt(QString("Unknown command or value: <b>%1</b>").arg(text.toHtmlEscaped()));
}

const ParamDef* MainWindow::primaryParam(const Node& n) const {
  // the value a bare number goes to: the one last changed on this object, else its first number (a ring rail's size)
  const BuilderDef* def = builder(n.type);
  if (!def) return nullptr;
  for (auto& pd : def->params) if (pd.kind == PKind::Number && qs(pd.key) == lastParam_) return &pd;
  for (auto& pd : def->params) if (pd.kind == PKind::Number) return &pd;
  return nullptr;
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
      for (auto& v : q) s << QString("%1 %2 %3").arg(v.x, 0, 'g', 7).arg(v.y, 0, 'g', 7).arg(v.z, 0, 'g', 7);
      type = "drawnCurve";
      p = {{"points", s.join("; ").toStdString()}, {"style", std::string(tool == Viewport::Tool::Curve ? "interp" : "poly")}, {"closed", closed}};
      break;
    }
    case Viewport::Tool::DimLinear:
    case Viewport::Tool::DimAngle:
    case Viewport::Tool::DimText: {
      QStringList t;
      for (auto& v : pts) t << QString("%1 %2 %3").arg(v.x, 0, 'g', 9).arg(v.y, 0, 'g', 9).arg(v.z, 0, 'g', 9);
      type = "dimension";
      p = {{"kind", std::string(tool == Viewport::Tool::DimLinear ? "linear" : tool == Viewport::Tool::DimAngle ? "angle" : "text")}, {"points", t.join("; ").toStdString()}};
      if (tool == Viewport::Tool::DimText) {
        bool ok = false;
        const QString note = QInputDialog::getText(this, "Text note", "Note:", QLineEdit::Normal, "Note", &ok);
        if (!ok) { setToolAll(Viewport::Tool::Select); return; }
        p["text"] = note.toStdString();
      }
      break;
    }
    case Viewport::Tool::Circle:
      type = "circle";
      p = {{"plane", pl}, {"cx", pts[0].x}, {"cy", pts[0].y}, {"cz", pts[0].z}, {"d", std::max(0.2, 2 * len(pts[1] - pts[0]))}};
      break;
    case Viewport::Tool::Ellipse: {
      V2 a = loc(pts[0]), c2 = loc(pts[1]);
      type = "ellipse";
      p = {{"plane", pl}, {"cx", pts[0].x}, {"cy", pts[0].y}, {"cz", pts[0].z}, {"w", std::max(0.2, 2 * std::fabs(c2.x - a.x))}, {"h", std::max(0.2, 2 * std::fabs(c2.y - a.y))}};
      break;
    }
    case Viewport::Tool::Rectangle: {
      V2 a = loc(pts[0]), c2 = loc(pts[1]);
      V3 c = (pts[0] + pts[1]) * 0.5;
      type = "rectangle";
      p = {{"plane", pl}, {"cx", c.x}, {"cy", c.y}, {"cz", c.z}, {"w", std::max(0.2, std::fabs(c2.x - a.x))}, {"h", std::max(0.2, std::fabs(c2.y - a.y))}, {"r", 0.0}};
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
      V2 c = loc(pts[0]), a = loc(pts[1]), e = loc(pts[2]);
      double a0 = std::atan2(a.y - c.y, a.x - c.x) / DEG, a1 = std::atan2(e.y - c.y, e.x - c.x) / DEG;
      if (a1 <= a0) a1 += 360;
      type = "arc";
      p = {{"plane", pl}, {"cx", pts[0].x}, {"cy", pts[0].y}, {"cz", pts[0].z}, {"d", std::max(0.2, 2 * std::hypot(a.x - c.x, a.y - c.y))}, {"a0", a0}, {"a1", a1}};
      break;
    }
    default: return;
  }
  drawType_.clear();
  setToolAll(Viewport::Tool::Select);
  setPrompt({});
  {
    const QString made = doc_->addNodeWith(type, p, false);
    // a drawn line or polyline keeps the name of the tool that made it (Matrix: Line, Polyline)
    if (!made.isEmpty() && (tool == Viewport::Tool::Line || tool == Viewport::Tool::Polyline))
      doc_->renameNode(made, tool == Viewport::Tool::Line ? "Line" : "Polyline");
  }
}

void MainWindow::onSurfacePoint(const V3& h, const V3& n) {
  if (!pending_) return;
  const std::string type = pending_->type;
  if (type != "gemsOnSurface" && type != "prongsOnSurface" && type != "sprue" && type != "objectsOnSurface" && type != "pushPull" && type != "smartFlow") return;
  if (type == "smartFlow" && !placingNode_.isEmpty() && doc_->node(placingNode_)) placingNode_.clear();  // one spot: a new click places another copy
  QString pt = QString("%1 %2 %3 %4 %5 %6").arg(h.x, 0, 'g', 7).arg(h.y, 0, 'g', 7).arg(h.z, 0, 'g', 7).arg(n.x, 0, 'g', 6).arg(n.y, 0, 'g', 6).arg(n.z, 0, 'g', 6);
  if (placingNode_.isEmpty() || !doc_->node(placingNode_)) {
    auto params = pending_->params;
    params["points"] = pt.toStdString();
    placingNode_ = doc_->addNodeWith(type, params, false);
  } else {
    std::string cur = doc_->node(placingNode_)->str("points");
    doc_->setParam(placingNode_, "points", (cur.empty() ? "" : cur + "; ") + pt.toStdString());
  }
  int count = int(QString::fromStdString(doc_->node(placingNode_)->str("points")).count(';')) + 1;
  setPrompt(QString("%1 %2%3 placed. Keep clicking on the metal, Enter when done").arg(count).arg(type == "gemsOnSurface" ? "stone" : type == "sprue" ? "sprue" : type == "pushPull" ? "spot" : type == "objectsOnSurface" ? "copy" : "prong").arg(count == 1 ? "" : "s"));
}

void MainWindow::buildToolbar() {
  // MatrixGold has no tool strip: select / move / rotate / scale lead the Quick Commands grid, the rest is the ribbon
  auto modal = [this](const char* label, const char* icon, char k, const QString& tip) {
    Command c{QString(label).toLower(), label, tip, "", "", svgIcon(icon), false, [this, k] { if (view_ && !view_->startModal(k)) setPrompt("Select an object first"); }};
    return c;
  };
  std::vector<Command> extra{
      Command{"select", "Select", "Select objects (Esc)", "", "", commandIcon("select"), false, [this] { cancelCommand(); }},
      modal("Move", "arrows-move", 'G', "Move (G) · X / Y / Z lock an axis · type a value · Enter"),
      modal("Rotate", "rotate", 'R', "Rotate (R) · X / Y / Z axis · type degrees · Enter"),
      modal("Scale", "resize", 'S', "Scale (S) · type a factor · Enter")};
  quickExtra_ = extra;
  rebuildQuick();
  // MatrixGold: Quick Commands are yours: drag a ribbon command onto them (or right-click it ▸ Add to a tab)
  for (auto* b : ribbon_->findChildren<QToolButton*>("rowCmd")) {
    b->installEventFilter(this);  // drag source
    b->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(b, &QWidget::customContextMenuRequested, this, [this, b](QPoint pt) {
      const QString id = b->property("cmdId").toString();
      QuickTabs tabs = quickTabs();
      QMenu m;
      QMenu* add = m.addMenu(svgIcon("star"), "Add to Quick Commands");
      for (size_t t = 0; t < tabs.size(); t++) {
        auto* a = add->addAction(tabs[t].first, this, [this, id, t] {
          QuickTabs q = quickTabs();
          if (!q[t].second.contains(id)) q[t].second << id;
          setQuickTabs(q);
        });
        a->setEnabled(!tabs[t].second.contains(id));
      }
      const int cur = quickPanel_ ? quickPanel_->currentTab() : 0;
      if (cur < int(tabs.size()) && tabs[size_t(cur)].second.contains(id))
        m.addAction(svgIcon("x"), "Remove from " + tabs[size_t(cur)].first, this, [this, id, cur] { QuickTabs q = quickTabs(); q[size_t(cur)].second.removeAll(id); setQuickTabs(q); });
      m.exec(b->mapToGlobal(pt));
    });
  }
  connect(quickPanel_, &QuickCommandsPanel::tabsChanged, this, [this](const QuickTabs& t) { setQuickTabs(t); });
  connect(quickPanel_, &QuickCommandsPanel::resetRequested, this, [this] {
    QSettings().remove("quickTabs");
    QSettings().remove("quickCommands");
    for (auto& w : windows()) if (w) w->rebuildQuick();
  });
}

QuickTabs MainWindow::quickTabs() const {
  QSettings st;
  QuickTabs tabs;
  for (const QVariant& v : st.value("quickTabs").toList()) {
    const QVariantMap m = v.toMap();
    tabs.push_back({m.value("name").toString(), m.value("ids").toStringList()});
  }
  if (!tabs.empty()) return tabs;
  // first run (or an older version's single list): two starter tabs
  static const QStringList modeling{"undo", "redo", "duplicate", "ringRail", "shank", "profilePlacer", "sweep1", "ringFromCurve", "drawnCurve", "circle", "offsetCurve",
                                    "union", "difference", "mirror", "polarArray", "measure", "thickness", "v_frame"};
  static const QStringList stones{"library", "gem", "gemOnRail", "gemsOnCurve", "gemsOnSurface", "halo", "head", "prongPlacer", "bezel", "gemCutter", "gemOverride"};
  tabs.push_back({"Modeling", st.contains("quickCommands") ? st.value("quickCommands").toStringList() : modeling});
  tabs.push_back({"Stones", stones});
  return tabs;
}
void MainWindow::setQuickTabs(const QuickTabs& tabs) {
  QVariantList list;
  for (auto& [name, ids] : tabs) list << QVariantMap{{"name", name}, {"ids", ids}};
  QSettings().setValue("quickTabs", list);
  for (auto& w : windows()) if (w) w->rebuildQuick();
}
QStringList MainWindow::quickIds() const {
  const QuickTabs t = quickTabs();
  const int cur = quickPanel_ ? quickPanel_->currentTab() : 0;
  return cur < int(t.size()) ? t[size_t(cur)].second : QStringList();
}
void MainWindow::setQuickIds(const QStringList& ids) {
  QuickTabs t = quickTabs();
  const int cur = quickPanel_ ? quickPanel_->currentTab() : 0;
  if (cur < int(t.size())) t[size_t(cur)].second = ids;
  setQuickTabs(t);
}
void MainWindow::rebuildQuick() {
  if (quickPanel_) quickPanel_->build(cmds_, quickTabs(), quickExtra_);
  if (recentPanel_) recentPanel_->show(cmds_, QSettings().value("recentCommands").toStringList());
}

void MainWindow::buildTopMenus() {
  // Blender's top bar: File · Edit · Render · Window · Help in the window (the same menus are the Mac's own menu bar,
  // there in full screen too). View · Select · Add · Object live in each 3D view's header, as in Blender.
#ifdef Q_OS_MACOS
  auto* mb = new QMenuBar(this);
#else
  QMenuBar* mb = nullptr;
#endif
  auto menuButton = [this, mb](const QString& title, bool inWindow = true) {
    QMenu* m = mb ? mb->addMenu(title) : new QMenu(title, this);
    m->setToolTipsVisible(true);
    if (inWindow && topMenus_) {
      auto* b = new QToolButton;
      b->setObjectName("topMenu");
      b->setText(title);
      b->setPopupMode(QToolButton::InstantPopup);
      b->setMenu(m);
      topMenus_->addWidget(b);
    }
    return m;
  };
  auto cmd = [this](QMenu* m, const QString& id, const QKeySequence& key = {}) {
    for (auto& c : cmds_)
      if (c.id == id) {
        auto* a = m->addAction(c.icon, c.label, this, [this, id] { runCommand(id); });
        a->setToolTip(c.tip);
        if (!key.isEmpty()) { a->setShortcut(key); a->setShortcutVisibleInContextMenu(true); addAction(a); }
        return;
      }
  };
  QMenu* file = menuButton("File");
  cmd(file, "new", QKeySequence::New);
  cmd(file, "open", QKeySequence::Open);
  QMenu* recent = file->addMenu(svgIcon("history"), "Open Recent");
  connect(recent, &QMenu::aboutToShow, this, [this, recent] {
    recent->clear();
    const QStringList list = recentFiles();
    for (const QString& f : list)
      recent->addAction(QFileInfo(f).fileName(), this, [f] { MainWindow::openPath(f); })->setToolTip(f);
    if (list.isEmpty()) recent->addAction("No recent designs")->setEnabled(false);
    recent->addSeparator();
    recent->addAction("Clear Menu", this, [] { QSettings().remove("recentFiles"); })->setEnabled(!list.isEmpty());
  });
  QMenu* tpl = file->addMenu(svgIcon("artboard"), "New from Template");
  for (auto& c : cmds_) if (c.id.startsWith("tpl_")) cmd(tpl, c.id);
  file->addSeparator();
  cmd(file, "save", QKeySequence::Save);
  cmd(file, "saveas", QKeySequence::SaveAs);
  cmd(file, "jobDetails", QKeySequence("Ctrl+I"));
  addAction(file->addAction(svgIcon("x"), "Close Window", QKeySequence::Close, this, [this] { close(); }));
  file->addSeparator();
  cmd(file, "import");
  cmd(file, "exportstl", QKeySequence("Ctrl+E"));
  QMenu* exp = file->addMenu(svgIcon("file-export"), "Export");
  for (auto& c : cmds_) if (c.tab == "File" && c.group == "Exchange" && c.id != "import") cmd(exp, c.id);
  QMenu* rep = file->addMenu(svgIcon("file-certificate"), "Reports");
  for (auto& c : cmds_) if (c.tab == "File" && c.group == "Report") cmd(rep, c.id);
  addAction(file->addAction(svgIcon("printer"), "Print Tech Report…", QKeySequence::Print, this, [this] { printReport(); }));
  auto* settings = file->addAction(svgIcon("settings"), "Settings…", QKeySequence::Preferences, this, [this] {
    PreferencesDialog dlg(this);
    connect(&dlg, &PreferencesDialog::applied, this, [] { for (auto& w : MainWindow::windows()) if (w) w->applySettings(); });
    dlg.exec();
  });
  settings->setMenuRole(QAction::PreferencesRole);  // Mac: Facet ▸ Settings…
  addAction(settings);
  addAction(file->addAction(svgIcon("camera"), "Render…", QKeySequence(Qt::Key_F12), this, [this] { openRender()->start(); }));
  QMenu* edit = menuButton("Edit");
  cmd(edit, "undo", QKeySequence::Undo);
  cmd(edit, "redo", QKeySequence::Redo);
  edit->addSeparator();
  cmd(edit, "duplicate", QKeySequence("Ctrl+D"));
  edit->addAction(svgIcon("adjustments"), "Edit Selected   F5", this, [this] { editSelected(); });
  addAction(edit->addAction(svgIcon("trash"), "Delete", QKeySequence(Qt::Key_X), this, [this] { doc_->removeNodes(doc_->selection()); }));
  addAction(edit->addAction(svgIcon("pointer"), "Select All", QKeySequence::SelectAll, this, [this] {
    QStringList all;
    for (auto& n : doc_->nodes()) if (n.visible && !doc_->isLocked(qs(n.id))) all << qs(n.id);
    doc_->setSelection(all);
  }));
  addAction(edit->addAction(svgIcon("pointer"), "Select None", QKeySequence("Ctrl+Shift+A"), this, [this] { doc_->setSelection({}); }));
  edit->addSeparator();
  addAction(edit->addAction(svgIcon("stack-2"), "Group", QKeySequence("Ctrl+G"), this, [this] {
    if (doc_->selection().size() < 2) { setPrompt("Select two or more objects to group them (Shift-click, ⌘-drag)"); return; }
    const QString g = doc_->groupNodes(doc_->selection());
    setPrompt(QString("Grouped %1 objects: clicking one selects them all  ·  ⇧⌘G ungroups").arg(doc_->groupMembers(g).size()));
  }));
  addAction(edit->addAction("Ungroup", QKeySequence("Ctrl+Shift+G"), this, [this] { doc_->ungroup(doc_->selection()); }));
  edit->addSeparator();
  addAction(edit->addAction(svgIcon("search"), "Find Command", QKeySequence("Ctrl+K"), this, [this] { ribbon_->search()->setFocus(); ribbon_->search()->selectAll(); }));
  QMenu* view = viewMenu_ = menuButton("View", false);
  for (auto& c : cmds_) if (c.tab == "View" && c.group == "Display") cmd(view, c.id);
  {
    auto* gg = view->addAction("Gem Guides");
    gg->setCheckable(true);
    gg->setToolTip("A ring around each stone at half the Production Check's stone spacing: red rings are too close");
    connect(gg, &QAction::toggled, this, [this](bool on) { for (auto* v : views_) v->setGemGuides(on, production_ ? production_->rules().minStoneGap : 0.15); });
  }
  {
    auto* gl = view->addAction("Gem Labels");
    gl->setCheckable(true);
    gl->setToolTip("Each stone's size on it, one colour per size");
    connect(gl, &QAction::toggled, this, [this](bool on) { for (auto* v : views_) v->setGemLabels(on); });
  }
  {
    auto* bb = view->addAction("Bounding Box Sizes");
    bb->setCheckable(true);
    bb->setChecked(QSettings().value("display/boxSizes", true).toBool());
    connect(bb, &QAction::toggled, this, [this](bool on) { QSettings().setValue("display/boxSizes", on); for (auto* v : views_) v->setShowBox(on); });
    for (auto* v : views_) v->setShowBox(bb->isChecked());
  }
  {
    auto* gw = view->addAction("Gems as Wireframe");
    gw->setCheckable(true);
    connect(view, &QMenu::aboutToShow, gw, [this, gw] { gw->setChecked(gemWireBox_->isChecked()); });
    connect(gw, &QAction::triggered, this, [this](bool on) { gemWireBox_->setChecked(on); });
  }
  view->addSeparator();
  for (auto& c : cmds_) if (c.tab == "View" && c.group == "Viewports") cmd(view, c.id, c.id == "v_frame" ? QKeySequence(Qt::Key_F) : QKeySequence());
  view->addSeparator();
  for (auto& c : cmds_) if (c.tab == "View" && c.group == "Areas") cmd(view, c.id);
  view->addSeparator();
  view->addAction("Sidebar   N", this, [this] { toggleSidebar(); });
  view->addAction("Toolbar   T", this, [this] { for (auto& t : toolStrips_) if (t) t->setVisible(!t->isVisible()); });
  // Blender's Render menu
  QMenu* render = menuButton("Render");
  render->addAction(svgIcon("camera"), "Render Image   F12", this, [this] { openRender()->start(); });
  render->addAction(svgIcon("adjustments"), "Render Studio…", this, [this] { applyWorkspace("Render"); refreshWorkspaceBox(); })->setToolTip("The Render workspace: materials, environments, lighting, cameras, output");
  // the 3D view header's Select · Add · Object
  selectMenu_ = new QMenu("Select", this);
  selectMenu_->addAction("All   ⌘A", this, [this] {
    QStringList all;
    for (auto& n : doc_->nodes()) if (n.visible && !doc_->isLocked(qs(n.id))) all << qs(n.id);
    doc_->setSelection(all);
  });
  selectMenu_->addAction("None   ⇧⌘A", this, [this] { doc_->setSelection({}); });
  selectMenu_->addAction("Invert", this, [this] {
    QStringList inv;
    for (auto& n : doc_->nodes()) if (n.visible && !doc_->isLocked(qs(n.id)) && !doc_->selection().contains(qs(n.id))) inv << qs(n.id);
    doc_->setSelection(inv);
  });
  selectMenu_->addSeparator();
  QMenu* byLayer = selectMenu_->addMenu("All on Layer");
  connect(byLayer, &QMenu::aboutToShow, this, [this, byLayer] {
    byLayer->clear();
    for (auto& l : doc_->layers()) byLayer->addAction(l.name, this, [this, id = l.id] { layers_->selectLayer(id); });
  });
  addMenu_ = new QMenu("Add", this);  // Shift+A: MatrixGold's categories, each a submenu by group
  {
    QMap<QString, QMenu*> sub;
    for (auto& c : cmds_) {
      if (c.tab == "File" || c.tab == "View" || c.tab == "Analyze" || c.tab == "Render" || c.tab == "Dimension") continue;
      const QString tabName = c.tab == "Tools" ? "Rings & Tools" : c.tab;
      if (!sub.contains(tabName)) sub[tabName] = addMenu_->addMenu(QString(tabName).replace("&", "&&"));  // && shows "&" (one is a shortcut mark)
      sub[tabName]->addAction(c.icon, c.label, this, [this, id = c.id] { runCommand(id); })->setToolTip(c.tip);
    }
  }
  objectMenu_ = new QMenu("Object", this);
  objectMenu_->addAction(svgIcon("adjustments"), "Edit Its Command   Tab / F5", this, [this] { editSelected(); });
  objectMenu_->addSeparator();
  for (auto [label, k] : std::vector<std::pair<const char*, char>>{{"Move   G", 'G'}, {"Rotate   R", 'R'}, {"Scale   S", 'S'}})
    objectMenu_->addAction(label, this, [this, k = k] { if (view_ && !view_->startModal(k)) setPrompt("Select an object first"); });
  objectMenu_->addSeparator();
  cmd(objectMenu_, "duplicate");
  cmd(objectMenu_, "mirror");
  cmd(objectMenu_, "union");
  cmd(objectMenu_, "difference");
  objectMenu_->addSeparator();
  // Blender's Shade Smooth / Auto Smooth / Flat: how the metal's facets show in the 3D views (the metal itself is
  // made smoother with Mesh ▸ Smooth / Subdivide)
  auto shade = [this](double angle, const QString& what) {
    QSettings().setValue("display/shadeAngle", angle);
    for (auto* v : views_) v->refreshMeshes();
    if (studio_) studio_->view()->refreshMeshes();
    setPrompt(what);
  };
  objectMenu_->addAction(svgIcon("sphere"), "Shade Smooth", this, [shade] { shade(180, "Shade Smooth: the metal shows no facet edges"); });
  objectMenu_->addAction(svgIcon("sphere"), "Shade Auto Smooth (30°)", this, [shade] { shade(30, "Shade Auto Smooth: smooth, edges sharper than 30° stay crisp"); });
  objectMenu_->addAction(svgIcon("hexagon"), "Shade Flat", this, [shade] { shade(0, "Shade Flat: every facet shows"); });
  objectMenu_->addAction(svgIcon("wave-sine"), "Smooth / Subdivide the Metal…", this, [this] { runBuilder("meshSmooth"); });
  objectMenu_->addSeparator();
  objectMenu_->addAction("Hide   H", this, [this] { doc_->setVisible(doc_->selection(), false); });
  objectMenu_->addAction("Show All   ⌥H", this, [this] { for (auto& n : doc_->nodes()) if (!n.visible) doc_->setVisible(qs(n.id), true); });
  objectMenu_->addSeparator();
  objectMenu_->addAction(svgIcon("trash"), "Delete   X", this, [this] { doc_->removeNodes(doc_->selection()); });
  // the header's snapping popover (Blender's magnet ▾) and overlays popover
  snapMenu_ = new QMenu("Snapping", this);
  if (snapPanel_) { auto* wa = new QWidgetAction(snapMenu_); wa->setDefaultWidget(snapPanel_); snapMenu_->addAction(wa); }
  overlayMenu_ = new QMenu("Overlays", this);
  for (auto* a : view->actions()) if (a->isCheckable()) overlayMenu_->addAction(a);
  {
    auto* grid = overlayMenu_->addAction("Grid   F7");
    grid->setCheckable(true);
    grid->setChecked(true);
    connect(grid, &QAction::toggled, this, [this](bool on) { for (auto* v : views_) v->setGrid(on); });
  }
  QMenu* win = menuButton("Window");
  addAction(win->addAction("Minimise", QKeySequence("Ctrl+M"), this, [this] { showMinimized(); }));
  win->addAction("Zoom", this, [this] { isMaximized() ? showNormal() : showMaximized(); });
  addAction(win->addAction("Enter / Exit Full Screen", QKeySequence::FullScreen, this, [this] { isFullScreen() ? showNormal() : showFullScreen(); }));
  win->addSeparator();
  cmd(win, "newwindow", QKeySequence("Ctrl+Shift+N"));
  win->addSeparator();
  QMenu* ws = win->addMenu(svgIcon("layout-2"), "Layout");
  for (auto& c : cmds_) if (c.tab == "View" && c.group == "Workspaces") cmd(ws, c.id);
  win->addAction(svgIcon("rotate"), "Reset Window Layout", this, [this] {
    for (auto& [id, d] : docks_) if (d->isFloating()) d->setFloating(false);  // floated panels come home too
    defaultDocks(workspace_);
  })->setToolTip("Put every panel back where this workspace has it");
  win->addSeparator();
  for (auto [id, title] : std::vector<std::pair<QString, QString>>{{"projects", "Projects"}, {"layers", "Layers"}, {"history", "Dynamic Commands"}, {"properties", "Properties"}}) {
    auto* a = win->addAction(title);
    a->setCheckable(true);
    connect(win, &QMenu::aboutToShow, a, [this, a, id] { a->setChecked(docks_.at(id)->isVisible()); });
    connect(a, &QAction::triggered, this, [this, id](bool on) { docks_.at(id)->setVisible(on); });
  }
  win->addSeparator();
  for (auto [id, title] : std::vector<std::pair<QString, QString>>{{"library", "Gem Library"}, {"info", "Info"}, {"metalweights", "Metal Weights"},
                                                                   {"gemreport", "Gem Report"}, {"production", "Production Check"}})
    win->addAction(title, this, [this, id] { showPanel(id); });
  win->addSeparator();
  connect(win, &QMenu::aboutToShow, this, [win] {  // the open design windows, listed at the end
    for (auto* a : win->actions()) if (a->property("windowEntry").toBool()) { win->removeAction(a); a->deleteLater(); }
    for (auto& w : MainWindow::windows())
      if (w) {
        auto* a = win->addAction(QString(w->windowTitle()).replace("[*]", w->isWindowModified() ? " •" : ""), [p = QPointer<MainWindow>(w)] { if (p) { p->raise(); p->activateWindow(); } });
        a->setProperty("windowEntry", true);
      }
  });
  QMenu* help = menuButton("Help");
  help->addAction(svgIcon("help"), "Facet Guide", QKeySequence::HelpContents, this, [this] { showGuide(); });
  help->addAction("Welcome Screen", this, [this] { showWelcome(); });
  help->addAction(svgIcon("keyboard", QColor()), "Coming from Matrix 9…", this, [this] { showMatrix9Guide(); })
      ->setToolTip("Every Matrix 9 / Rhino command name, the Facet tool it runs and where it is");
  help->addAction("Keyboard Shortcuts…", this, [this] { PreferencesDialog dlg(this, "Keys"); connect(&dlg, &PreferencesDialog::applied, this, [] { for (auto& w : MainWindow::windows()) if (w) w->applySettings(); }); dlg.exec(); });
  auto* about = help->addAction("About Facet", this, [this] {
    QMessageBox::about(this, "Facet", "<b>Facet</b><br>Parametric jewellery CAD for Mac and Windows.<br><br>Geometry: Manifold (Apache-2.0) · Rhino files: openNURBS (MIT) · UI: Qt (LGPL-3.0) · Icons: Tabler (MIT)");
  });
  about->setMenuRole(QAction::AboutRole);  // Mac: Facet ▸ About Facet
}

void MainWindow::buildMenus() {
  // Menus come from buildTopMenus (one definition for Mac and Windows). The ribbon's tabs are the categories, so the
  // menu bar does not repeat them.
}

// ---------------------------------------------------------------- keymap: Blender's keys + MatrixGold's hotkeys

// Blender-style pie: options around the cursor, click one (or Esc)
void MainWindow::pie(const QString& title, const std::vector<std::pair<QString, std::function<void()>>>& items) {
  auto* p = new QWidget(this, Qt::Popup | Qt::FramelessWindowHint);
  p->setAttribute(Qt::WA_TranslucentBackground);
  p->setAttribute(Qt::WA_DeleteOnClose);
  const int R = 110, W = 2 * R + 160, H = 2 * R + 60;
  p->resize(W, H);
  auto* cap = new QLabel(title, p);
  cap->setObjectName("pieTitle");
  cap->adjustSize();
  cap->move(W / 2 - cap->width() / 2, H / 2 - cap->height() / 2);
  const int n = int(items.size());
  for (int i = 0; i < n; i++) {
    // Blender order: W, E, S, N, NW, NE, SW, SE
    static const double ang[8] = {180, 0, 270, 90, 135, 45, 225, 315};
    double a = (n <= 8 ? ang[i] : 360.0 * i / n) * PI / 180;
    auto* b = new QPushButton(items[i].first, p);
    b->setObjectName("pieBtn");
    b->adjustSize();
    b->move(int(W / 2 + R * std::cos(a) - b->width() / 2), int(H / 2 - R * 0.75 * std::sin(a) - b->height() / 2));
    connect(b, &QPushButton::clicked, this, [p, f = items[i].second] { p->close(); f(); });
  }
  p->move(QCursor::pos() - QPoint(W / 2, H / 2));
  p->show();
}

// Shift+A: every command by tab at the cursor (Blender's Add menu)
void MainWindow::addMenuAtCursor() {
  QMenu m;
  QMap<QString, QMenu*> sub;
  for (auto& c : cmds_) {
    if (c.tab == "File" || c.tab == "View" || c.tab == "Analyze") continue;
    if (!sub.contains(c.tab)) sub[c.tab] = m.addMenu(c.tab);
    sub[c.tab]->addAction(c.icon, c.label, this, [this, id = c.id] { runCommand(id); });
  }
  m.exec(QCursor::pos());
}

void MainWindow::buildKeymap() {
  auto key = [this](QKeySequence k, std::function<void()> f) {
    auto* sc = new QShortcut(k, this);
    sc->setContext(Qt::WindowShortcut);
    connect(sc, &QShortcut::activated, this, f);
  };
  auto views = [this] { return view_; };
  // Blender
  for (char k : {'G', 'R', 'S'}) key(QKeySequence(Qt::Key(k)), [this, k] { if (view_ && !view_->startModal(k)) setPrompt("Select an object first (click it), then G / R / S"); });
  key(QKeySequence(Qt::Key_Tab), [this] { if (doc_->editing().isEmpty()) editSelected(); else doc_->acceptEdit(); });
  key(QKeySequence(Qt::SHIFT | Qt::Key_A), [this] { addMenuAtCursor(); });
  key(QKeySequence(Qt::SHIFT | Qt::Key_D), [this] { if (doc_->selection().isEmpty()) return; doc_->duplicateNodes(doc_->selection()); QTimer::singleShot(0, this, [this] { if (view_) view_->startModal('G'); }); });
  key(QKeySequence(Qt::Key_F3), [this] { if (auto* s = topBar_->findChild<QLineEdit*>("topSearch")) { s->setFocus(); s->selectAll(); } });
  key(QKeySequence(Qt::Key_H), [this] { doc_->setVisible(doc_->selection(), false); });
  key(QKeySequence(Qt::ALT | Qt::Key_H), [this] { for (auto& n : doc_->nodes()) if (!n.visible) doc_->setVisible(qs(n.id), true); });
  key(QKeySequence(Qt::SHIFT | Qt::Key_H), [this] {
    QStringList others;
    for (auto& n : doc_->nodes()) if (!doc_->selection().contains(qs(n.id)) && n.visible) others << qs(n.id);
    doc_->setVisible(others, false);
  });
  key(QKeySequence(Qt::Key_Home), [this] { for (auto* v : views_) v->frameAll(); });
  key(QKeySequence(Qt::CTRL | Qt::Key_Space), [this] { toggleMaximize(); });
  key(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F1), [this] { ribbon_->setFolded(!ribbon_->folded()); });  // Ctrl+F1 / F2 are Matrix's mirror
  key(QKeySequence(Qt::Key_F4), [this] {  // Matrix: F4 toggles the Centre object snap everywhere
    osnapMask_ ^= Viewport::Cen;
    for (auto* cb : findChildren<QCheckBox*>()) if (cb->text() == "Centre") cb->setChecked(osnapMask_ & Viewport::Cen);
    setPrompt(osnapMask_ & Viewport::Cen ? "Centre snap on (F4)" : "Centre snap off (F4)");
  });
  auto cycle = [this](int step) {
    const QStringList names = workspaceNames();
    const int i = int(names.indexOf(workspace_));
    applyWorkspace(names[(i + step + names.size()) % names.size()]);
  };
  key(QKeySequence(Qt::CTRL | Qt::Key_PageDown), [cycle] { cycle(1); });
  key(QKeySequence(Qt::CTRL | Qt::Key_PageUp), [cycle] { cycle(-1); });
  key(QKeySequence(Qt::Key_N), [this] { toggleSidebar(); });
  key(QKeySequence(Qt::Key_T), [this] { for (auto& t : toolStrips_) if (t) t->setVisible(!t->isVisible()); });
  key(QKeySequence(Qt::Key_Q), [this] { quickFavorites(); });
  key(QKeySequence(Qt::ALT | Qt::Key_Z), [this] {
    if (!view_) return;
    if (ViewArea* a = areas_->areaOf(view_)) if (auto* x = a->findChild<QToolButton*>("xrayBtn")) x->toggle();
  });
  // views: Blender numbers (emulated numpad on Mac keyboards) and the ` pie
  auto setKind = [this](Viewport::ViewKind k) { if (view_) { view_->setViewKind(k); view_->frameAll(); } };
  // views on the numpad (Blender); the number row types values into the command line (MatrixGold), see keyPressEvent
  key(QKeySequence(Qt::KeypadModifier | Qt::Key_1), [=] { setKind(Viewport::ViewKind::Front); });
  key(QKeySequence(Qt::KeypadModifier | Qt::Key_3), [=] { setKind(Viewport::ViewKind::Right); });
  key(QKeySequence(Qt::KeypadModifier | Qt::Key_7), [=] { setKind(Viewport::ViewKind::Top); });
  key(QKeySequence(Qt::KeypadModifier | Qt::Key_5), [=] { setKind(Viewport::ViewKind::Perspective); });
  key(QKeySequence(Qt::Key_QuoteLeft), [=] {
    pie("View", {{"Front  1", [=] { setKind(Viewport::ViewKind::Front); }}, {"Right  3", [=] { setKind(Viewport::ViewKind::Right); }},
                 {"Perspective  5", [=] { setKind(Viewport::ViewKind::Perspective); }}, {"Top  7", [=] { setKind(Viewport::ViewKind::Top); }},
                 {"Frame all", [this] { for (auto* v : views_) v->frameAll(); }}, {"Maximise", [this] { toggleMaximize(); }}});
  });
  key(QKeySequence(Qt::Key_Z), [this] {
    pie("Shading", {{"Wireframe", [this] { runCommand("v_wire"); }}, {"Solid", [this] { runCommand("v_clay"); }},
                    {"Material Preview", [this] { runCommand("v_material"); }}, {"Rendered", [this] { runCommand("v_studio"); }}});
  });
  // MatrixGold hotkeys
  key(QKeySequence(Qt::Key_F5), [this] { editSelected(); });
  key(QKeySequence(Qt::Key_F6), [this] {  // context menu for the selection
    QMenu m;
    const QString id = doc_->selected();
    if (!id.isEmpty()) {
      m.addAction("Edit   F5", this, [this] { editSelected(); });
      m.addAction("Move   G", this, [this] { if (view_) view_->startModal('G'); });
      m.addAction("Rotate   R", this, [this] { if (view_) view_->startModal('R'); });
      m.addAction("Scale   S", this, [this] { if (view_) view_->startModal('S'); });
      m.addAction("Duplicate   ⌘D", this, [this, id] { doc_->duplicateNode(id); });
      m.addAction("Hide   H", this, [this, id] { doc_->setVisible(id, false); });
      m.addAction("Delete   X", this, [this, id] { doc_->removeNode(id); });
      m.addSeparator();
    }
    m.addAction("Add…   ⇧A", this, [this] { addMenuAtCursor(); });
    m.addAction("Show all   ⌥H", this, [this] { for (auto& n : doc_->nodes()) if (!n.visible) doc_->setVisible(qs(n.id), true); });
    m.exec(QCursor::pos());
  });
  key(QKeySequence(Qt::Key_F7), [this] { for (auto* v : views_) v->setGrid(!v->gridOn()); });
  key(QKeySequence(Qt::CTRL | Qt::Key_F1), [this] { runBuilder("mirror", {{"axis", std::string("x")}}); });
  key(QKeySequence(Qt::CTRL | Qt::Key_F2), [this] { runBuilder("mirror", {{"axis", std::string("y")}}); });
  auto selectedNodes = [this] {  // in design order, so inputs come before what uses them
    std::vector<Node> out;
    const QStringList sel = doc_->selection();
    for (auto& n : doc_->nodes()) if (sel.contains(qs(n.id))) out.push_back(n);
    return out;
  };
  key(QKeySequence::Copy, [this, selectedNodes] {
    const auto nodes = selectedNodes();
    if (nodes.empty()) return;
    QApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(Document::toJson(nodes)).toJson(QJsonDocument::Compact)));
    setPrompt(nodes.size() == 1 ? QString("Copied <b>%1</b>: ⌘V to paste").arg(qs(nodes.front().name)) : QString("Copied %1 objects: ⌘V to paste").arg(nodes.size()));
  });
  key(QKeySequence::Paste, [this] {
    auto nodes = Document::fromJson(QJsonDocument::fromJson(QApplication::clipboard()->text().toUtf8()).object());
    std::erase_if(nodes, [](const Node& n) { return !builder(n.type); });
    if (nodes.empty()) return;
    if (nodes.size() == 1) {  // one object: opens as a command, like making it (Esc takes it back)
      auto p = nodes.front().p;
      p.erase("_layer");
      doc_->addNodeWith(nodes.front().type, p, false);
      return;
    }
    for (auto& n : nodes) n.p.erase("_layer");
    doc_->pasteNodes(nodes);
  });
  key(QKeySequence::Cut, [this, selectedNodes] {
    const auto nodes = selectedNodes();
    if (nodes.empty()) return;
    QApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(Document::toJson(nodes)).toJson(QJsonDocument::Compact)));
    doc_->removeNodes(doc_->selection());
  });
  (void)views;
}

// ---------------------------------------------------------------- analysis, reports, exchange

bool MainWindow::waitForCurrentResult(const QString& purpose) {
  if (doc_->resultMatchesNodes()) return true;
  doc_->buildNow();  // Dynamic Power off still builds once for an export / report
  QProgressDialog dlg(QString("Finishing the rebuild before %1…").arg(purpose), "Cancel", 0, 0, this);
  dlg.setWindowModality(Qt::WindowModal);
  dlg.setMinimumDuration(300);
  QEventLoop loop;
  connect(doc_, &Document::evaluated, &loop, [&] { if (doc_->resultMatchesNodes()) loop.quit(); });
  connect(&dlg, &QProgressDialog::canceled, &loop, &QEventLoop::quit);
  loop.exec();
  return doc_->resultMatchesNodes();
}

void MainWindow::clashCheck() {
  if (!waitForCurrentResult("checking")) return;
  // off the UI thread: dense pavé is many booleans. The snapshot keeps the result alive while it runs.
  auto res = doc_->resultPtr();
  QFutureWatcher<ClashReport> watch;
  QProgressDialog dlg("Checking every stone against the metal and each other…", QString(), 0, 0, this);
  dlg.setWindowModality(Qt::WindowModal);
  dlg.setMinimumDuration(400);
  QEventLoop loop;
  connect(&watch, &QFutureWatcher<ClashReport>::finished, &loop, &QEventLoop::quit);
  watch.setFuture(QtConcurrent::run([res] { return findClashes(*res); }));
  if (!watch.isFinished()) loop.exec();
  const ClashReport rep = watch.result();
  dlg.reset();
  auto nameOf = [this](const std::string& id) { Node* n = doc_->node(qs(id)); return (n ? qs(n->name) : qs(id)).toHtmlEscaped(); };
  QStringList lines;
  for (auto& c : rep.metal)
    lines << QString("Stone in <b>%1</b> at (%2, %3, %4) cuts into metal by %5 mm³").arg(nameOf(c.a)).arg(c.at.x, 0, 'f', 2).arg(c.at.y, 0, 'f', 2).arg(c.at.z, 0, 'f', 2).arg(c.volume, 0, 'f', 3);
  for (size_t i = 0; i < rep.gems.size() && i < 30; i++)
    lines << QString("Stones in <b>%1</b> and <b>%2</b> overlap near (%3, %4)").arg(nameOf(rep.gems[i].a), nameOf(rep.gems[i].b)).arg(rep.gems[i].at.x, 0, 'f', 2).arg(rep.gems[i].at.y, 0, 'f', 2);
  if (rep.gems.size() > 30) lines << QString("…and %1 more overlapping pairs").arg(rep.gems.size() - 30);
  const bool hits = !rep.metal.empty() || !rep.gems.empty();
  QString head = QString("Checked %1 stones against all metal and each other.<br><br>").arg(rep.stones);
  QMessageBox box(this);
  box.setWindowTitle("Clash check");
  box.setIcon(hits ? QMessageBox::Warning : QMessageBox::Information);
  box.setText(head + (lines.isEmpty() ? "<b>No clashes.</b> Every stone sits clear of the metal and of the other stones." : lines.join("<br>")));
  box.exec();
}

std::optional<ProductionReport> MainWindow::runProductionCheck(const QString& purpose) {
  if (!waitForCurrentResult(purpose)) return std::nullopt;
  auto res = doc_->resultPtr();
  std::vector<Node> nodes = doc_->nodes();
  const ProductionRules rules = production_->rules();
  QFutureWatcher<ProductionReport> watch;
  QProgressDialog dlg("Checking walls, prongs and stones…", QString(), 0, 0, this);
  dlg.setWindowModality(Qt::WindowModal);
  dlg.setMinimumDuration(400);
  QEventLoop loop;
  connect(&watch, &QFutureWatcher<ProductionReport>::finished, &loop, &QEventLoop::quit);
  watch.setFuture(QtConcurrent::run([res, nodes = std::move(nodes), rules] { return facet::productionCheck(*res, nodes, rules); }));
  if (!watch.isFinished()) loop.exec();
  dlg.reset();
  ProductionReport rep = watch.result();
  checkedFor_ = res;
  production_->setReport(rep, rules);
  refreshStatus();
  return rep;
}

void MainWindow::productionCheck() {
  showPanel("production");
  const auto rep = runProductionCheck("checking");
  if (!rep) return;
  statusBar()->showMessage(QString("Production check: %1 failed, %2 to review, %3 passed").arg(rep->fails()).arg(rep->warnings()).arg(int(rep->checks.size()) - rep->fails() - rep->warnings()), 6000);
}

/** One CSV field: quoted, quotes doubled, and text a spreadsheet would run as a formula made inert. */
static QString csvField(QString v) {
  bool number = false;
  v.toDouble(&number);
  if (!number && !v.isEmpty() && QString("=+-@\t\r").contains(v.front())) v.prepend('\'');
  return '"' + v.replace('"', "\"\"") + '"';
}

void MainWindow::exportGemCsv() {
  if (!waitForCurrentResult("writing the gem report")) return;
  QString f = QFileDialog::getSaveFileName(this, "Gem report", "gem-report.csv", "CSV (*.csv)");
  if (f.isEmpty()) return;
  QSaveFile file(f);
  if (!file.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, "Facet", file.errorString()); return; }
  QTextStream out(&file);
  out << "Object,Stone,Shape,Cut,Length mm,Width mm,Depth mm,Count,Carat each,Carat total\n";
  for (int r = 0; r < gemTable_->rowCount(); r++) {
    QStringList cells;
    for (int c = 0; c < gemTable_->columnCount(); c++) cells << csvField(gemTable_->item(r, c) ? gemTable_->item(r, c)->text() : QString());
    out << cells.join(',') << "\n";
  }
  out.flush();
  if (out.status() != QTextStream::Ok || !file.commit()) { QMessageBox::warning(this, "Facet", "Could not write " + f + ": " + file.errorString()); return; }
  statusBar()->showMessage("Gem report saved: " + f, 5000);
}

void MainWindow::exportObj() {
  if (!waitForCurrentResult("exporting")) return;
  QString base = doc_->path().isEmpty() ? "design" : QFileInfo(doc_->path()).completeBaseName();
  QString f = QFileDialog::getSaveFileName(this, "Export OBJ", base + ".obj", "Wavefront OBJ (*.obj)");
  if (f.isEmpty()) return;
  QSaveFile file(f);
  if (!file.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, "Facet", file.errorString()); return; }
  QTextStream out(&file);
  out << "# Facet export (millimetres). Object names carry the material for KeyShot / Blender.\n";
  size_t base0 = 1;
  int idx = 0;
  for (auto& p : doc_->result().parts) {
    if (p.role != Part::Metal && p.role != Part::Gem) continue;
    QString mat = p.role == Part::Metal ? "Metal_" + qs(metal(p.material).label).replace(' ', '_') : "Gem_" + qs(stone(p.material).label).replace(' ', '_');
    for (auto& fr : p.role == Part::Gem ? p.frames : std::vector<Frame>{Frame{}}) {
      Mesh m = p.role == Part::Gem ? transform(p.mesh, fr) : p.mesh;
      out << "o " << mat << "_" << (++idx) << "\nusemtl " << mat << "\n";
      for (size_t i = 0; i < m.pos.size(); i += 3) out << "v " << m.pos[i] << ' ' << m.pos[i + 1] << ' ' << m.pos[i + 2] << "\n";
      for (size_t t = 0; t < m.tri.size(); t += 3) out << "f " << m.tri[t] + base0 << ' ' << m.tri[t + 1] + base0 << ' ' << m.tri[t + 2] + base0 << "\n";
      base0 += m.pos.size() / 3;
    }
  }
  out.flush();
  if (out.status() != QTextStream::Ok || !file.commit()) { QMessageBox::warning(this, "Facet", "Could not write " + f + ": " + file.errorString()); return; }
  statusBar()->showMessage("Exported " + f, 5000);
}

void MainWindow::importMesh() {
  QString f = QFileDialog::getOpenFileName(this, "Import mesh", {}, "Meshes (*.stl *.obj *.3mf *.3dm)");
  if (!f.isEmpty()) importMeshFile(f);
}
void MainWindow::importMeshFile(const QString& f) {
  QFile file(f);
  if (!file.open(QIODevice::ReadOnly)) { QMessageBox::warning(this, "Facet", file.errorString()); return; }
  if (file.size() > Document::kMaxFileBytes) { QMessageBox::warning(this, "Facet", QString("%1 is too large to import (the limit is %2 MB).").arg(QFileInfo(f).fileName()).arg(Document::kMaxFileBytes >> 20)); return; }
  QString err;
  const std::string data = f.endsWith(".3mf", Qt::CaseInsensitive)   ? Document::meshData3mf(file.readAll(), &err)
                           : f.endsWith(".3dm", Qt::CaseInsensitive) ? Document::meshData3dm(file.readAll(), &err)
                                                                     : Document::meshData(file.readAll(), f.endsWith(".obj", Qt::CaseInsensitive), &err);
  if (data.empty()) { QMessageBox::warning(this, "Facet", QFileInfo(f).fileName() + ": " + err); return; }
  QString id = doc_->addNodeWith("importedMesh", {{"source", QFileInfo(f).fileName().toStdString()}, {"data", data}}, false);
  doc_->renameNode(id, QFileInfo(f).completeBaseName());
}

void MainWindow::techReport() {
  QString base = doc_->path().isEmpty() ? "design" : QFileInfo(doc_->path()).completeBaseName();
  QString f = QFileDialog::getSaveFileName(this, "Tech report", base + "-tech-report.pdf", "PDF (*.pdf)");
  if (f.isEmpty()) return;
  QPdfWriter pdf(f);
  pdf.setPageSize(QPageSize(QPageSize::A4));
  pdf.setResolution(150);
  pdf.setTitle(base + " tech report");
  if (paintTechReport(pdf, base)) statusBar()->showMessage("Tech report saved: " + f, 6000);
}

QStringList MainWindow::addEternity(const EternitySpec& e) {
  auto mk = [](std::string id, std::string type, std::string name, std::map<std::string, Value> over) {
    Node n{std::move(id), type, std::move(name), true, builder(type)->defaults};
    for (auto& [k, v] : over) n.p[k] = v;
    n.p["_group"] = std::string("eternity");  // one group: clicking any part selects the ring
    return n;
  };
  using S = std::string;
  const GemShape& gs = gemShape(e.shape.toStdString());
  const double L = e.stone, W = e.stone / std::max(1.0, gs.ratio);  // the shape's usual proportions (round 1:1, oval 1.4:1…)
  const bool channel = e.setting == "channel";
  // band: just wider than the stones for prongs, with walls for a channel; deep enough to seat the pavilion
  const double bandW = W + (channel ? 1.1 : 0.3), bandH = std::max(1.5, W * (channel ? 0.95 : 0.75));
  const double u0 = e.coverage == "half" ? 0.75 : e.coverage == "threeQuarter" ? 0.625 : 0.0;
  const double u1 = e.coverage == "half" ? 1.25 : e.coverage == "threeQuarter" ? 1.375 : 1.0;
  // the girdle just above the band (prongs hold it), or just under the walls' top in a channel
  const double girdle = channel ? bandH - 0.3 : bandH + 0.15;
  const S metal = e.metal.toStdString();
  std::vector<Node> nodes{
      mk("e1", "ringRail", "Eternity rail", {{"region", e.region.toStdString()}, {"size", e.size}}),
      mk("e2", "profilePlacer", "Eternity profile", {{"rail", S("e1")}, {"profile", S("flat")}, {"width", bandW}, {"height", bandH}}),
      mk("e3", "sweep1", "Eternity band", {{"rail", S("e1")}, {"profiles", S("e2")}, {"metal", metal}}),
      mk("e4", "gemsOnCurve", "Eternity stones", {{"curve", S("e1")}, {"shape", e.shape.toStdString()}, {"L", L}, {"W", W}, {"orient", S("out")}, {"place", S("girdle")},
                                                 {"offset", girdle}, {"gap", channel ? 0.08 : std::clamp(0.12 * W, 0.15, 0.4)}, {"start", u0}, {"end", u1}}),
  };
  if (channel) {
    nodes.push_back(mk("e5", "channelCutter", "Channel", {{"gems", S("e4")}, {"width", 100.0}, {"up", 2.0}, {"depth", 100.0}}));
    nodes.push_back(mk("e6", "boolean", "Eternity band (channel cut)", {{"a", S("e3")}, {"b", S("e5")}, {"op", S("difference")}}));
  } else {
    if (e.setting == "ucut") {
      nodes.push_back(mk("e5", "paveCutter", "U-cut", {{"gems", S("e4")}, {"style", S("scallop")}, {"size", 70.0}, {"depth", bandH * 0.9}}));
      nodes.push_back(mk("e6", "boolean", "Eternity band (U-cut)", {{"a", S("e3")}, {"b", S("e5")}, {"op", S("difference")}}));
    }
    nodes.push_back(mk("e7", "prongPlacer", "Shared prongs", {{"gems", S("e4")}, {"layout", S("shared")}, {"dia", std::clamp(0.36 * W, 0.6, 1.2)}, {"above", 0.35}, {"below", bandH * 0.8}}));
  }
  return doc_->pasteNodes(nodes);
}

int MainWindow::paintGemMap(QPainter& p, const QRect& area) {
  // MatrixGold's Gem Map: every stone marked with its size's key letter on a top and a front view, the key underneath
  struct Size { QString stone, shape, text; int count = 0; double ct = 0; QColor colour; QChar key; };
  std::vector<Size> sizes;
  std::vector<std::pair<V3, int>> marks;  // centre, size index
  std::vector<V3> faces;                   // the table's direction (which view a stone shows in)
  static const QColor palette[] = {QColor(214, 158, 20), QColor(32, 140, 210), QColor(214, 70, 120), QColor(70, 160, 60), QColor(140, 90, 210), QColor(220, 110, 40), QColor(20, 160, 150), QColor(90, 90, 96)};
  for (auto& part : doc_->result().parts) {
    if (part.role != Part::Gem || part.frames.empty()) continue;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (size_t i = 0; i + 2 < part.mesh.pos.size(); i += 3) { x0 = std::min<double>(x0, part.mesh.pos[i]); x1 = std::max<double>(x1, part.mesh.pos[i]); y0 = std::min<double>(y0, part.mesh.pos[i + 1]); y1 = std::max<double>(y1, part.mesh.pos[i + 1]); }
    const double L = y1 - y0, Wd = x1 - x0;
    QString shape = "Round";
    if (auto* nn = doc_->node(qs(part.nodeId))) {
      shape = qs(gemShape(nn->str("shape").empty() ? "round" : nn->str("shape")).label);
      if (nn->type == "customGem") shape = "Custom";
    }
    const QString text = std::fabs(L - Wd) < 0.02 ? QString("%1 mm").arg(L, 0, 'f', 2) : QString("%1 × %2 mm").arg(L, 0, 'f', 2).arg(Wd, 0, 'f', 2);
    const QString stone = qs(facet::stone(part.material).label);
    size_t k = 0;
    while (k < sizes.size() && !(sizes[k].text == text && sizes[k].shape == shape && sizes[k].stone == stone)) k++;
    if (k == sizes.size()) sizes.push_back({stone, shape, text, 0, 0, palette[k % 8], QChar('A' + int(k % 26))});
    sizes[k].count += int(part.frames.size());
    sizes[k].ct += part.weight;
    for (auto& f : part.frames) { marks.push_back({f.o, int(k)}); faces.push_back(f.z); }
  }
  int y = area.top();
  p.setPen(Qt::black);
  p.setFont(QFont("Helvetica", 16, QFont::Bold));
  p.drawText(QRect(area.left(), y, area.width(), 40), Qt::AlignLeft | Qt::AlignVCenter, "Gem Map");
  y += 46;
  if (sizes.empty()) {
    p.setFont(QFont("Helvetica", 10));
    p.drawText(QRect(area.left(), y, area.width(), 30), Qt::AlignLeft, "This design has no stones.");
    return 0;
  }
  const int gap = 20, vw = (area.width() - gap) / 2, vh = vw * 3 / 4;
  const Viewport::ViewKind kinds[2] = {Viewport::ViewKind::Top, Viewport::ViewKind::Front};
  static const char* names[2] = {"Top", "Front"};
  for (int v = 0; v < 2; v++) {
    Viewport shot(doc_);
    if (view_) shot.copySettings(*view_);
    shot.setTool(Viewport::Tool::Select);
    shot.setMarkers({}, {});
    shot.setPrintMode();
    shot.resize(1200, 900);
    shot.setViewKind(kinds[v]);
    shot.frameAll();
    const QImage img = shot.grabFramebuffer();
    const QRect rect(area.left() + v * (vw + gap), y, vw, vh);
    if (!img.isNull()) p.drawImage(rect, img.scaled(rect.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    // the image keeps its 4:3 shape inside the rect: map view pixels onto it the same way
    const double sc = std::min(double(rect.width()) / 1200, double(rect.height()) / 900);
    const QPointF off(rect.left() + (rect.width() - 1200 * sc) / 2, rect.top() + (rect.height() - 900 * sc) / 2);
    const QVector3D eye = shot.cameraEye();
    const double rad = std::clamp(rect.width() / 70.0, 4.0, 9.0);
    std::vector<QPointF> drawn;
    p.setRenderHint(QPainter::Antialiasing);
    std::vector<size_t> order(marks.size());  // nearest first: a stone in front keeps its marker over one behind it
    std::iota(order.begin(), order.end(), 0);
    auto dist = [&](size_t i) { const V3& o = marks[i].first; return (QVector3D(float(o.x), float(o.y), float(o.z)) - eye).length(); };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return dist(a) < dist(b); });
    for (size_t i : order) {
      const V3& o = marks[i].first;
      const QVector3D d = QVector3D(float(o.x), float(o.y), float(o.z)) - eye;
      const QVector3D fz(float(faces[i].x), float(faces[i].y), float(faces[i].z));
      if (QVector3D::dotProduct(d.normalized(), fz) > 0.35f) continue;  // the stone's back is to this view
      const QPointF at = off + shot.screenOf(o) * sc;
      bool covered = false;  // stones seen edge-on line up behind each other: one marker per spot
      for (auto& q : drawn) covered |= QLineF(q, at).length() < rad * 1.7;
      if (covered) continue;
      drawn.push_back(at);
      const Size& sz = sizes[size_t(marks[i].second)];
      p.setPen(QPen(Qt::white, 1.2));
      p.setBrush(sz.colour);
      p.drawEllipse(at, rad, rad);
      p.setPen(Qt::white);
      p.setFont(QFont("Helvetica", std::max(5, int(rad * 0.95)), QFont::Bold));
      p.drawText(QRectF(at.x() - rad, at.y() - rad, 2 * rad, 2 * rad), Qt::AlignCenter, QString(sz.key));
    }
    p.setPen(QColor(60, 60, 60));
    p.setFont(QFont("Helvetica", 8));
    p.drawText(rect.adjusted(6, rect.height() + 2, 0, 24), names[v]);
  }
  y += vh + 34;
  // the key
  const int cols[] = {0, 50, 210, 330, 470, 530, 620};
  p.setFont(QFont("Helvetica", 9, QFont::Bold));
  p.setPen(Qt::black);
  const QStringList heads{"Key", "Stone", "Shape", "Size", "Qty", "ct each", "ct total"};
  const double unit = area.width() / 720.0;
  for (int c = 0; c < 7; c++) p.drawText(QPointF(area.left() + cols[c] * unit, y), heads[c]);
  y += int(22 * unit);
  int total = 0;
  double ct = 0;
  p.setFont(QFont("Helvetica", 9));
  for (auto& sz : sizes) {
    const double r = 7 * unit;
    p.setPen(Qt::NoPen);
    p.setBrush(sz.colour);
    p.drawEllipse(QPointF(area.left() + r, y - r * 0.6), r, r);
    p.setPen(Qt::white);
    p.drawText(QRectF(area.left(), y - r * 1.6, 2 * r, 2 * r), Qt::AlignCenter, QString(sz.key));
    p.setPen(Qt::black);
    const QStringList cells{"", sz.stone, sz.shape, sz.text, QString::number(sz.count), QString::number(sz.ct / std::max(1, sz.count), 'f', 3), QString::number(sz.ct, 'f', 3)};
    for (int c = 1; c < 7; c++) p.drawText(QPointF(area.left() + cols[c] * unit, y), cells[c]);
    y += int(22 * unit);
    total += sz.count;
    ct += sz.ct;
  }
  p.setFont(QFont("Helvetica", 9, QFont::Bold));
  p.drawText(QPointF(area.left() + cols[1] * unit, y + 4), QString("Total: %1 stones, %2 ct").arg(total).arg(ct, 0, 'f', 3));
  return int(sizes.size());
}

void MainWindow::gemMapPdf() {
  const QString base = doc_->path().isEmpty() ? "design" : QFileInfo(doc_->path()).completeBaseName();
  const QString f = QFileDialog::getSaveFileName(this, "Gem Map", base + "-gem-map.pdf", "PDF (*.pdf)");
  if (f.isEmpty()) return;
  QPdfWriter pdf(f);
  pdf.setPageSize(QPageSize(QPageSize::A4));
  pdf.setResolution(150);
  pdf.setTitle(base + " gem map");
  QPainter p(&pdf);
  const int kinds = paintGemMap(p, QRect(0, 0, pdf.width(), pdf.height()));
  p.end();
  statusBar()->showMessage(QString("Gem Map saved (%1 stone size%2): %3").arg(kinds).arg(kinds == 1 ? "" : "s").arg(f), 6000);
}

bool MainWindow::editJobDetails() {
  QDialog dlg(this);
  dlg.setWindowTitle("Job Details");
  dlg.setObjectName("jobDialog");
  auto* form = new QFormLayout(&dlg);
  const QJsonObject j = doc_->job();
  auto line = [&](const char* key, const QString& placeholder) {
    auto* e = new QLineEdit(j[key].toString());
    e->setObjectName(QString("job_") + key);
    e->setPlaceholderText(placeholder);
    e->setMinimumWidth(320);
    return e;
  };
  auto* customer = line("customer", "Who it is for");
  auto* designer = line("designer", "Who is drawing it");
  auto* jobNo = line("jobNo", "Your job or order number");
  auto* finger = line("fingerSize", "e.g. US 6½");
  auto* tags = line("tags", "Comma separated: engagement, halo, oval");
  auto* status = new QComboBox;
  status->setObjectName("job_status");
  for (auto& [name, colour] : jobStatuses()) {
    QPixmap dot(12, 12);
    dot.fill(Qt::transparent);
    QPainter p(&dot);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(colour);
    p.setPen(Qt::NoPen);
    p.drawEllipse(0, 0, 12, 12);
    p.end();
    status->addItem(QIcon(dot), name);
  }
  status->setCurrentIndex(std::max(0, status->findText(j["status"].toString())));
  auto* notes = new QPlainTextEdit(j["notes"].toString());
  notes->setObjectName("job_notes");
  notes->setFixedHeight(90);
  const int t = doc_->cadSeconds();
  auto* time = new QLabel(QString("%1 h %2 min").arg(t / 3600).arg(t / 60 % 60));
  time->setToolTip("Counted by the timer in the status bar while it runs");
  form->addRow("Customer", customer);
  form->addRow("Designer", designer);
  form->addRow("Job number", jobNo);
  form->addRow("Status", status);
  form->addRow("Finger size", finger);
  form->addRow("Tags", tags);
  form->addRow("Notes", notes);
  form->addRow("CAD time", time);
  auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
  connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  form->addRow(bb);
  if (dlg.exec() != QDialog::Accepted) return false;
  QJsonObject out = j;  // keeps cadSeconds and anything a later version adds
  auto put = [&](const char* key, const QString& v) { if (v.trimmed().isEmpty()) out.remove(key); else out[key] = v.trimmed(); };
  put("customer", customer->text());
  put("designer", designer->text());
  put("jobNo", jobNo->text());
  put("fingerSize", finger->text());
  put("tags", tags->text());
  put("notes", notes->toPlainText());
  out["status"] = status->currentText();
  doc_->setJob(out);
  return true;
}

void MainWindow::printReport() {
  QPrinter printer(QPrinter::HighResolution);
  printer.setPageSize(QPageSize(QPageSize::A4));
  const QString base = doc_->path().isEmpty() ? "design" : QFileInfo(doc_->path()).completeBaseName();
  printer.setDocName(base + " tech report");
  QPrintDialog dlg(&printer, this);
  dlg.setWindowTitle("Print Tech Report");
  if (dlg.exec() != QDialog::Accepted) return;
  if (paintTechReport(printer, base)) statusBar()->showMessage("Sent to the printer", 6000);
}

bool MainWindow::paintTechReport(QPagedPaintDevice& pdf, const QString& base) {
  const auto rep = runProductionCheck("writing the report");
  if (!rep) return false;
  const Result& r = doc_->result();
  QPainter p(&pdf);
  const int W = pdf.width();
  int y = 0;
  auto text = [&](const QString& s, int size, bool bold = false, QColor c = Qt::black) {
    QFont fnt("Helvetica", size, bold ? QFont::Bold : QFont::Normal);
    p.setFont(fnt);
    p.setPen(c);
    QRect br = p.boundingRect(QRect(0, y, W, 2000), Qt::TextWordWrap, s);
    if (y + br.height() > pdf.height() && y > 0) { pdf.newPage(); y = 0; }  // the report runs over as many pages as it needs
    p.drawText(QRect(0, y, W, br.height()), Qt::TextWordWrap, s);
    y += br.height() + 6;
  };
  text(base, 20, true);
  text(QString("Facet tech report · %1").arg(QDateTime::currentDateTime().toString("d MMM yyyy, HH:mm")), 9, false, QColor(110, 110, 110));
  {  // the job (File ▸ Job Details)
    const QJsonObject j = doc_->job();
    QStringList parts;
    for (auto [key, label] : std::vector<std::pair<const char*, const char*>>{{"customer", "Customer"}, {"jobNo", "Job"}, {"designer", "Designer"}, {"status", "Status"}, {"fingerSize", "Finger size"}})
      if (!j[key].toString().isEmpty()) parts << QString(label) + ": " + j[key].toString();
    if (const int t = j["cadSeconds"].toInt()) parts << QString("CAD time: %1 h %2 min").arg(t / 3600).arg(t / 60 % 60);
    if (!parts.isEmpty()) text(parts.join("   ·   "), 10);
    if (!j["notes"].toString().isEmpty()) text("Notes: " + j["notes"].toString(), 10);
  }
  y += 10;
  // the four views, drawn off screen: the report doesn't depend on how the window is arranged
  int vw = (W - 20) / 2, vh = vw * 3 / 4;
  const Viewport::ViewKind reportKinds[4] = {Viewport::ViewKind::Top, Viewport::ViewKind::Perspective, Viewport::ViewKind::Front, Viewport::ViewKind::Right};
  for (int i = 0; i < 4; i++) {
    Viewport shot(doc_);
    if (view_) shot.copySettings(*view_);
    shot.setTool(Viewport::Tool::Select);
    shot.setMarkers({}, {});
    shot.setPrintMode();
    shot.resize(1200, 900);
    shot.setViewKind(reportKinds[i]);
    shot.frameAll();
    QImage img = shot.grabFramebuffer();
    QRect rect((i % 2) * (vw + 20), y + (i / 2) * (vh + 30), vw, vh);
    if (!img.isNull()) p.drawImage(rect, img.scaled(rect.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    p.setPen(QColor(60, 60, 60));
    p.setFont(QFont("Helvetica", 8));
    static const char* nm[4] = {"Top", "Perspective", "Front", "Right"};
    p.drawText(rect.adjusted(6, rect.height() + 2, 0, 24), nm[i]);
  }
  y += 2 * (vh + 30) + 10;
  text("Metal", 13, true);
  for (auto& [k, g] : r.stats.gramsByMetal) text(QString("%1: %2 g (%3 dwt)").arg(qs(metal(k).label)).arg(g, 0, 'f', 3).arg(g / GRAMS_PER_DWT, 0, 'f', 2), 10);
  text(QString("Volume %1 mm³ · same design in 14K yellow %2 g · Platinum %3 g · Silver %4 g").arg(r.stats.metalVolume, 0, 'f', 1).arg(r.stats.metalVolume / 1000 * metal("au14y").density, 0, 'f', 2)
           .arg(r.stats.metalVolume / 1000 * metal("pt950").density, 0, 'f', 2).arg(r.stats.metalVolume / 1000 * metal("ag925").density, 0, 'f', 2), 10);
  y += 6;
  text("Stones", 13, true);
  for (int row = 0; row < gemTable_->rowCount(); row++) {
    QStringList cells;
    for (int c = 0; c < gemTable_->columnCount(); c++) cells << (gemTable_->item(row, c) ? gemTable_->item(row, c)->text() : "");
    text(cells.join("  ·  "), 9);
  }
  text(QString("Total %1 stones, %2 ct").arg(r.stats.stones).arg(r.stats.carats, 0, 'f', 3), 10, true);
  for (auto& n : doc_->nodes())
    if (n.type == "ringRail") {
      const SizeSystem& s = sizeSystem(n.str("region"));
      double c = s.toCirc(n.num("size"));
      text(QString("Ring size: %1 %2 · inner Ø %3 mm · circumference %4 mm").arg(qs(s.label)).arg(s.fmt ? qs(s.fmt(n.num("size"))) : QString::number(n.num("size"))).arg(c / PI, 0, 'f', 2).arg(c, 0, 'f', 2), 10);
    }
  const QColor ok(30, 120, 60), bad(180, 40, 30);
  if (!r.stats.hasMetal) text("WARNING: there is no metal in this design.", 10, true, bad);
  else text(r.stats.watertight ? "Metal is a closed (watertight) solid." : "WARNING: the metal is not a closed (watertight) solid.", 10, true, r.stats.watertight ? ok : bad);
  if (!r.stats.errors.empty())
    text(QString("WARNING: %1 step(s) failed and are missing from the metal and stones above. First: %2").arg(r.stats.errors.size()).arg(qs(r.stats.errors.front())), 10, true, bad);
  if (rep) {
    y += 6;
    const ProductionRules rules = production_->rules();
    text(QString("Production check · %1").arg(qs(rules.process)), 13, true);
    text(QString("Limits: wall %1 mm (thin wall from %2 mm²) · prong Ø %3 mm · bead Ø %4 mm · stones %5 mm apart, within %6 mm of metal · shrinkage %7 %")
             .arg(rules.minWall, 0, 'f', 2).arg(rules.minThinArea, 0, 'f', 2).arg(rules.minProng, 0, 'f', 2).arg(rules.minBead, 0, 'f', 2)
             .arg(rules.minStoneGap, 0, 'f', 2).arg(rules.maxStoneLift, 0, 'f', 2).arg(rules.shrinkage, 0, 'f', 1), 8, false, QColor(110, 110, 110));
    const QColor warn(170, 110, 0);
    for (auto& c : rep->checks)
      text(QString("%1  %2: %3").arg(c.level == Check::Pass ? "PASS" : c.level == Check::Warn ? "REVIEW" : "FAIL", qs(c.name), qs(c.detail)), 9, c.level != Check::Pass,
           c.level == Check::Pass ? ok : c.level == Check::Warn ? warn : bad);
    QStringList nc;
    for (auto& n : rep->notChecked) nc << qs(n);
    text("Not checked by Facet (check at the bench): " + nc.join("; ") + ".", 9, false, QColor(110, 110, 110));
  }
  if (r.stats.stones > 0) {  // the Gem Map gets a page of its own
    pdf.newPage();
    paintGemMap(p, QRect(0, 0, W, pdf.height()));
  }
  p.end();
  return true;
}

void MainWindow::refreshHistory() {
  // a guard, not QSignalBlocker: blocking the tree's signals leaves Qt's accessibility row cache stale
  refreshingHistory_ = true;
  const auto& nodes = doc_->nodes();
  // rows: newest at top, like Matrix; a Dynamic Group is one foldable row at its newest member, members under it
  struct Entry { QString group; std::vector<const Node*> members; };
  std::vector<Entry> entries;
  std::map<QString, size_t> groupAt;
  for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {
    const QString g = doc_->groupOf(qs(it->id));
    if (g.isEmpty()) { entries.push_back({{}, {&*it}}); continue; }
    if (!groupAt.count(g)) { groupAt[g] = entries.size(); entries.push_back({g, {}}); }
    entries[groupAt[g]].members.push_back(&*it);
  }
  QString sig;  // the tree's shape: rebuilt only when it changes, otherwise updated in place (no flicker)
  for (auto& e : entries) {
    sig += e.group.isEmpty() ? "N" : "G" + e.group + "[";
    for (auto* n : e.members) sig += qs(n->id) + ",";
    if (!e.group.isEmpty()) sig += "]";
  }
  if (sig != histSig_) {
    histSig_ = sig;
    histItems_.clear();
    histGroups_.clear();
    history_->clear();
    for (auto& e : entries) {
      QTreeWidgetItem* parent = nullptr;
      if (!e.group.isEmpty()) {
        parent = new QTreeWidgetItem(history_);
        parent->setData(0, Qt::UserRole, "group:" + e.group);
        histGroups_[e.group] = parent;
      }
      for (auto* n : e.members) histItems_[qs(n->id)] = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(history_);
      if (parent) parent->setExpanded(!histCollapsed_.contains(e.group));
    }
  }
  for (auto& e : entries) {
    for (auto* n : e.members) {
      auto* item = histItems_.at(qs(n->id));
      item->setText(0, qs(n->name));
      item->setIcon(0, builderIcon(n->type));
      item->setIcon(1, svgIcon(n->visible ? "eye" : "eye-off", n->visible ? QColor() : QColor(110, 110, 118)));
      item->setTextAlignment(1, Qt::AlignCenter);
      item->setToolTip(1, n->visible ? "Hide" : "Show");
      item->setIcon(2, svgIcon("dots-vertical"));
      item->setToolTip(2, "Edit, rename, duplicate, layer, metal, delete…");
      item->setData(0, Qt::UserRole, qs(n->id));
      item->setFlags(item->flags() | Qt::ItemIsEditable);
      QFont f = item->font(0);
      f.setBold(qs(n->id) == doc_->editing());
      item->setFont(0, f);
    }
    if (!e.group.isEmpty()) {
      auto* gi = histGroups_.at(e.group);
      bool anyShown = false;
      for (auto* n : e.members) anyShown |= n->visible;
      gi->setText(0, QString("Group %1  (%2)").arg(e.group.mid(1)).arg(e.members.size()));
      gi->setIcon(0, svgIcon("stack-2"));
      gi->setIcon(1, svgIcon(anyShown ? "eye" : "eye-off", anyShown ? QColor() : QColor(110, 110, 118)));
      gi->setToolTip(1, anyShown ? "Hide the group" : "Show the group");
      gi->setIcon(2, svgIcon("dots-vertical"));
      gi->setToolTip(2, "Select, ungroup, hide, delete the group…");
      gi->setFlags(gi->flags() & ~Qt::ItemIsEditable);
    }
  }
  if (histFilter_) {  // search + All / Selected / Visible
    const QString f = histFilter_->text().trimmed();
    const int mode = histShow_->checkedId();
    for (auto& e : entries) {
      bool anyRow = false;
      for (auto* n : e.members) {
        bool show = f.isEmpty() || qs(n->name).contains(f, Qt::CaseInsensitive);
        if (mode == 1) show = show && doc_->selection().contains(qs(n->id));
        if (mode == 2) show = show && n->visible;
        histItems_.at(qs(n->id))->setHidden(!show);
        anyRow |= show;
      }
      if (!e.group.isEmpty()) histGroups_.at(e.group)->setHidden(!anyRow);
    }
  }
  // select a tick later: rows added and selected in one go make Qt's macOS accessibility read a stale row count
  QTimer::singleShot(0, this, [this] {
    refreshingHistory_ = true;
    const QStringList sel = doc_->selection();
    for (auto& [id, item] : histItems_) item->setSelected(sel.contains(id));
    refreshingHistory_ = false;
  });
  refreshingHistory_ = false;
}

// Blender-style foldable panel: a header line with ▾/▸, the body below. Open/closed is remembered per title.
static QWidget* foldSection(const QString& title, QLayout* body, bool openByDefault) {
  auto* box = new QWidget;
  box->setObjectName("fold");
  auto* v = new QVBoxLayout(box);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(0);
  auto* head = new QPushButton;  // QPushButton: honours text-align: left (QToolButton centres)
  head->setObjectName("foldHead");
  head->setCheckable(true);
  head->setFlat(true);
  head->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  auto* inner = new QWidget;
  inner->setObjectName("foldBody");
  inner->setLayout(body);
  body->setContentsMargins(2, 6, 2, 10);
  const QString key = "ui/fold/" + title;
  const bool open = QSettings().value(key, openByDefault).toBool();
  auto apply = [head, inner, title](bool on) { head->setText(QString(on ? "▾  " : "▸  ") + title); inner->setVisible(on); };
  // parent first, then show: a parentless widget made visible becomes its own window and steals focus
  v->addWidget(head);
  v->addWidget(inner);
  head->setChecked(open);
  apply(open);
  QObject::connect(head, &QPushButton::toggled, head, [apply, key](bool on) { apply(on); QSettings().setValue(key, on); });
  return box;
}

void MainWindow::refreshProperties() {
  auto* page = new QWidget;
  page->setObjectName("propsPage");
  auto* pv = new QVBoxLayout(page);
  pv->setContentsMargins(8, 8, 8, 10);
  pv->setSpacing(8);
  auto* form = new QFormLayout;
  form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  form->setHorizontalSpacing(10);
  form->setVerticalSpacing(6);
  Node* n = doc_->node(doc_->selected());
  const BuilderDef* def = n ? builder(n->type) : nullptr;
  // the command line says what a typed number will change
  if (const ParamDef* pp = n ? primaryParam(*n) : nullptr)
    cmdLine_->setPlaceholderText(QString("type a number for %1 (now %2), or a name and a number (e.g. %3 2.5), or a command")
                                     .arg(qs(pp->label)).arg(n->num(pp->key)).arg(qs(pp->label).split(' ').first().toLower()));
  else cmdLine_->setPlaceholderText("type a command (e.g. ring rail, gem, pipe)");
  if (!n || !def) {
    auto* hint = new QLabel("Nothing selected.\n\nClick an object, or press Shift+A to add one.");
    hint->setWordWrap(true);
    hint->setObjectName("hint");
    hint->setAlignment(Qt::AlignCenter);
    pv->addStretch();
    pv->addWidget(hint);
    pv->addStretch(2);
    props_->setWidget(page);
    return;
  }
  const QString id = qs(n->id);
  const bool editing = doc_->editing() == id;
  auto* bar = new QWidget;  // header: name · ? · Edit (or Style / Accept / Cancel while the command is open)
  bar->setObjectName(editing ? "propHeadOn" : "propHead");
  auto* bl = new QHBoxLayout(bar);
  bl->setContentsMargins(8, 6, 6, 6);
  bl->setSpacing(6);
  const int nSel = int(doc_->selection().size());
  auto* title = new QLabel(nSel > 1 ? QString("%1  <span style='color:#ffc840'>+%2 selected</span>").arg(qs(n->name).toHtmlEscaped()).arg(nSel - 1) : qs(n->name));
  title->setObjectName("propTitle");
  title->setToolTip(qs(def->label));
  title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  bl->addWidget(title, 1);
  auto* help = new QToolButton;
  help->setObjectName("propHelp");
  help->setText("?");
  help->setToolTip("<b>" + qs(def->label) + "</b><br>" + qs(def->prompt).toHtmlEscaped());
  connect(help, &QToolButton::clicked, help, [help] { QToolTip::showText(help->mapToGlobal(QPoint(0, help->height())), help->toolTip(), help); });
  bl->addWidget(help);
  if (editing) {
    auto* style = new QToolButton;
    style->setObjectName("dcBtn");
    style->setText("Style");
    style->setToolTip("Save these settings as a style, or apply a saved one");
    style->setPopupMode(QToolButton::InstantPopup);
    auto* sm = new QMenu(style);
    connect(sm, &QMenu::aboutToShow, this, [this, sm, id, type = n->type] {
      sm->clear();
      sm->addAction("Save current settings as style…", this, [this, id] { saveStyle(id); });
      QSettings st;
      st.beginGroup("styles/" + qs(type));
      const auto names = st.childKeys();
      if (!names.isEmpty()) sm->addSeparator();
      for (auto& nm : names) sm->addAction(nm, this, [this, id, nm] { applyStyle(id, nm); });
    });
    style->setMenu(sm);
    bl->addWidget(style);
    auto* ok = new QPushButton("✓");
    ok->setObjectName("dcAccept");
    ok->setToolTip("Accept (Enter)");
    connect(ok, &QPushButton::clicked, this, [this] { doc_->acceptEdit(); });
    bl->addWidget(ok);
    auto* no = new QPushButton("✕");
    no->setObjectName("dcCancel");
    no->setToolTip("Cancel (Esc): put everything back");
    connect(no, &QPushButton::clicked, this, [this] { escape(); });
    bl->addWidget(no);
  } else {
    auto* ed = new QPushButton("Edit");
    ed->setObjectName("dcEdit");
    ed->setToolTip("Edit this object's settings (F5 or Tab)");
    connect(ed, &QPushButton::clicked, this, &MainWindow::editSelected);
    bl->addWidget(ed);
  }
  pv->addWidget(bar);
  auto later = [this] { QTimer::singleShot(0, this, &MainWindow::refreshProperties); };

  // MatrixGold 4.0 Gem Override: with several stones selected, one set of fields writes to all of them
  {
    QStringList gemIds;
    for (auto& id : doc_->selection()) if (Node* g = doc_->node(id); g && g->p.count("shape") && g->p.count("L") && g->p.count("cut")) gemIds << id;
    if (gemIds.size() >= 2) {
      auto* of = new QFormLayout;
      of->setLabelAlignment(Qt::AlignRight);
      auto common = [&](const std::string& key) -> std::optional<Value> {  // the shared value, or nothing when they differ
        std::optional<Value> v;
        for (auto& id : gemIds) {
          const Value& x = doc_->node(id)->p.at(key);
          if (!v) v = x; else if (!(*v == x)) return std::nullopt;
        }
        return v;
      };
      auto choice = [&](const std::string& key, const QString& label, const std::vector<std::pair<std::string, std::string>>& opts) {
        auto* c = new QComboBox;
        c->setObjectName("gemOverride_" + qs(key));
        const auto cur = common(key);
        if (!cur) c->addItem("(mixed)", QString());
        for (auto& [k, l] : opts) c->addItem(qs(l), qs(k));
        if (cur) c->setCurrentIndex(std::max(0, c->findData(qs(std::get<std::string>(*cur)))));
        connect(c, &QComboBox::activated, this, [this, c, gemIds, key, later] {
          if (c->currentData().toString().isEmpty()) return;
          doc_->setParamOn(gemIds, key, c->currentData().toString().toStdString());
          later();
        });
        of->addRow(label, c);
      };
      auto number = [&](const std::string& key, const QString& label, double mn, double mx, double st, const QString& unit) {
        auto* f = new ScrubField(mn, mx, st, unit);
        f->setObjectName("gemOverride_" + qs(key));
        const auto cur = common(key);
        f->setValue(cur ? std::get<double>(*cur) : doc_->node(gemIds.last())->num(key));
        if (!cur) f->setToolTip("Mixed: a new value sets all of them");
        connect(f, &ScrubField::changed, this, [this, gemIds, key, later](double v, bool live) {
          if (live) return;  // all at once when the drag ends: one undo step
          doc_->setParamOn(gemIds, key, v);
          later();
        });
        of->addRow(label + (cur ? QString() : QString(" ·mixed")), f);
      };
      std::vector<std::pair<std::string, std::string>> shapes, cuts{{"diamond", "Natural (by shape)"}}, stoneOpts;
      for (auto& [k, g] : gemShapes()) shapes.push_back({k, g.label});
      for (auto& c : cutStyles()) cuts.push_back({c.key, c.label});
      for (auto& [k, st] : stones()) stoneOpts.push_back({k, st.label});
      choice("shape", "Shape", shapes);
      choice("cut", "Cut", cuts);
      number("L", "Length", 0.3, 40, 0.01, "mm");
      number("W", "Width", 0.3, 40, 0.01, "mm");
      number("depth", "Depth %", 15, 120, 0.5, "%");
      choice("stone", "Stone", stoneOpts);
      auto* note = new QLabel(QString("Changes all %1 selected stone sets at once.").arg(gemIds.size()));
      note->setObjectName("hint");
      note->setWordWrap(true);
      of->addRow(note);
      pv->addWidget(foldSection(QString("Gem Override  (%1)").arg(gemIds.size()), of, true));
    }
  }

  if (auto pit = n->p.find("_proxy"); pit != n->p.end()) {  // Proxy Gem: this one follows its base
    const QString baseId = qs(std::get<std::string>(pit->second));
    Node* base = doc_->node(baseId);
    auto* row = new QWidget;
    auto* rl = new QHBoxLayout(row);
    rl->setContentsMargins(8, 2, 8, 2);
    auto* t = new QLabel(base ? QString("Follows <b>%1</b> (Proxy Gem): change the base to change this").arg(qs(base->name).toHtmlEscaped()) : QString("Its Proxy Gem base is gone"));
    t->setObjectName("hint");
    t->setWordWrap(true);
    rl->addWidget(t, 1);
    auto* un = new QPushButton("Unlink");
    connect(un, &QPushButton::clicked, this, [this, id = qs(n->id), later] { doc_->unlinkProxy({id}); later(); });
    rl->addWidget(un);
    pv->addWidget(row);
  } else if (const QStringList px = doc_->proxyOf(qs(n->id)); !px.isEmpty()) {
    auto* t = new QLabel(QString("Proxy Gem base: %1 stone set(s) follow this one").arg(px.size()));
    t->setObjectName("hint");
    t->setContentsMargins(8, 2, 8, 2);
    pv->addWidget(t);
  }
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
          lastParam_ = qs(key);
          doc_->setParam(id, key, v, live);
          if (!live && (key == "lineRows" || key == "size")) later();  // shows / hides Row spacing; the ring's ID follows its size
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
        if (hasGem && pd.key == "shape") {  // MatrixGold: a compact Shape list with a picture of each, then the Size List
          const std::string cutNow = n->str("cut") == "pearl" ? "diamond" : n->str("cut");
          auto* sh = new QComboBox;
          sh->setObjectName("gemPick");
          sh->setIconSize(QSize(22, 22));
          for (auto& [k, gs] : gemShapes()) sh->addItem(gemThumb(k, gs.step && cutNow == "rose" ? "diamond" : cutNow), qs(gs.label), qs(k));
          sh->setCurrentIndex(std::max(0, sh->findData(qs(n->str("shape")))));
          connect(sh, &QComboBox::activated, this, [this, id, sh, later](int) {
            std::string v = sh->currentData().toString().toStdString();
            const GemShape& gs = gemShape(v);
            auto [L, W] = gs.presets[gs.presets.size() / 2];
            Node* nn = doc_->node(id);
            if (nn && nn->type == "gemsOnCurve") { L = std::min(L, 3.0); W = L / gs.ratio; }
            doc_->setParam(id, "L", L, true);
            doc_->setParam(id, "W", W, true);
            doc_->setParam(id, "depth", gs.depth, true);
            doc_->setParam(id, "shape", v);
            later();
          });
          form->addRow(qs(pd.label), sh);
          // Size List (Matrix "Preset Gem Size List"): standard sizes for this shape with their real carats
          const GemShape& gs = gemShape(n->str("shape"));
          auto* chart = new QComboBox;
          chart->setObjectName("gemPick");
          chart->addItem("Standard sizes…");
          for (auto [L, W] : gs.presets) {
            double ct = gemTemplate({n->str("cut"), n->str("shape"), L, W, n->num("depth"), n->str("stone")}).carat;
            chart->addItem(L == W ? QString("%1 mm   ·   %2 ct").arg(L, 0, 'f', 2).arg(ct, 0, 'f', 3)
                                  : QString("%1 × %2 mm   ·   %3 ct").arg(L, 0, 'f', 2).arg(W, 0, 'f', 2).arg(ct, 0, 'f', 3),
                           QVariantList{L, W});
          }
          connect(chart, &QComboBox::activated, this, [this, id, chart, later](int i) {
            if (i == 0) return;
            auto lw = chart->itemData(i).toList();
            doc_->setParam(id, "L", lw[0].toDouble(), true);
            doc_->setParam(id, "W", lw[1].toDouble());
            later();
          });
          form->addRow("Size list", chart);
          continue;
        }
        auto* c = new QComboBox;
        if (hasGem && pd.key == "cut") {  // MatrixGold: the Cut list shows each cut, drawn in this stone's shape
          c->setObjectName("gemPick");
          c->setIconSize(QSize(22, 22));
          const std::string shapeNow = n->str("shape").empty() ? "round" : n->str("shape");
          for (auto& [k, label] : pd.options)
            c->addItem(gemThumb(k == "briolette" ? "pear" : shapeNow, k == "diamond" ? (gemShape(shapeNow).step ? "step" : "brilliant") : k), qs(label), qs(k));
        } else
          for (auto& [k, label] : pd.options) c->addItem(qs(label), qs(k));
        c->setCurrentIndex(std::max(0, c->findData(qs(n->str(pd.key)))));
        connect(c, &QComboBox::activated, this, [this, id, c, key = pd.key, type = n->type, later](int) {
          std::string v = c->currentData().toString().toStdString();
          Node* nn = doc_->node(id);
          if (!nn) return;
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
    if (n->type == "ringRail" && pd.key == "size") {  // the ring's inside diameter, typed straight in whatever size system is chosen
      const std::string region = n->str("region");
      const SizeSystem& sys = sizeSystem(region);
      auto* idf = new ScrubField(10, 30, 0.01, "mm");
      idf->setObjectName("ringID");
      idf->setValue(sys.toCirc(n->num("size")) / PI);
      idf->setToolTip("Inner diameter (ID): the finger size follows");
      connect(idf, &ScrubField::changed, this, [this, id = qs(n->id), region](double d, bool live) {
        const SizeSystem& sy = sizeSystem(region);
        lastParam_ = "size";
        doc_->setParam(id, "size", std::clamp(sy.fromCirc(d * PI), sy.min, sy.max), live);
        if (!live) QTimer::singleShot(0, this, &MainWindow::refreshProperties);
      });
      form->addRow("ID (inner Ø)", idf);
    }
  }
  // every value can be changed straight away (Blender): each change is one undo step; F5 / Edit still opens the
  // whole command with its handles in the view
  pv->addWidget(foldSection("Settings", form, true));
  // ---- placement: the gumball's values, editable exactly + layer (every object, Rhino-style); folded by default
  auto* xf = new QFormLayout;
  xf->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
  xf->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  xf->setHorizontalSpacing(10);
  xf->setVerticalSpacing(6);
  {
    double sc;
    bool ident;
    Frame f = nodeXform(*n, sc, ident);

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
      xf->addRow(labels[i], fld);
    }
    auto* layer = new QComboBox;
    for (auto& l : doc_->layers()) layer->addItem(l.name, l.id);
    layer->setCurrentIndex(std::max(0, layer->findData(doc_->layerOf(*n))));
    connect(layer, &QComboBox::activated, this, [this, id, layer](int) { doc_->assignLayer(id, layer->currentData().toString()); });
    xf->addRow("Layer", layer);
  }
  pv->addWidget(foldSection("Placement", xf, false));
  pv->addStretch();
  // fields fit the panel's width instead of the longest choice in a list (no sideways scrolling in a narrow panel)
  for (auto* cb : page->findChildren<QComboBox*>()) {
    cb->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    cb->setMinimumContentsLength(4);
  }
  // labels never push the fields off the panel: at most ~45 % of the width, wrapping onto a second line if needed
  for (QFormLayout* fl : {form, xf})
    for (int r = 0; r < fl->rowCount(); r++)
      if (auto* it = fl->itemAt(r, QFormLayout::LabelRole); it && it->widget())
        if (auto* lab = qobject_cast<QLabel*>(it->widget())) {
          const int natural = lab->fontMetrics().horizontalAdvance(lab->text()) + 4;
          lab->setWordWrap(natural > 112);   // only labels too long for one line wrap
          lab->setMinimumWidth(std::min(natural, 112));
          lab->setMaximumWidth(112);
          lab->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
  props_->setWidget(page);
}

// StyleSheets (Matrix): a command's settings saved by name and applied to any object of the same type
void MainWindow::saveStyle(const QString& id) {
  Node* n = doc_->node(id);
  const BuilderDef* def = n ? builder(n->type) : nullptr;
  if (!def) return;
  bool ok = false;
  const QString name = QInputDialog::getText(this, "Save style", "Style name", QLineEdit::Normal, qs(def->label) + " style", &ok).trimmed();
  if (!ok || name.isEmpty()) return;
  std::map<std::string, Value> keep;
  for (auto& pd : def->params)
    if (pd.kind != PKind::Ref && pd.kind != PKind::RefList && n->p.count(pd.key)) keep[pd.key] = n->p.at(pd.key);
  Node tmp;
  tmp.id = "s";
  tmp.type = n->type;
  tmp.p = keep;
  QSettings st;
  st.setValue("styles/" + qs(n->type) + "/" + name, QJsonDocument(Document::toJson({tmp})).toJson(QJsonDocument::Compact));
  setPrompt(QString("Style <b>%1</b> saved: use it from Style ▾ on any %2").arg(name.toHtmlEscaped(), qs(def->label)));
}
void MainWindow::applyStyle(const QString& id, const QString& name) {
  Node* n = doc_->node(id);
  if (!n) return;
  QSettings st;
  const auto nodes = Document::fromJson(QJsonDocument::fromJson(st.value("styles/" + qs(n->type) + "/" + name).toByteArray()).object());
  if (nodes.empty()) return;
  doc_->setParams(id, nodes.front().p, true);
  refreshProperties();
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
  auto cell = [](QString t, bool bold = false, Qt::Alignment al = Qt::AlignLeft | Qt::AlignVCenter) {
    auto* it = new QTableWidgetItem(t);
    if (bold) { QFont f = it->font(); f.setBold(true); it->setFont(f); }
    it->setTextAlignment(al);
    return it;
  };
  const auto right = Qt::AlignRight | Qt::AlignVCenter;
  // metal weights: what's in the design (bold), then the same volume in every alloy
  const bool priced = prefs::hasPrices();  // Settings ▸ Prices: an estimated value column
  metalTable_->setColumnCount(priced ? 3 : 2);
  metalTable_->setHorizontalHeaderLabels(priced ? QStringList{"Alloy", dwt_ ? "Weight (dwt)" : "Weight (g)", "Value"} : QStringList{"Alloy", dwt_ ? "Weight (dwt)" : "Weight (g)"});
  struct MRow { QString label; std::string key; double grams; };
  std::vector<MRow> rows;
  for (auto& [k, g] : r.stats.gramsByMetal) rows.push_back({qs(metal(k).label) + "  (in design)", k, g});
  rows.push_back({"Volume  " + QString::number(r.stats.metalVolume, 'f', 1) + " mm³", "", -1});
  for (auto& [k, m] : metals()) rows.push_back({qs(m.label), k, r.stats.metalVolume / 1000 * m.density});
  metalTable_->setRowCount(int(rows.size()));
  for (int i = 0; i < int(rows.size()); i++) {
    bool used = rows[i].label.contains("in design");
    metalTable_->setItem(i, 0, cell(rows[i].label, used));
    metalTable_->setItem(i, 1, cell(rows[i].grams < 0 ? QString() : QString::number(dwt_ ? rows[i].grams / GRAMS_PER_DWT : rows[i].grams, 'f', 3), used, right));
    if (priced) metalTable_->setItem(i, 2, cell(rows[i].grams < 0 ? QString() : prefs::money(rows[i].grams * prefs::metalPricePerGram(rows[i].key)), used, right));
  }
  metalTable_->resizeColumnToContents(0);
  // gem report: one row per stone kind per object
  const int gemCols = priced ? 11 : 10;
  gemTable_->setColumnCount(gemCols);
  QStringList heads{"Object", "Stone", "Shape", "Cut", "L mm", "W mm", "D mm", "Qty", "ct each", "ct total"};
  if (priced) heads << "Value";
  gemTable_->setHorizontalHeaderLabels(heads);
  double stonesValue = 0;
  std::vector<QStringList> gemRows;
  QStringList gemIds;  // each row's object: Select picks it in the view
  for (auto& p : r.parts) {
    if (p.role != Part::Gem) continue;
    QString name, shape, cut;
    for (auto& nn : doc_->nodes())
      if (nn.id == p.nodeId) {
        name = qs(nn.name);
        shape = qs(gemShape(nn.str("shape").empty() ? "round" : nn.str("shape")).label);
        cut = qs(cutStyle(resolveCut(nn.str("cut"), nn.str("shape").empty() ? "round" : nn.str("shape"))).label);
        if (nn.type == "customGem") shape = "Custom";
        if (nn.type == "halo") { shape = "Round"; cut = "Brilliant (57)"; }
      }
    double L = 0, Wd = 0, z0 = 1e9, z1 = -1e9;
    for (size_t i = 0; i < p.mesh.pos.size(); i += 3) {
      L = std::max(L, 2.0 * std::fabs(double(p.mesh.pos[i + 1]))); Wd = std::max(Wd, 2.0 * std::fabs(double(p.mesh.pos[i])));
      z0 = std::min(z0, double(p.mesh.pos[i + 2])); z1 = std::max(z1, double(p.mesh.pos[i + 2]));
    }
    gemIds.push_back(qs(p.nodeId));
    gemRows.push_back(QStringList{name, qs(stone(p.material).label), shape, cut, QString::number(L, 'f', 2), QString::number(Wd, 'f', 2), QString::number(z1 - z0, 'f', 2), QString::number(p.count),
                  QString::number(p.weight / std::max(1, p.count), 'f', 3), QString::number(p.weight, 'f', 3)});
    if (priced) { const double v = p.weight * prefs::stonePricePerCarat(p.material); stonesValue += v; gemRows.back() << prefs::money(v); }
  }
  // size the table once, then fill: growing it row by row makes Qt's accessibility layer query missing rows
  const int row = int(gemRows.size());
  gemTable_->setRowCount(row + 1);
  for (int i = 0; i < row; i++)
    for (int k = 0; k < gemCols; k++) {
      gemTable_->setItem(i, k, cell(gemRows[i].value(k), false, k >= 4 ? right : Qt::AlignLeft | Qt::AlignVCenter));
      gemTable_->item(i, k)->setData(Qt::UserRole, gemIds.value(i));
    }
  gemTable_->setItem(row, 0, cell("Total", true));
  gemTable_->setItem(row, 7, cell(QString::number(r.stats.stones), true, right));
  gemTable_->setItem(row, 9, cell(QString::number(r.stats.carats, 'f', 3), true, right));
  if (priced) gemTable_->setItem(row, 10, cell(prefs::money(stonesValue), true, right));
  gemTable_->resizeColumnsToContents();
}

void MainWindow::refreshStatus() {
  const Stats& s = doc_->result().stats;
  QStringList parts;
  for (auto& [k, g] : s.gramsByMetal) parts << QString("%1 <b>%2 g</b>").arg(qs(metal(k).label)).arg(g, 0, 'f', 2);
  parts << QString("<b>%1</b> stone%2 · <b>%3 ct</b>").arg(s.stones).arg(s.stones == 1 ? "" : "s").arg(s.carats, 0, 'f', 2);
  if (prefs::hasPrices()) {  // estimated value from the price list in Settings
    double value = 0;
    for (auto& [k, g] : s.gramsByMetal) value += g * prefs::metalPricePerGram(k);
    for (auto& p : doc_->result().parts) if (p.role == Part::Gem) value += p.weight * prefs::stonePricePerCarat(p.material);
    if (value > 0) parts << QString("≈ <b>%1</b>").arg(prefs::money(value).toHtmlEscaped());
  }
  parts << QString("%1k tris").arg(s.tris / 1000.0, 0, 'f', 1);
  parts << QString("rebuild %1 ms").arg(s.ms, 0, 'f', 0);
  // watertight is a geometry fact, not a production sign-off: walls, prongs and seats are not checked yet
  parts << (!s.hasMetal      ? "<span style='color:#9b9ba3'>no metal yet</span>"
            : s.watertight ? "<span style='color:#7fc97f'>✓ watertight metal</span>"
                           : "<span style='color:#e05a4a'>✗ not watertight</span>");
  if (!s.errors.empty()) parts << QString("<span style='color:#e0a83a'>⚠ %1</span>").arg(qs(s.errors.front()).toHtmlEscaped());
  if (production_ && production_->hasCurrentReport()) {
    const auto& rep = *production_->report();
    parts << (rep.fails()      ? QString("<span style='color:#e05a4a'>production: %1 failed</span>").arg(rep.fails())
              : rep.warnings() ? QString("<span style='color:#e0a83a'>production: %1 to review</span>").arg(rep.warnings())
                               : QString("<span style='color:#7fc97f'>production checks passed</span>"));
  }
  status_->setText(parts.join("   ·   "));
}

void MainWindow::refreshTitle() {
  QString name = doc_->path().isEmpty() ? "Untitled" : QFileInfo(doc_->path()).completeBaseName();
#ifdef Q_OS_MACOS
  setWindowTitle(name + "[*] — Facet");  // unsaved changes: the dot in the window's close button
  setWindowModified(doc_->dirty());
#else
  setWindowTitle(name + (doc_->dirty() ? " •" : "") + " — Facet");
#endif
  setWindowFilePath(doc_->path());
  if (fileLabel_) fileLabel_->setText(name + (doc_->dirty() ? "  •" : ""));
}

bool MainWindow::confirmDiscard() {
  if (!doc_->dirty()) return true;
  auto b = QMessageBox::question(this, "Facet", "Save changes to this design first?", QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
  if (b == QMessageBox::Save) return saveFile(false);
  return b == QMessageBox::Discard;
}
void MainWindow::openFile() {
  QString f = QFileDialog::getOpenFileName(this, "Open design", {}, "Facet design (*.facet)");
  if (!f.isEmpty()) openPath(f);  // keeps this design open unless this window is empty
}
bool MainWindow::saveFile(bool as) {
  QString f = doc_->path();
  if (as || f.isEmpty()) {
    QDir().mkpath(ProjectsPanel::folder());  // new designs go to the projects folder, so they show in Projects
    f = QFileDialog::getSaveFileName(this, "Save design", f.isEmpty() ? ProjectsPanel::folder() + "/design.facet" : f, "Facet design (*.facet)");
  }
  if (f.isEmpty()) return false;
  if (!f.endsWith(".facet")) f += ".facet";
  QString err;
  if (view_) {  // the picture Projects shows
    const QImage shot = view_->grabFramebuffer();
    if (!shot.isNull()) {
      QByteArray png;
      QBuffer buf(&png);
      buf.open(QIODevice::WriteOnly);
      shot.scaled(240, 180, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).copy(0, 0, 240, 180).save(&buf, "PNG");
      doc_->setThumbnail(png);
    }
  }
  if (!doc_->save(f, &err)) { QMessageBox::warning(this, "Facet", err); return false; }
  addRecent(f);
  if (projects_) projects_->refresh();
  return true;
}
void MainWindow::exportStl(bool withGems, bool threeMf) {
  if (!waitForCurrentResult("exporting")) return;
  const Stats& s = doc_->result().stats;
  if (!s.hasMetal && !(withGems && s.stones)) { QMessageBox::information(this, "Facet", "There is no metal to export yet."); return; }
  double scale = 1;
  QString checked;
  if (withGems) {  // for rendering and presentation: only what would make the file wrong
    QStringList issues;
    if (!s.errors.empty()) issues << QString("%1 step(s) failed and will be missing from the file. First: %2").arg(s.errors.size()).arg(qs(s.errors.front()));
    if (s.hasMetal && !s.watertight) issues << "The metal is not one watertight solid yet.";
    if (!issues.isEmpty() && QMessageBox::warning(this, "Facet", issues.join("\n\n") + "\n\nExport anyway?", QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
  } else {  // for the printer or caster: the production check comes first, and its findings before the file
    const auto rep = runProductionCheck("exporting");
    if (!rep) return;
    const ProductionRules rules = production_->rules();
    if (rep->fails() || rep->warnings()) {
      QString list;
      for (auto& c : rep->checks)
        if (c.level != Check::Pass)
          list += QString("<li><b>%1%2</b>: %3</li>").arg(c.level == Check::Fail ? "✗ " : "⚠ ", qs(c.name).toHtmlEscaped(), qs(c.detail).toHtmlEscaped());
      QMessageBox box(rep->fails() ? QMessageBox::Warning : QMessageBox::Information, threeMf ? "Export 3MF for Printing" : "Export STL for Printing",
                      QString("Production check for <b>%1</b>: %2 failed, %3 to review.<ul>%4</ul>")
                          .arg(qs(rules.process).toHtmlEscaped()).arg(rep->fails()).arg(rep->warnings()).arg(list),
                      QMessageBox::Yes | QMessageBox::No, this);
      box.button(QMessageBox::Yes)->setText(rep->fails() ? "Export Anyway" : "Export");
      box.button(QMessageBox::No)->setText("Cancel");
      QAbstractButton* review = box.addButton("Show in Views", QMessageBox::ActionRole);
      box.setDefaultButton(rep->fails() ? QMessageBox::No : QMessageBox::Yes);
      box.exec();
      if (box.clickedButton() == review) { showPanel("production"); return; }
      if (box.clickedButton() != box.button(QMessageBox::Yes)) return;
    }
    scale = 1 + rules.shrinkage / 100;
    checked = rep->fails() ? QString(" · exported with %1 failed check(s)").arg(rep->fails()) : QString(" · production check: %1 to review, rest passed").arg(rep->warnings());
    if (rules.shrinkage > 0) checked += QString(" · scaled +%1 % for shrinkage").arg(rules.shrinkage, 0, 'f', 1);
  }
  QString base = doc_->path().isEmpty() ? "design" : QFileInfo(doc_->path()).completeBaseName();
  const QString ext = threeMf ? ".3mf" : ".stl";
  QString f = QFileDialog::getSaveFileName(this, threeMf ? "Export 3MF" : "Export STL", base + (withGems ? "-with-stones" : "") + ext,
                                           threeMf ? "3MF package (*.3mf)" : "STL mesh (*.stl)");
  if (f.isEmpty()) return;
  if (!f.endsWith(ext, Qt::CaseInsensitive)) f += ext;
  QString err;
  if (!(threeMf ? doc_->export3mf(f, withGems, &err, scale) : doc_->exportStl(f, withGems, &err, scale))) QMessageBox::warning(this, "Facet", err);
  else statusBar()->showMessage("Exported " + f + checked, 8000);
}
void MainWindow::saveImage() {
  QString f = QFileDialog::getSaveFileName(this, "Save image", "render.png", "PNG image (*.png)");
  if (!f.isEmpty()) view_->grabFramebuffer().save(f);
}

void MainWindow::closeEvent(QCloseEvent* e) {
  if (!confirmDiscard()) { e->ignore(); return; }
  storeWorkspace();  // the arrangement is there next time
  windows().removeAll(this);
  e->accept();
}
// ---------------------------------------------------------------- Mac basics: recent designs, drag & drop, guide

QStringList MainWindow::recentFiles() {
  QStringList out;
  for (const QString& f : QSettings().value("recentFiles").toStringList()) if (QFileInfo::exists(f)) out << f;
  return out;
}
void MainWindow::addRecent(const QString& file) {
  if (file.isEmpty()) return;
  QStringList l = QSettings().value("recentFiles").toStringList();
  const QString abs = QFileInfo(file).absoluteFilePath();
  l.removeAll(abs);
  l.prepend(abs);
  while (l.size() > 12) l.removeLast();
  QSettings().setValue("recentFiles", l);
}
void MainWindow::openPath(const QString& file) {
  // a design already open comes to the front; otherwise an untouched empty window takes it, else a new window
  const QString want = QFileInfo(file).absoluteFilePath();
  for (auto& w : windows())
    if (w && !w->document()->path().isEmpty() && QFileInfo(w->document()->path()).absoluteFilePath() == want) { w->raise(); w->activateWindow(); return; }
  MainWindow* target = nullptr;
  for (auto& w : windows())
    if (w && w->document()->nodes().empty() && !w->document()->dirty() && w->document()->path().isEmpty()) { target = w; break; }
  if (!target) target = newWindow();
  QString err;
  if (!target->document()->open(file, &err)) QMessageBox::warning(target, "Facet", QFileInfo(file).fileName() + ": " + err);
  else addRecent(file);
  target->raise();
  target->activateWindow();
}
static bool droppable(const QUrl& u) {
  static const QStringList ext{"facet", "stl", "obj", "3mf", "3dm"};
  return u.isLocalFile() && ext.contains(QFileInfo(u.toLocalFile()).suffix().toLower());
}
void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
  if (e->mimeData()->hasUrls() && std::any_of(e->mimeData()->urls().begin(), e->mimeData()->urls().end(), droppable)) e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* e) {
  // .facet opens as a design; meshes (.stl / .obj / .3mf / .3dm) come into this design, like Import
  for (const QUrl& u : e->mimeData()->urls()) {
    if (!droppable(u)) continue;
    const QString f = u.toLocalFile();
    if (f.endsWith(".facet", Qt::CaseInsensitive)) openPath(f);
    else importMeshFile(f);
  }
  e->acceptProposedAction();
}

void MainWindow::showGuide() {
  auto* d = new QDialog(this);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle("Facet Guide");
  d->resize(760, 820);
  auto* v = new QVBoxLayout(d);
  v->setContentsMargins(0, 0, 0, 0);
  auto* b = new QTextBrowser;
  b->setObjectName("guide");
  b->setStyleSheet("QTextBrowser#guide { background: #ffffff; color: #1d1d1f; border: none; }");
  b->setOpenExternalLinks(true);
  QFile f(":/guide.html");
  b->setHtml(f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString("<p>The guide is missing from this build.</p>"));
  v->addWidget(b);
  d->show();
}

void MainWindow::recoverFiles(const QStringList& files) {
  for (const QString& f : files) {
    MainWindow* target = doc_->nodes().empty() && !doc_->dirty() ? this : MainWindow::newWindow();
    QString err;
    if (!target->document()->openRecovery(f, &err)) QMessageBox::warning(target, "Facet", "Could not recover " + QFileInfo(f).fileName() + ": " + err);
  }
}

void MainWindow::askRecovery() {
  if (pendingRecovery_.isEmpty()) return;
  QMessageBox box(QMessageBox::Warning, "Facet",
                  pendingRecovery_.size() == 1 ? "Facet closed unexpectedly. Recover the design that had unsaved changes?"
                                               : QString("Facet closed unexpectedly. Recover the %1 designs that had unsaved changes?").arg(pendingRecovery_.size()),
                  QMessageBox::NoButton, this);
  auto* recover = box.addButton("Recover", QMessageBox::AcceptRole);
  box.addButton("Discard", QMessageBox::DestructiveRole);
  box.setDefaultButton(recover);
  box.exec();
  const QStringList f = pendingRecovery_;
  pendingRecovery_.clear();
  if (box.clickedButton() == recover) recoverFiles(f);
  else for (const QString& x : f) QFile::remove(x);
}

void MainWindow::showWelcome() {
  // Blender's splash: a picture on top, New File templates on the left, Recent Files on the right; a click
  // anywhere else closes it
  QDialog d(this, Qt::Popup | Qt::FramelessWindowHint);
  d.setObjectName("welcome");
  d.setAttribute(Qt::WA_TranslucentBackground);
  auto* outer = new QVBoxLayout(&d);
  outer->setContentsMargins(0, 0, 0, 0);
  auto* card = new QWidget;
  card->setObjectName("splashCard");
  outer->addWidget(card);
  auto* v = new QVBoxLayout(card);
  v->setContentsMargins(0, 0, 0, 12);
  v->setSpacing(10);
  auto* banner = new QLabel;
  banner->setObjectName("splashBanner");
  QPixmap art(":/splash.png");
  const qreal dpr = devicePixelRatioF();
  art = art.scaled(QSize(520, 240) * dpr, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
  art.setDevicePixelRatio(dpr);
  {  // the name and version on the picture, like Blender's
    QPainter p(&art);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = font();
    f.setPixelSize(26);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(QColor(240, 240, 240));
    p.drawText(QRectF(18, 14, 300, 40), Qt::AlignLeft | Qt::AlignVCenter, "Facet");
    f.setPixelSize(11);
    f.setWeight(QFont::Normal);
    p.setFont(f);
    p.setPen(QColor(170, 170, 170));
    p.drawText(QRectF(18, 44, 300, 18), Qt::AlignLeft | Qt::AlignVCenter, "Jewellery CAD");
    p.drawText(QRectF(0, 240 - 24, 520 - 14, 18), Qt::AlignRight | Qt::AlignVCenter, QApplication::applicationVersion());
  }
  banner->setPixmap(art);
  banner->setFixedSize(520, 240);
  v->addWidget(banner);
  if (!pendingRecovery_.isEmpty()) {  // a crash left unsaved work: say so first, one click either way
    auto* rec = new QWidget;
    rec->setObjectName("splashRecover");
    auto* rh = new QHBoxLayout(rec);
    rh->setContentsMargins(12, 8, 12, 8);
    auto* msg = new QLabel(pendingRecovery_.size() == 1 ? QString("Facet closed unexpectedly. A design had unsaved changes.")
                                                        : QString("Facet closed unexpectedly. %1 designs had unsaved changes.").arg(pendingRecovery_.size()));
    msg->setWordWrap(true);
    rh->addWidget(msg, 1);
    auto* yes = new QPushButton("Recover");
    yes->setObjectName("splashRecoverBtn");
    auto* no = new QPushButton("Discard");
    rh->addWidget(yes);
    rh->addWidget(no);
    connect(yes, &QPushButton::clicked, &d, [this, &d] { d.accept(); const QStringList f = pendingRecovery_; pendingRecovery_.clear(); recoverFiles(f); });
    connect(no, &QPushButton::clicked, &d, [this, rec] { for (const QString& f : pendingRecovery_) QFile::remove(f); pendingRecovery_.clear(); rec->hide(); });
    auto* wrap = new QHBoxLayout;
    wrap->setContentsMargins(16, 0, 16, 0);
    wrap->addWidget(rec);
    v->addLayout(wrap);
  }
  auto* cols = new QHBoxLayout;
  cols->setContentsMargins(16, 0, 16, 0);
  cols->setSpacing(24);
  auto column = [](const QString& title) {
    auto* box = new QVBoxLayout;
    box->setSpacing(1);
    auto* t = new QLabel(title);
    t->setObjectName("splashHeading");
    box->addWidget(t);
    return box;
  };
  auto item = [](const QIcon& icon, const QString& text, const QString& tip) {
    auto* b = new QToolButton;
    b->setObjectName("splashItem");
    b->setIcon(icon);
    b->setText(text);
    b->setToolTip(tip);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setIconSize(QSize(14, 14));
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    return b;
  };
  QVBoxLayout* left = column("New File");
  for (auto [id, label] : std::vector<std::pair<QString, QString>>{{"blank", "General (empty)"}, {"solitaire", "Solitaire Ring"}, {"halo", "Halo Ring"},
                                                                   {"eternity", "Eternity Band"}, {"pendant", "Pear Pendant"}, {"stud", "Stud Earring"}}) {
    auto* b = item(svgIcon(id == "blank" ? "file" : "circle", QColor(200, 200, 200)), label, "Start a new design from this template");
    connect(b, &QToolButton::clicked, &d, [this, &d, id = id] {
      d.accept();
      if (id == "blank") runCommand("new");
      else doc_->newFromTemplate(id.toStdString());
    });
    left->addWidget(b);
  }
  left->addSpacing(6);
  auto* open = item(svgIcon("folder", QColor(200, 200, 200)), "Open…", "Open a .facet design");
  connect(open, &QToolButton::clicked, &d, [this, &d] { d.accept(); openFile(); });
  left->addWidget(open);
  left->addStretch();
  QVBoxLayout* right = column("Recent Files");
  const QStringList rec = recentFiles();
  for (int k = 0; k < std::min<int>(8, int(rec.size())); k++) {
    auto* b = item(svgIcon("file", QColor(200, 200, 200)), QFileInfo(rec[k]).completeBaseName(), rec[k]);
    connect(b, &QToolButton::clicked, &d, [&d, f = rec[k]] { d.accept(); MainWindow::openPath(f); });
    right->addWidget(b);
  }
  if (rec.isEmpty()) {
    auto* none = new QLabel("No recent designs yet");
    none->setObjectName("hint");
    right->addWidget(none);
  }
  right->addStretch();
  cols->addLayout(left, 1);
  cols->addLayout(right, 1);
  v->addLayout(cols);
  // the way of working, chosen once: what this person's hands already know
  auto* habit = new QHBoxLayout;
  habit->setContentsMargins(16, 2, 16, 0);
  auto* hl = new QLabel("I'm used to");
  hl->setObjectName("hint");
  habit->addWidget(hl);
  auto* used = new QComboBox;
  used->setObjectName("splashHabit");
  used->addItem("Blender (single keys)", "blender");
  used->addItem("Matrix 9 / Rhino (type commands, Windows keyboard)", "matrix9");
  used->addItem("MatrixGold (ribbon, Dynamic Commands)", "blender");
  used->setCurrentIndex(QSettings().value("prefs/keyboard", "blender").toString() == "matrix9" ? 1 : 0);
  habit->addWidget(used, 1);
  auto* m9guide = item({}, "Coming from Matrix 9", "Every Matrix 9 command and where it is in Facet");
  m9guide->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  m9guide->setVisible(used->currentData() == "matrix9");
  habit->addWidget(m9guide);
  connect(used, &QComboBox::activated, &d, [this, used, m9guide] {
    QSettings().setValue("prefs/keyboard", used->currentData());
    if (used->currentData() == "matrix9") QSettings().setValue("prefs/windowsKeys", true);
    m9guide->setVisible(used->currentData() == "matrix9");
    for (auto& w : windows()) if (w) w->applySettings();
  });
  connect(m9guide, &QToolButton::clicked, &d, [this, &d] { d.accept(); showMatrix9Guide(); });
  v->addLayout(habit);
  auto* foot = new QHBoxLayout;
  foot->setContentsMargins(16, 4, 16, 0);
  auto* again = new QCheckBox("Show at startup");
  again->setChecked(QSettings().value("prefs/showWelcome", true).toBool());
  connect(again, &QCheckBox::toggled, &d, [](bool on) { QSettings().setValue("prefs/showWelcome", on); });
  foot->addWidget(again);
  foot->addStretch();
  auto* guide = item({}, "Facet Guide", "How Facet works: Blender's keys, MatrixGold's tools");
  guide->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  connect(guide, &QToolButton::clicked, &d, [this, &d] { d.accept(); showGuide(); });
  foot->addWidget(guide);
  v->addLayout(foot);
  d.adjustSize();
  d.move(geometry().center() - QPoint(d.width() / 2, d.height() / 2));
  d.exec();
}

bool MainWindow::eventFilter(QObject* o, QEvent* e) {
  if (o == cmdLine_ && e->type() == QEvent::KeyPress) {
    const int k = static_cast<QKeyEvent*>(e)->key();
    if (k == Qt::Key_Return || k == Qt::Key_Enter) {  // run what was typed; the key goes no further (it would finish the command it started)
      emit cmdLine_->returnPressed();
      return true;
    }
  }
  if (history_ && o == history_->viewport() && e->type() == QEvent::Leave) for (auto* v : views_) v->setHover({});
  // a ribbon command dragged onto Quick Commands (MatrixGold's way of building your own panel)
  if (auto* b = qobject_cast<QToolButton*>(o); b && b->objectName() == "rowCmd") {
    if (e->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(e)->button() == Qt::LeftButton) dragFrom_ = static_cast<QMouseEvent*>(e)->pos();
    else if (e->type() == QEvent::MouseMove && (static_cast<QMouseEvent*>(e)->buttons() & Qt::LeftButton) &&
             (static_cast<QMouseEvent*>(e)->pos() - dragFrom_).manhattanLength() > QApplication::startDragDistance() * 2) {
      auto* drag = new QDrag(b);
      auto* md = new QMimeData;
      md->setData(kCommandMime, b->property("cmdId").toString().toUtf8());
      drag->setMimeData(md);
      drag->setPixmap(b->icon().pixmap(32, 32));
      b->setDown(false);
      drag->exec(Qt::CopyAction);
      return true;
    }
  }
  return QMainWindow::eventFilter(o, e);
}

void MainWindow::openCommandLine() {
  cmdLine_->show();
  cmdLine_->setFocus();
}

void MainWindow::keyPressEvent(QKeyEvent* e) {
  if (e->key() == Qt::Key_Escape) { escape(); return; }
  if (matrix9Key(e)) return;
  if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { finishCommand(); return; }
  if (e->key() == Qt::Key_F5) { editSelected(); return; }
  if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && !doc_->selection().isEmpty()) { doc_->removeNodes(doc_->selection()); return; }
  // the command line stays out of the way: / opens it (type "pipe", "size 9"); a number typed while something is
  // selected or a command runs goes straight in as its value ("9" Enter = finger size 9). Other keys never open it.
  const QString t = e->text();
  if (!(e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier)) && t.size() == 1) {
    if (t == "/") { openCommandLine(); return; }
    const bool number = t[0].isDigit() || t == "." || t == "-";
    if (number && (pending_ || !doc_->selection().isEmpty() || !doc_->editing().isEmpty())) {
      openCommandLine();
      cmdLine_->insert(t);
      return;
    }
  }
  QMainWindow::keyPressEvent(e);
}

RenderWindow* MainWindow::openRender() {
  if (!renderWin_) {
    renderWin_ = new RenderWindow(
        [this] {
          Viewport* v = workspace_ == "Render" && studio_ ? studio_->view() : view_;  // the studio's camera is the one that renders
          const QVector3D e = v->cameraEye(), t = v->cameraTarget();
          return std::tuple<facet::V3, facet::V3, double, double>{{e.x(), e.y(), e.z()}, {t.x(), t.y(), t.z()}, double(v->width()) / std::max(1, v->height()), v->fovY()};
        },
        [this]() -> const facet::Result* { return &doc_->result(); }, this);
    renderWin_->setAttribute(Qt::WA_DeleteOnClose);
  }
  renderWin_->reloadSettings();  // the Render workspace's choices
  renderWin_->show();
  renderWin_->raise();
  renderWin_->activateWindow();
  return renderWin_;
}

void MainWindow::noteRecent(const QString& id) {
  QStringList r = QSettings().value("recentCommands").toStringList();
  r.removeAll(id);
  r.prepend(id);
  while (r.size() > 15) r.removeLast();
  QSettings().setValue("recentCommands", r);
  for (auto& w : windows()) if (w && w->recentPanel_) w->recentPanel_->show(w->cmds_, r);
}
