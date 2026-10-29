// Blender's interface around MatrixGold's functions: the top bar, the 3D view's header / toolbar / gizmo / sidebar,
// the area headers of the Outliner and Properties editors, Quick Favorites and the status bar's mouse hints.
#include <QAbstractButton>
#include <QEvent>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStringListModel>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include "Areas.h"
#include "BlenderUI.h"
#include "Document.h"
#include "Icons.h"
#include "LayersPanel.h"
#include "MainWindow.h"

using namespace facet;

namespace {
QToolButton* headerButton(const QString& name, const QIcon& icon, const QString& text, const QString& tip) {
  auto* b = new QToolButton;
  b->setObjectName(name);
  if (!icon.isNull()) b->setIcon(icon);
  if (!text.isEmpty()) b->setText(text);
  b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : icon.isNull() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
  b->setIconSize(QSize(16, 16));
  b->setToolTip(tip);
  return b;
}
QToolButton* menuButtonFor(QMenu* m, const QString& text) {
  auto* b = headerButton("headerMenu", {}, text, {});
  b->setMenu(m);
  b->setPopupMode(QToolButton::InstantPopup);
  return b;
}
}  // namespace

// ---------------------------------------------------------------- top bar

void MainWindow::buildTopBar() {
  topBar_ = new QWidget;
  topBar_->setObjectName("topBar");
  auto* h = new QHBoxLayout(topBar_);
  h->setContentsMargins(6, 2, 6, 2);
  h->setSpacing(2);
  // Blender's logo menu: about, splash, settings
  auto* logo = headerButton("logoBtn", svgIcon("facet-mark", QColor(212, 179, 90)), {}, "Facet");
  logo->setPopupMode(QToolButton::InstantPopup);
  auto* lm = new QMenu(logo);
  lm->addAction("Splash Screen", this, [this] { showWelcome(); });
  lm->addAction("Facet Guide", this, [this] { showGuide(); });
  logo->setMenu(lm);
  h->addWidget(logo);
  topMenus_ = new QHBoxLayout;
  topMenus_->setSpacing(0);
  h->addLayout(topMenus_);
  h->addSpacing(10);
  wsSlot_ = new QHBoxLayout;  // the workspace tabs land here once they exist
  h->addLayout(wsSlot_);
  h->addStretch(1);
  // F3 search: every command by name
  auto* search = new QLineEdit;
  search->setObjectName("topSearch");
  search->setPlaceholderText("Search   F3");
  search->setClearButtonEnabled(true);
  search->addAction(svgIcon("search", QColor(140, 140, 140)), QLineEdit::LeadingPosition);
  search->setFixedWidth(190);
  QStringList names;
  for (auto& c : cmds_) names << c.label;
  names.removeDuplicates();
  auto* comp = new QCompleter(names, search);
  comp->setCaseSensitivity(Qt::CaseInsensitive);
  comp->setFilterMode(Qt::MatchContains);
  search->setCompleter(comp);
  auto run = [this, search](const QString& text) {
    for (auto& c : cmds_)
      if (c.label.compare(text, Qt::CaseInsensitive) == 0) { search->clear(); runCommand(c.id); return; }
  };
  connect(comp, QOverload<const QString&>::of(&QCompleter::activated), this, run);
  connect(search, &QLineEdit::returnPressed, this, [search, run] { run(search->text()); });
  h->addWidget(search);
  h->addSpacing(8);
  topRight_ = new QHBoxLayout;  // Blender's Scene / View Layer place: the design's name and its CAD timer
  topRight_->setSpacing(4);
  h->addLayout(topRight_);
}

// ---------------------------------------------------------------- Outliner / Properties headers

QWidget* MainWindow::areaHeader(const QString& kind) {
  auto* head = new QWidget;
  head->setObjectName("areaHeader");
  auto* h = new QHBoxLayout(head);
  h->setContentsMargins(4, 2, 6, 2);
  h->setSpacing(4);
  if (kind == "outliner") {
    // Blender's Outliner display mode: the design's steps (MatrixGold's Dynamic Commands) or its layers (collections)
    auto* mode = headerButton("editorType", svgIcon("list-tree", QColor(210, 210, 210)), "Dynamic Commands", "Outliner: the design's steps, or its layers");
    mode->setPopupMode(QToolButton::InstantPopup);
    auto* m = new QMenu(mode);
    m->addAction(svgIcon("list-tree"), "Dynamic Commands", this, [this, mode] { outlinerStack_->setCurrentIndex(0); mode->setText("Dynamic Commands"); });
    m->addAction(svgIcon("stack-2"), "Layers", this, [this, mode] { outlinerStack_->setCurrentIndex(1); mode->setText("Layers"); });
    m->addAction(svgIcon("folder"), "Projects", this, [this, mode] { outlinerStack_->setCurrentIndex(2); mode->setText("Projects"); projects_->refresh(); });
    mode->setMenu(m);
    h->addWidget(mode);
    h->addStretch();
    histFilter_->setParent(head);
    histFilter_->setFixedWidth(120);
    h->addWidget(histFilter_);
    // Blender's filter funnel: show all steps, only the selected, or only the visible
    auto* filter = headerButton("headerDrop", svgIcon("filter", QColor(210, 210, 210)), {}, "Show all, the selected or the visible steps");
    filter->setPopupMode(QToolButton::InstantPopup);
    auto* fm = new QMenu(filter);
    auto* ag = new QActionGroup(fm);
    const char* names[3] = {"All", "Selected", "Visible"};
    for (int i = 0; i < 3; i++) {
      auto* a = fm->addAction(names[i], this, [this, i] { histShow_->button(i)->setChecked(true); refreshHistory(); });
      a->setCheckable(true);
      a->setChecked(i == 0);
      ag->addAction(a);
    }
    filter->setMenu(fm);
    h->addWidget(filter);
    return head;
  } else {
    auto* icon = new QLabel;
    icon->setPixmap(svgIcon("adjustments", QColor(210, 210, 210)).pixmap(16, 16));
    h->addWidget(icon);
    auto* t = new QLabel("Properties");
    t->setObjectName("areaTitle");
    h->addWidget(t);
  }
  h->addStretch();
  return head;
}

// ---------------------------------------------------------------- the 3D view

void MainWindow::decorateArea(ViewArea* a) {
  Viewport* v = a->view();
  QHBoxLayout* bar = a->headerBar();
  if (bar->count()) return;  // already done
  // mode: Object Mode, or Edit Mode = the selected object's Dynamic Command open (Tab, F5)
  auto* mode = new QComboBox;
  mode->setObjectName("modeBox");
  mode->addItem(svgIcon("box"), "Object Mode");
  mode->addItem(svgIcon("adjustments"), "Edit Mode");
  mode->setToolTip("Edit Mode opens the selected object's command with its handles (Tab or F5); Object Mode accepts it");
  auto syncMode = [this, mode] { QSignalBlocker b(mode); mode->setCurrentIndex(doc_->editing().isEmpty() ? 0 : 1); };
  connect(doc_, &Document::editChanged, mode, syncMode);
  connect(mode, &QComboBox::activated, this, [this, syncMode](int i) {
    if (i == 1 && doc_->editing().isEmpty()) editSelected();
    else if (i == 0 && !doc_->editing().isEmpty()) doc_->acceptEdit();
    syncMode();
  });
  bar->addWidget(mode);
  bar->addSpacing(4);
  // View / Select / Add / Object; in a narrow view they fold into one ≡ menu (Blender's collapsed menus) instead
  // of squeezing into "S…t"
  std::vector<QToolButton*> menus;
  auto* burger = headerButton("headerMenu", svgIcon("dots-vertical", QColor(220, 220, 220)), {}, "Menus: View, Select, Add, Object");
  burger->setPopupMode(QToolButton::InstantPopup);
  auto* all = new QMenu(burger);
  for (auto [m, t] : std::vector<std::pair<QMenu*, const char*>>{{viewMenu_, "View"}, {selectMenu_, "Select"}, {addMenu_, "Add"}, {objectMenu_, "Object"}})
    if (m) {
      auto* b = menuButtonFor(m, t);
      bar->addWidget(b);
      menus.push_back(b);
      all->addMenu(m)->setText(t);
    }
  burger->setMenu(all);
  burger->hide();
  bar->addWidget(burger);
  struct Fold : QObject {
    std::vector<QToolButton*> menus;
    QToolButton* burger;
    QWidget* mode;
    QToolButton* snap = nullptr;
    QWidget* centre = nullptr;
    bool eventFilter(QObject* o, QEvent* e) override {
      if (e->type() == QEvent::Resize) {
        const int w = static_cast<QWidget*>(o)->width();
        const bool narrow = w < 900;
        for (auto* b : menus) b->setVisible(!narrow);
        burger->setVisible(narrow);
        const bool compact = w < 760;  // half a laptop screen: the mode box shows its icon, Snap its magnet only
        mode->setMaximumWidth(compact ? 44 : QWIDGETSIZE_MAX);
        if (snap) snap->setToolButtonStyle(compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
        if (centre && centre->parentWidget()) {
          QWidget *head = centre->parentWidget(), *c = centre;
          c->adjustSize();
          QMetaObject::invokeMethod(c, [c, head] {  // after the header has its new width
            c->move((head->width() - c->width()) / 2, (head->height() - c->height()) / 2);
            c->show();
            c->raise();
          }, Qt::QueuedConnection);
        }
      }
      return false;
    }
  };
  auto* fold = new Fold;
  fold->menus = menus;
  fold->burger = burger;
  fold->mode = mode;
  fold->setParent(a);
  a->installEventFilter(fold);
  bar->addStretch(1);
  // snapping (Blender's magnet) and the gumball (Blender's gizmos): one group kept at the header's true centre
  auto* centre = new QWidget;
  centre->setObjectName("headerCentre");
  auto* cl = new QHBoxLayout(centre);
  cl->setContentsMargins(0, 0, 0, 0);
  cl->setSpacing(0);
  auto* magnet = headerButton("headerToggle", svgIcon("magnet", QColor(220, 220, 220)), {}, "Snap to objects (ends, middles, centres, gems…)");
  magnet->setCheckable(true);
  magnet->setChecked(osnapBtn_->isChecked());
  connect(magnet, &QToolButton::toggled, osnapBtn_, &QAbstractButton::setChecked);
  connect(osnapBtn_, &QAbstractButton::toggled, magnet, &QToolButton::setChecked);
  magnet->setText("Snap");
  magnet->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  magnet->setProperty("pill", "left");
  fold->snap = magnet;
  cl->addWidget(magnet);
  auto* snapMore = menuButtonFor(snapMenu_, {});
  snapMore->setObjectName("headerPillDrop");  // joined to the magnet, like Blender's snap target menu
  snapMore->setToolTip("Snapping: which points (centre, origin, ends, gems…), the grid, ortho, SmartTrack, project");
  cl->addWidget(snapMore);
  cl->addSpacing(6);
  auto* gizmo = headerButton("headerToggle", svgIcon("arrows-move", QColor(220, 220, 220)), {}, "Gumball: move / rotate / scale handles on the selection");
  gizmo->setCheckable(true);
  gizmo->setChecked(gumballBtn_->isChecked());
  connect(gizmo, &QToolButton::toggled, gumballBtn_, &QAbstractButton::setChecked);
  connect(gumballBtn_, &QAbstractButton::toggled, gizmo, &QToolButton::setChecked);
  cl->addWidget(gizmo);
  centre->setParent(bar->parentWidget());  // placed by hand at the centre (see Fold below), not in the row
  fold->centre = centre;
  bar->addStretch(1);
  // overlays, X-ray and Blender's four shading buttons (this view only, like Blender)
  auto* ov = menuButtonFor(overlayMenu_, {});
  ov->setObjectName("headerDrop");
  ov->setIcon(svgIcon("layers-intersect", QColor(220, 220, 220)));
  ov->setToolButtonStyle(Qt::ToolButtonIconOnly);
  ov->setToolTip("Overlays: gems as wireframe, gem labels and guides, sizes, grid");
  bar->addWidget(ov);
  auto* xray = headerButton("headerToggle", svgIcon("x-ray", QColor(220, 220, 220)), {}, "X-Ray: see through the metal (Alt+Z)");
  xray->setObjectName("xrayBtn");
  xray->setCheckable(true);
  bar->addWidget(xray);
  bar->addSpacing(4);
  auto* shades = new QButtonGroup(a);
  const std::pair<Viewport::Shading, const char*> modes[4] = {{Viewport::Shading::Wireframe, "Wireframe: the metal as its edges"},
                                                              {Viewport::Shading::Clay, "Solid: matte, to judge the form"},
                                                              {Viewport::Shading::Material, "Material Preview: polished metal and stones"},
                                                              {Viewport::Shading::Studio, "Rendered: the studio look (F12 renders a photo)"}};
  auto* shadeBox = new QWidget;
  shadeBox->setObjectName("shadeGroup");
  auto* sh = new QHBoxLayout(shadeBox);
  sh->setContentsMargins(0, 0, 0, 0);
  sh->setSpacing(0);
  for (int i = 0; i < 4; i++) {
    auto* b = headerButton("shadeBtn", shadingIcon(i), {}, modes[i].second);
    b->setCheckable(true);
    b->setProperty("pos", i == 0 ? "first" : i == 3 ? "last" : "mid");
    shades->addButton(b, i);
    sh->addWidget(b);
  }
  bar->addWidget(shadeBox);
  auto syncShade = [v, shades, xray] {
    const auto s = v->shading();
    const int i = s == Viewport::Shading::Wireframe ? 0 : s == Viewport::Shading::Clay ? 1 : s == Viewport::Shading::Studio ? 3 : 2;
    if (s != Viewport::Shading::Ghosted) shades->button(i)->setChecked(true);
    QSignalBlocker b(xray);
    xray->setChecked(s == Viewport::Shading::Ghosted);
  };
  syncShade();
  connect(shades, &QButtonGroup::idClicked, a, [v, modes, xray](int i) { QSignalBlocker b(xray); xray->setChecked(false); v->setShading(modes[i].first); });
  connect(xray, &QToolButton::toggled, a, [v, shades, modes](bool on) { v->setShading(on ? Viewport::Shading::Ghosted : modes[std::max(0, shades->checkedId())].first); });
  // the toolbar, the view's name, the navigation gizmo
  auto modal = [this, v](char k) { return [this, v, k] { setActiveView(v); if (!v->startModal(k)) setPrompt("Select an object first (click it), then use Move / Rotate / Scale"); }; };
  std::vector<ToolStrip::Tool> tools{
      {"select", "Select", "pointer", "Click to select · Shift-click adds · ⌘-drag for a box", [this] { cancelCommand(); }, false},
      {"move", "Move", "arrows-move", "G · then X / Y / Z, or type a distance", modal('G'), true},
      {"rotate", "Rotate", "rotate", "R · then X / Y / Z, or type degrees", modal('R'), false},
      {"scale", "Scale", "resize", "S · or type a factor", modal('S'), false},
      {"drawnCurve", "Curve", "vector-spline", "Click points for a smooth curve", [this] { runCommand("drawnCurve"); }, true},
      {"polyline", "Polyline", "line", "Click points for straight segments", [this] { runCommand("polyline"); }, false},
      {"circle", "Circle", "circle", "Click the centre, then the radius", [this] { runCommand("circle"); }, false},
      {"gemsOnSurface", "Gems on Surface", "diamond", "Click on the metal where each stone goes", [this] { runCommand("gemsOnSurface"); }, true},
      {"measure", "Measure", "ruler-measure", "Click two points for the distance", [this] { runCommand("measure"); }, true},
      {"thickness", "Thickness", "ruler-2", "Click on the metal for its wall thickness", [this] { runCommand("thickness"); }, false},
      {"dimLinear", "Dimension", "dim-linear", "Click two points, then where the dimension goes", [this] { runCommand("dimLinear"); }, false},
  };
  auto* strip = new ToolStrip(tools);
  toolStrips_.push_back(strip);
  a->addOverlay(strip, Qt::AlignTop | Qt::AlignLeft, QPoint(6, 6));
  auto* info = new ViewInfo;
  viewInfos_.push_back(info);
  a->addOverlay(info, Qt::AlignTop | Qt::AlignLeft, QPoint(54, 8));
  a->addOverlay(new NavGizmo(v), Qt::AlignTop | Qt::AlignRight, QPoint(10, 8));
  auto* banner = new CommandBanner;  // what the command in progress needs, with Done / Cancel
  banners_.push_back(banner);
  a->addOverlay(banner, Qt::AlignTop | Qt::AlignHCenter, QPoint(0, 10));
  banner->hide();
  if (!bannerTimer_.isSingleShot()) {
    bannerTimer_.setSingleShot(true);
    connect(&bannerTimer_, &QTimer::timeout, this, [this] { for (auto& b : banners_) if (b) b->hide(); });
  }
  connect(v, &Viewport::cameraChanged, this, &MainWindow::refreshViewInfo);
  // the N sidebar: the first view has it open, like Blender's default with an add-on's tab chosen
  auto* side = new SideBar;
  fillSidebar(side);
  side->setVisible(areas_->areas().empty() || areas_->areas().front() == a ? QSettings().value("ui/sidebar", true).toBool() : false);
  a->setSidebar(side);
  // a small tab on the view's edge brings a closed sidebar back (N and dragging the edge do the same)
  auto* handle = new QToolButton;
  handle->setObjectName("sideHandle");
  handle->setCursor(Qt::PointingHandCursor);
  auto syncHandle = [handle, side] {
    // Blender: an open sidebar is closed by dragging its edge (or N); only a closed one shows a small ‹ tab
    handle->setText("‹");
    handle->setToolTip("Show the sidebar: every jewellery command (N, or drag the edge)");
    handle->setVisible(side->isHidden());  // isHidden: right before the window is first shown too
  };
  syncHandle();
  connect(handle, &QToolButton::clicked, this, [this, a, side, syncHandle] {
    side->setVisible(side->isHidden());
    if (areas_->areas().front() == a) QSettings().setValue("ui/sidebar", !side->isHidden());
    syncHandle();
    a->relayoutOverlays();
  });
  side->setProperty("handle", QVariant::fromValue<QObject*>(handle));
  a->addOverlay(handle, Qt::AlignTop | Qt::AlignRight, QPoint(0, 230));
  syncHandle();  // addOverlay shows it: only a closed sidebar keeps the tab
  refreshViewInfo();
}

void MainWindow::fillSidebar(SideBar* bar) {
  // every MatrixGold command, by its category, as Blender add-on panels (one panel per group of commands)
  static const std::vector<std::pair<QString, QString>> tabs{{"Curve", "Curve"}, {"Surface", "Surface"}, {"Solid", "Solid"}, {"Tools", "Rings"},
                                                              {"Gems", "Gems"}, {"Settings", "Settings"}, {"Cutters", "Cutters"},
                                                              {"Transform", "Transform"}, {"Mesh", "Mesh"}, {"Analyze", "Measure"}};
  for (auto& [tab, title] : tabs) {
    QVBoxLayout* page = bar->addPage(title);
    QStringList groups;
    for (auto& c : cmds_) if ((c.tab == tab || (tab == "Analyze" && c.tab == "Dimension")) && !groups.contains(c.group)) groups << c.group;
    for (auto& g : groups) {
      auto* body = new QWidget;
      auto* bl = new QVBoxLayout(body);
      bl->setContentsMargins(6, 2, 6, 6);
      bl->setSpacing(2);
      for (auto& c : cmds_) {
        if (c.group != g || !(c.tab == tab || (tab == "Analyze" && c.tab == "Dimension"))) continue;
        auto* b = new QPushButton(c.icon, c.label);
        b->setObjectName("sideCmd");
        b->setProperty("cmdId", c.id);
        b->setIconSize(QSize(24, 24));  // rendered icons need the room to read
        b->setToolTip("<b>" + c.label + "</b>" + (c.dynamic ? " ⚡" : "") + "<br>" + c.tip);
        connect(b, &QPushButton::clicked, this, [this, id = c.id] { runCommand(id); });
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(b, &QWidget::customContextMenuRequested, this, [this, b, id = c.id](QPoint pt) {
          QMenu m;
          QuickTabs q = quickTabs();
          bool has = false;
          for (auto& t : q) has |= t.second.contains(id);
          m.addAction(svgIcon("star"), has ? "Already in Quick Favorites" : "Add to Quick Favorites", this, [this, id] {
            QuickTabs t = quickTabs();
            if (!t.empty() && !t.front().second.contains(id)) t.front().second << id;
            setQuickTabs(t);
          })->setEnabled(!has);
          m.exec(b->mapToGlobal(pt));
        });
        bl->addWidget(b);
      }
      page->insertWidget(page->count() - 1, new FoldPanel(g, body, true));
    }
  }
  bar->setCurrent(QSettings().value("ui/sideTab", "Rings").toString());
}

void MainWindow::toggleSidebar() {
  ViewArea* a = view_ ? areas_->areaOf(view_) : nullptr;
  if (!a || !a->sidebar()) return;
  if (auto* h = qobject_cast<QToolButton*>(a->sidebar()->property("handle").value<QObject*>())) { h->click(); return; }  // same path as the handle
  const bool on = !a->sidebar()->isVisible();
  a->sidebar()->setVisible(on);
  QSettings().setValue("ui/sidebar", on);
}

void MainWindow::quickFavorites() {
  // Blender's Q menu: the commands you keep, at the cursor (MatrixGold's Quick Commands)
  QMenu m;
  m.setTitle("Quick Favorites");
  QStringList seen;
  for (auto& [name, ids] : quickTabs())
    for (auto& id : ids)
      for (auto& c : cmds_)
        if (c.id == id && !seen.contains(id)) { seen << id; m.addAction(c.icon, c.label, this, [this, id] { runCommand(id); }); }
  if (m.isEmpty()) m.addAction("Right-click a command in the sidebar ▸ Add to Quick Favorites")->setEnabled(false);
  m.exec(QCursor::pos());
}

void MainWindow::refreshViewInfo() {
  // Blender's corner text: which view, then (design) | the active object
  QString context = "(" + (fileLabel_ ? fileLabel_->text() : QString("Untitled")) + ")";
  if (Node* n = doc_->node(doc_->selected())) context += " | " + QString::fromStdString(n->name);
  for (auto& info : viewInfos_) {
    if (!info) continue;
    auto* a = qobject_cast<ViewArea*>(info->parentWidget());
    if (!a) continue;
    Viewport* v = a->view();
    QString name;
    switch (v->viewKind()) {
      case Viewport::ViewKind::Top: name = "Top Orthographic"; break;
      case Viewport::ViewKind::Front: name = "Front Orthographic"; break;
      case Viewport::ViewKind::Right: name = "Right Orthographic"; break;
      default: name = v->parallel() ? "User Orthographic" : "User Perspective";
    }
    info->set(name, context);
  }
}

void MainWindow::refreshHints() {
  if (!statusHints_) return;
  const Viewport::Tool t = view_ ? view_->tool() : Viewport::Tool::Select;
  QString left = "Select", right = "Context Menu";
  if (view_ && view_->modalActive()) { left = "Confirm"; right = "Cancel"; }
  else if (t == Viewport::Tool::Curve || t == Viewport::Tool::Polyline || t == Viewport::Tool::Line) { left = "Add Point"; right = "Finish"; }
  else if (t != Viewport::Tool::Select) { left = "Place"; right = "Finish"; }
  const bool selecting = !(view_ && view_->modalActive()) && t == Viewport::Tool::Select;
  statusHints_->setText(QString("<b>Click</b> %1 &nbsp; %2<b>Right-drag</b> Rotate &nbsp; <b>Shift</b> Pan &nbsp; <b>Right-click</b> %3")
                            .arg(left, selecting ? QString("<b>Drag</b> Box &nbsp; ") : QString(), right));
  statusHints_->setToolTip("Rotate: right-drag, middle-drag or ⌥-drag · add Shift to pan · scroll to zoom · trackpad: two fingers rotate, pinch zooms");
}
