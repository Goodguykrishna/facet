#include "RenderStudio.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cmath>

#include "BlenderUI.h"
#include "Document.h"
#include "Icons.h"
#include "Viewport.h"
#include "core/data.h"

namespace {

QColor rgb(unsigned c) { return QColor((c >> 16) & 255, (c >> 8) & 255, c & 255); }

// ---- library thumbnails, painted (no image files): a lit sphere for metals, a brilliant from above for stones,
// a small studio for environments
QIcon metalThumb(QColor c, double rough) {
  QPixmap pm(112, 112);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QRadialGradient g(QPointF(42, 38), 70 + rough * 60, QPointF(38, 32));
  g.setColorAt(0, QColor(255, 255, 255));
  g.setColorAt(0.12 + rough * 0.5, c.lighter(135));
  g.setColorAt(0.55, c);
  g.setColorAt(1, c.darker(330));
  p.setPen(Qt::NoPen);
  p.setBrush(g);
  p.drawEllipse(QRectF(10, 10, 92, 92));
  if (rough > 0.3) {  // brushed: fine lines across
    p.setPen(QPen(QColor(255, 255, 255, 34), 1));
    for (int y = 16; y < 100; y += 3) p.drawLine(QPointF(14, y), QPointF(98, y));
  }
  return QIcon(pm);
}

QIcon stoneThumb(QColor c) {
  QPixmap pm(112, 112);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QPolygonF outer, table;
  for (int i = 0; i < 8; i++) {
    const double a = M_PI / 8 + i * M_PI / 4;
    outer << QPointF(56 + 46 * std::cos(a), 56 + 46 * std::sin(a));
    table << QPointF(56 + 24 * std::cos(a), 56 + 24 * std::sin(a));
  }
  QLinearGradient g(10, 10, 100, 100);
  g.setColorAt(0, c.lighter(170));
  g.setColorAt(0.5, c);
  g.setColorAt(1, c.darker(260));
  p.setBrush(g);
  p.setPen(QPen(c.lighter(190), 1.2));
  p.drawPolygon(outer);
  p.setBrush(QColor(255, 255, 255, 40));
  p.drawPolygon(table);
  for (int i = 0; i < 8; i++) p.drawLine(outer[i], table[i]);
  p.setPen(Qt::NoPen);
  p.setBrush(Qt::white);
  for (QPointF s : {QPointF(40, 36), QPointF(70, 62), QPointF(52, 80)}) p.drawEllipse(s, 2.2, 2.2);
  return QIcon(pm);
}

QIcon envThumb(QColor top, QColor bottom, double light) {
  QPixmap pm(112, 112);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QPainterPath clip;
  clip.addRoundedRect(QRectF(4, 4, 104, 104), 8, 8);
  p.setClipPath(clip);
  QLinearGradient g(0, 0, 0, 112);
  g.setColorAt(0, top);
  g.setColorAt(1, bottom);
  p.fillRect(pm.rect(), g);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(255, 255, 255, int(150 * light)));  // the soft boxes
  p.drawRoundedRect(QRectF(14, 14, 26, 40), 4, 4);
  p.drawRoundedRect(QRectF(72, 14, 26, 40), 4, 4);
  QRadialGradient ring(QPointF(56, 80), 22);
  ring.setColorAt(0, QColor(0, 0, 0, 0));
  ring.setColorAt(0.7, QColor(0, 0, 0, 0));
  ring.setColorAt(0.72, QColor(232, 196, 110));
  ring.setColorAt(0.95, QColor(150, 110, 40));
  ring.setColorAt(1, QColor(0, 0, 0, 0));
  p.setBrush(ring);
  p.drawEllipse(QPointF(56, 80), 22, 9);
  return QIcon(pm);
}

struct Env { const char* key; const char* label; int studio; int exposure; QColor top, bottom; double light; };
const std::vector<Env>& envs() {
  static const std::vector<Env> e{
      {"0", "White Studio", 0, 0, QColor(250, 250, 250), QColor(205, 205, 208), 0.6},
      {"0b", "White Studio · Bright", 0, 4, QColor(255, 255, 255), QColor(225, 225, 228), 0.8},
      {"0c", "White Studio · Contrast", 0, -4, QColor(232, 232, 236), QColor(170, 170, 176), 0.9},
      {"1", "Black Velvet", 1, 0, QColor(46, 46, 52), QColor(8, 8, 10), 0.7},
      {"1b", "Black · Sparkle", 1, 5, QColor(60, 60, 68), QColor(12, 12, 14), 1.0},
      {"2", "Warm Showroom", 2, 0, QColor(250, 236, 214), QColor(196, 168, 128), 0.6},
      {"2b", "Warm Evening", 2, -4, QColor(220, 190, 150), QColor(120, 90, 60), 0.5},
  };
  return e;
}

struct Finish { const char* key; const char* label; double rough; };
const std::vector<Finish>& finishes() {
  static const std::vector<Finish> f{{"polished", "Polished", 0.035}, {"satin", "Satin", 0.2}, {"brushed", "Brushed", 0.36}, {"matte", "Sandblasted", 0.5}};
  return f;
}

// A choice whose engine side lands with the next renderer update: shown and remembered now, marked so nobody is
// fooled into thinking it already changes the picture.
QLabel* soonNote(const QString& what) {
  auto* l = new QLabel(what + " — saved now; the renderer starts using it in its next update.");
  l->setObjectName("hint");
  l->setWordWrap(true);
  return l;
}

QSlider* slider(int lo, int hi) {
  auto* s = new QSlider(Qt::Horizontal);
  s->setRange(lo, hi);
  return s;
}

QWidget* panelBody(QLayout* l) {
  auto* w = new QWidget;
  l->setContentsMargins(8, 6, 8, 8);
  w->setLayout(l);
  return w;
}

void addPanel(QVBoxLayout* page, const QString& title, QLayout* body, bool open = true) {
  page->insertWidget(page->count() - 1, new FoldPanel(title, panelBody(body), open));
}

}  // namespace

// The output picture's frame and rule-of-thirds lines over the live view: what will be in the photo.
class FrameGuides : public QWidget {
 public:
  explicit FrameGuides(QWidget* parent) : QWidget(parent) { setAttribute(Qt::WA_TransparentForMouseEvents); }
  bool thirds = false, frame = true;
  double aspect = 1.0;
  QRectF picture() const {
    const QRectF r = rect();
    if (r.width() / r.height() > aspect) { const double w = r.height() * aspect; return {(r.width() - w) / 2, 0, w, r.height()}; }
    const double h = r.width() / aspect;
    return {0, (r.height() - h) / 2, r.width(), h};
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    const QRectF pic = picture();
    if (frame) {  // outside the picture dims, like KeyShot's region outside the resolution
      QPainterPath out;
      out.addRect(rect());
      out.addRect(pic);
      p.fillPath(out, QColor(0, 0, 0, 110));
      p.setPen(QPen(QColor(201, 162, 74, 200), 1));
      p.drawRect(pic.adjusted(0, 0, -1, -1));
    }
    if (thirds) {
      p.setPen(QPen(QColor(255, 255, 255, 90), 1, Qt::DashLine));
      for (int i = 1; i < 3; i++) {
        p.drawLine(QPointF(pic.left() + pic.width() * i / 3, pic.top()), QPointF(pic.left() + pic.width() * i / 3, pic.bottom()));
        p.drawLine(QPointF(pic.left(), pic.top() + pic.height() * i / 3), QPointF(pic.right(), pic.top() + pic.height() * i / 3));
      }
    }
  }
};

RenderStudio::RenderStudio(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
  setObjectName("renderStudio");
  setMinimumSize(400, 300);  // set explicitly: the hidden studio never widens the modelling window
  view_ = new Viewport(doc_);
  view_->setObjectName("studioView");
  view_->setGrid(false);
  view_->setShowBox(false);
  view_->setGemWire(false);
  guides_ = new FrameGuides(view_);
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(0);
  v->addWidget(buildToolbar());
  auto* split = new QSplitter(Qt::Horizontal);
  split->setObjectName("studioSplit");
  split->setChildrenCollapsible(false);
  split->addWidget(buildLibrary());
  auto* centre = new QWidget;
  centre->setObjectName("studioCentre");
  auto* cl = new QVBoxLayout(centre);
  cl->setContentsMargins(0, 0, 0, 0);
  cl->addWidget(view_);
  split->addWidget(centre);
  split->addWidget(buildProject());
  split->setStretchFactor(1, 1);
  split->setSizes({250, 900, 320});
  v->addWidget(split, 1);
  v->addWidget(buildBottom());
  connect(doc_, &Document::evaluated, this, [this] { refreshScene(); refreshStatus(); });
  connect(doc_, &Document::structureChanged, this, &RenderStudio::refreshScene);
  auto* tick = new QTimer(this);  // the pass counter in the status line
  connect(tick, &QTimer::timeout, this, &RenderStudio::refreshStatus);
  tick->start(300);
  // the guides follow the view's size
  struct Follow : QObject {
    FrameGuides* g;
    explicit Follow(FrameGuides* g) : g(g) {}
    bool eventFilter(QObject* o, QEvent* e) override {
      if (e->type() == QEvent::Resize) { g->setGeometry(static_cast<QWidget*>(o)->rect()); g->raise(); }
      return false;
    }
  };
  view_->installEventFilter(new Follow(guides_));
  fillLibrary();
  refreshScene();
  refreshCameras();
  refreshStudios();
  syncControls();
}

QWidget* RenderStudio::buildToolbar() {
  auto* bar = new QWidget;
  bar->setObjectName("areaHeader");
  auto* h = new QHBoxLayout(bar);
  h->setContentsMargins(8, 3, 8, 3);
  h->setSpacing(6);
  auto* title = new QLabel("Render Studio");
  title->setObjectName("areaTitle");
  h->addWidget(title);
  auto tool = [&](const QString& icon, const QString& text, const QString& tip) {
    auto* b = new QToolButton;
    b->setObjectName("headerBtn");
    b->setIcon(svgIcon(icon, QColor(210, 210, 214)));
    b->setText(text);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setToolTip(tip);
    h->addWidget(b);
    return b;
  };
  auto* live = tool("player-pause", "Real-time", "Pause or resume the live render in the view");
  live->setObjectName("studioLive");
  live->setCheckable(true);
  live->setChecked(true);
  connect(live, &QToolButton::toggled, this, [this, live](bool on) {
    live->setIcon(svgIcon(on ? "player-pause" : "player-play", QColor(210, 210, 214)));
    view_->setShading(on ? Viewport::Shading::Studio : Viewport::Shading::Material);
  });
  auto* perf = tool("bounce-right", "Performance", "Performance mode: a fast, rougher live view while you set up (KeyShot)");
  perf->setObjectName("studioPerf");
  perf->setCheckable(true);
  perf->setChecked(QSettings().value("render/performance", false).toBool());
  connect(perf, &QToolButton::toggled, this, [this](bool on) { QSettings().setValue("render/performance", on); changed(); });
  auto* fit = tool("focus-centered", "Fit", "Frame the whole piece");
  connect(fit, &QToolButton::clicked, this, [this] { view_->frameAll(); });
  for (auto [label, dir] : std::vector<std::pair<const char*, QVector3D>>{{"Front", {0, -1, 0}}, {"Top", {0, -0.002f, 1}}, {"Right", {1, 0, 0}}, {"3/4", {0.5f, -0.866f, 0.4f}}}) {
    auto* b = tool("camera", label, QString("Look at the piece from the %1").arg(label));
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    connect(b, &QToolButton::clicked, this, [this, d = dir] { view_->viewFrom(d.normalized()); view_->setViewKind(Viewport::ViewKind::Perspective); view_->setParallel(false); });
  }
  h->addStretch();
  resLabel_ = new QLabel;
  resLabel_->setObjectName("hint");
  h->addWidget(resLabel_);
  auto* out = tool("photo", "Output…", "The Render Output window: the last pictures, Save, Stop");
  connect(out, &QToolButton::clicked, this, &RenderStudio::outputRequested);
  auto* render = new QPushButton(svgIcon("camera", QColor(20, 18, 14)), "  Render   F12");
  render->setObjectName("studioRender");
  render->setToolTip("The final picture at the Image tab's size and quality, from this camera");
  connect(render, &QPushButton::clicked, this, &RenderStudio::renderRequested);
  h->addWidget(render);
  return bar;
}

QWidget* RenderStudio::buildLibrary() {
  auto* w = new QWidget;
  w->setObjectName("studioLibrary");
  w->setMinimumWidth(210);
  auto* v = new QVBoxLayout(w);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(0);
  auto* head = new QWidget;
  head->setObjectName("areaHeader");
  auto* hh = new QHBoxLayout(head);
  hh->setContentsMargins(8, 3, 8, 3);
  auto* t = new QLabel("Library");
  t->setObjectName("areaTitle");
  hh->addWidget(t);
  hh->addStretch();
  v->addWidget(head);
  libTabs_ = new QTabBar;
  libTabs_->setObjectName("studioLibTabs");
  libTabs_->setDrawBase(false);
  libTabs_->setExpanding(true);
  for (const char* tab : {"Materials", "Environments", "Favourites"}) libTabs_->addTab(tab);
  v->addWidget(libTabs_);
  auto* tools = new QWidget;
  auto* tl = new QVBoxLayout(tools);
  tl->setContentsMargins(6, 6, 6, 4);
  tl->setSpacing(4);
  libSearch_ = new QLineEdit;
  libSearch_->setPlaceholderText("Search the library");
  libSearch_->setClearButtonEnabled(true);
  tl->addWidget(libSearch_);
  libKind_ = new QComboBox;
  libKind_->setObjectName("studioLibKind");
  for (const char* k : {"All materials", "Metals", "Stones", "Finishes"}) libKind_->addItem(k);
  tl->addWidget(libKind_);
  v->addWidget(tools);
  lib_ = new QListWidget;
  lib_->setObjectName("studioLibList");
  lib_->setViewMode(QListView::IconMode);
  lib_->setIconSize(QSize(72, 72));
  lib_->setGridSize(QSize(100, 104));
  lib_->setResizeMode(QListView::Adjust);
  lib_->setMovement(QListView::Static);
  lib_->setWordWrap(true);
  lib_->setUniformItemSizes(true);
  lib_->setContextMenuPolicy(Qt::CustomContextMenu);
  v->addWidget(lib_, 1);
  auto* hint = new QLabel("Click to apply: metals and finishes go on all the metal, stones on all the stones.");
  hint->setObjectName("hint");
  hint->setWordWrap(true);
  hint->setContentsMargins(8, 4, 8, 6);
  v->addWidget(hint);
  connect(libTabs_, &QTabBar::currentChanged, this, [this](int i) { libKind_->setVisible(i == 0); fillLibrary(); });
  connect(libKind_, &QComboBox::currentIndexChanged, this, &RenderStudio::fillLibrary);
  connect(libSearch_, &QLineEdit::textChanged, this, &RenderStudio::fillLibrary);
  connect(lib_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) { apply(it->data(Qt::UserRole).toString()); });
  connect(lib_, &QListWidget::customContextMenuRequested, this, [this](QPoint at) {
    QListWidgetItem* it = lib_->itemAt(at);
    if (!it) return;
    const QString key = it->data(Qt::UserRole).toString();
    QStringList fav = QSettings().value("render/favourites").toStringList();
    QMenu m;
    m.addAction("Apply", this, [this, key] { apply(key); });
    if (fav.contains(key)) m.addAction(svgIcon("star"), "Remove from Favourites", this, [this, key, fav]() mutable { fav.removeAll(key); QSettings().setValue("render/favourites", fav); fillLibrary(); });
    else m.addAction(svgIcon("star-filled"), "Add to Favourites", this, [key, fav]() mutable { fav << key; QSettings().setValue("render/favourites", fav); });
    m.exec(lib_->viewport()->mapToGlobal(at));
  });
  return w;
}

void RenderStudio::fillLibrary() {
  lib_->clear();
  const QString q = libSearch_->text().trimmed();
  const int tab = libTabs_->currentIndex();
  const int kind = libKind_->currentIndex();
  const QStringList fav = QSettings().value("render/favourites").toStringList();
  auto add = [&](const QString& key, const QString& label, const QIcon& icon, const QString& tip) {
    if (!q.isEmpty() && !label.contains(q, Qt::CaseInsensitive)) return;
    if (tab == 2 && !fav.contains(key)) return;
    auto* it = new QListWidgetItem(icon, label);
    it->setData(Qt::UserRole, key);
    it->setToolTip(tip);
    lib_->addItem(it);
  };
  if (tab == 0 || tab == 2) {
    if (tab == 2 || kind == 0 || kind == 1)
      for (auto& [k, m] : facet::metals())
        if (k != "wax") add("metal:" + QString::fromStdString(k), QString::fromStdString(m.label), metalThumb(rgb(m.color), 0.05), "Metal: every metal part in the picture");
    if (tab == 2 || kind == 0 || kind == 2)
      for (auto& [k, s] : facet::stones())
        add("stone:" + QString::fromStdString(k), QString::fromStdString(s.label), stoneThumb(rgb(s.color)),
            QString("Stone: refractive index %1, dispersion %2").arg(s.ior).arg(s.disp));
    if (tab == 2 || kind == 0 || kind == 3)
      for (auto& f : finishes()) add(QString("finish:") + f.key, f.label, metalThumb(QColor(214, 178, 96), f.rough), QString("Finish: surface roughness %1").arg(f.rough));
  }
  if (tab == 1 || tab == 2)
    for (auto& e : envs()) add(QString("env:") + e.key, e.label, envThumb(e.top, e.bottom, e.light), "Environment: backdrop and studio lights");
  if (lib_->count() == 0 && tab == 2) {
    auto* it = new QListWidgetItem("Right-click any material or environment ▸ Add to Favourites");
    it->setFlags(Qt::NoItemFlags);
    lib_->addItem(it);
  }
}

bool RenderStudio::apply(const QString& item) {
  const QString kind = item.section(':', 0, 0), key = item.section(':', 1);
  QSettings st;
  if (kind == "metal") st.setValue("render/metal", key);
  else if (kind == "stone") st.setValue("render/stone", key);
  else if (kind == "finish") {
    for (size_t i = 0; i < finishes().size(); i++)
      if (key == finishes()[i].key) { st.setValue("render/roughness", finishes()[i].rough); st.setValue("render/finish", int(std::min<size_t>(i, 2))); }
  } else if (kind == "env") {
    auto it = std::find_if(envs().begin(), envs().end(), [&](const Env& e) { return key == e.key; });
    if (it == envs().end()) return false;
    st.setValue("render/env", key);
    st.setValue("render/studio", it->studio);
    st.setValue("render/exposure", it->exposure);
  } else return false;
  syncControls();
  changed();
  return true;
}

QWidget* RenderStudio::buildProject() {
  project_ = new SideBar;
  project_->setObjectName("studioProject");
  project_->setMinimumWidth(290);
  QSettings st;

  // ---- Scene: what is in the picture and what it is made of
  QVBoxLayout* page = project_->addPage("Scene");
  auto* sl = new QVBoxLayout;
  scene_ = new QTreeWidget;
  scene_->setObjectName("studioScene");
  scene_->setHeaderLabels({"Part", "Material"});
  scene_->setRootIsDecorated(true);
  scene_->setMinimumHeight(260);
  sl->addWidget(scene_);
  addPanel(page, "Parts", sl);
  auto* stl = new QVBoxLayout;
  studios_ = new QListWidget;
  studios_->setObjectName("studioStudios");
  studios_->setMaximumHeight(130);
  stl->addWidget(studios_);
  auto* sb = new QHBoxLayout;
  auto* saveSt = new QPushButton(svgIcon("device-floppy"), "Save Studio");
  saveSt->setToolTip("Keep this look and camera under a name (Hero shot, Catalogue white, Instagram dark…)");
  auto* delSt = new QPushButton(svgIcon("trash"), "");
  delSt->setToolTip("Delete the selected studio");
  sb->addWidget(saveSt, 1);
  sb->addWidget(delSt);
  stl->addLayout(sb);
  addPanel(page, "Studios", stl);
  connect(saveSt, &QPushButton::clicked, this, [this] {
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Save Studio", "Name for this look and camera:", QLineEdit::Normal, QString("Studio %1").arg(studioNames().size() + 1), &ok).trimmed();
    if (ok && !name.isEmpty()) saveStudio(name);
  });
  connect(delSt, &QPushButton::clicked, this, [this] {
    if (!studios_->currentItem()) return;
    QJsonObject all = QJsonDocument::fromJson(QSettings().value("render/studios").toByteArray()).object();
    all.remove(studios_->currentItem()->text());
    QSettings().setValue("render/studios", QJsonDocument(all).toJson(QJsonDocument::Compact));
    refreshStudios();
  });
  connect(studios_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) { applyStudio(it->text()); });
  connect(scene_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it) {
    const QString id = it->data(0, Qt::UserRole).toString();
    if (!id.isEmpty()) doc_->select(id);
  });

  // ---- Material
  page = project_->addPage("Material");
  auto* mf = new QFormLayout;
  metal_ = new QComboBox;
  metal_->setObjectName("studioMetal");
  metal_->addItem("As designed", QString());
  for (auto& [k, m] : facet::metals()) if (k != "wax") metal_->addItem(metalThumb(rgb(m.color), 0.05), QString::fromStdString(m.label), QString::fromStdString(k));
  mf->addRow("Metal", metal_);
  finish_ = new QComboBox;
  finish_->setObjectName("studioFinish");
  for (auto& f : finishes()) finish_->addItem(f.label, f.rough);
  finish_->addItem("Custom", -1.0);
  mf->addRow("Finish", finish_);
  rough_ = slider(0, 60);
  rough_->setObjectName("studioRoughness");
  roughVal_ = new QLabel;
  roughVal_->setMinimumWidth(52);
  auto* rr = new QHBoxLayout;
  rr->addWidget(rough_, 1);
  rr->addWidget(roughVal_);
  mf->addRow("Roughness", rr);
  addPanel(page, "Metal", mf);
  auto* sf = new QFormLayout;
  stone_ = new QComboBox;
  stone_->setObjectName("studioStone");
  stone_->addItem("As designed", QString());
  for (auto& [k, s] : facet::stones()) stone_->addItem(stoneThumb(rgb(s.color)), QString::fromStdString(s.label), QString::fromStdString(k));
  sf->addRow("Stone", stone_);
  stoneInfo_ = new QLabel;
  stoneInfo_->setObjectName("hint");
  stoneInfo_->setWordWrap(true);
  sf->addRow(stoneInfo_);
  addPanel(page, "Stones", sf);
  auto* tex = new QVBoxLayout;
  tex->addWidget(soonNote("Hammered, florentine and milgrain textures, enamel and per-part materials"));
  addPanel(page, "Textures", tex, false);
  connect(metal_, &QComboBox::activated, this, [this] { QSettings().setValue("render/metal", metal_->currentData()); changed(); });
  connect(stone_, &QComboBox::activated, this, [this] { QSettings().setValue("render/stone", stone_->currentData()); syncControls(); changed(); });
  connect(finish_, &QComboBox::activated, this, [this](int i) {
    const double r = finish_->itemData(i).toDouble();
    if (r < 0) return;
    QSettings().setValue("render/roughness", r);
    QSettings().setValue("render/finish", std::min(i, 2));
    syncControls();
    changed();
  });
  connect(rough_, &QSlider::sliderReleased, this, [this] { QSettings().setValue("render/roughness", rough_->value() / 100.0); syncControls(); changed(); });
  connect(rough_, &QSlider::valueChanged, this, [this](int v) { roughVal_->setText(QString::number(v / 100.0, 'f', 2)); });

  // ---- Environment
  page = project_->addPage("Environment");
  auto* ef = new QFormLayout;
  envBox_ = new QComboBox;
  envBox_->setObjectName("studioEnv");
  for (auto& e : envs()) envBox_->addItem(envThumb(e.top, e.bottom, e.light), e.label, QString(e.key));
  ef->addRow("Studio", envBox_);
  exposure_ = slider(-30, 30);
  exposure_->setObjectName("studioExposure");
  exposureVal_ = new QLabel;
  exposureVal_->setMinimumWidth(52);
  auto* er = new QHBoxLayout;
  er->addWidget(exposure_, 1);
  er->addWidget(exposureVal_);
  ef->addRow("Brightness", er);
  addPanel(page, "Environment", ef);
  auto* bf = new QVBoxLayout;
  envRot_ = slider(0, 359);
  auto* rotRow = new QFormLayout;
  rotRow->addRow("Rotation", envRot_);
  auto* bgKind = new QComboBox;
  bgKind->addItems({"Studio backdrop", "Solid colour", "Gradient", "Transparent (PNG alpha)"});
  rotRow->addRow("Background", bgKind);
  auto* ground = new QCheckBox("Ground shadows");
  ground->setChecked(true);
  auto* refl = new QCheckBox("Ground reflections");
  rotRow->addRow(ground);
  rotRow->addRow(refl);
  bf->addLayout(rotRow);
  bf->addWidget(soonNote("Rotation, background and ground"));
  addPanel(page, "Background & Ground", bf);
  envRot_->setValue(st.value("render/envRotation", 0).toInt());
  bgKind->setCurrentIndex(st.value("render/background", 0).toInt());
  ground->setChecked(st.value("render/groundShadows", true).toBool());
  refl->setChecked(st.value("render/groundReflections", false).toBool());
  connect(envRot_, &QSlider::valueChanged, this, [](int v) { QSettings().setValue("render/envRotation", v); });
  connect(bgKind, &QComboBox::activated, this, [](int i) { QSettings().setValue("render/background", i); });
  connect(ground, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("render/groundShadows", on); });
  connect(refl, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("render/groundReflections", on); });
  connect(envBox_, &QComboBox::activated, this, [this] { apply("env:" + envBox_->currentData().toString()); });
  connect(exposure_, &QSlider::sliderReleased, this, [this] { QSettings().setValue("render/exposure", exposure_->value()); changed(); });
  connect(exposure_, &QSlider::valueChanged, this, [this](int v) { exposureVal_->setText(QString("%1%2 EV").arg(v > 0 ? "+" : "").arg(v / 10.0, 0, 'f', 1)); });

  // ---- Lighting
  page = project_->addPage("Lighting");
  auto* lf = new QFormLayout;
  rigBox_ = new QComboBox;
  rigBox_->setObjectName("studioRig");
  rigBox_->addItem("Jewellery: deep stones (32 bounces)", 32);
  rigBox_->addItem("Product: balanced (24 bounces)", 24);
  rigBox_->addItem("Basic: fast, metal only (12 bounces)", 12);
  rigBox_->addItem("Performance: preview (6 bounces)", 6);
  lf->addRow("Preset", rigBox_);
  bounces_ = slider(2, 64);
  bounces_->setObjectName("studioBounces");
  bouncesVal_ = new QLabel;
  bouncesVal_->setMinimumWidth(52);
  auto* br = new QHBoxLayout;
  br->addWidget(bounces_, 1);
  br->addWidget(bouncesVal_);
  lf->addRow("Ray bounces", br);
  auto* lhint = new QLabel("Stones need many bounces: light enters, reflects inside the pavilion and comes back out as fire.");
  lhint->setObjectName("hint");
  lhint->setWordWrap(true);
  lf->addRow(lhint);
  addPanel(page, "Lighting", lf);
  auto* lights = new QVBoxLayout;
  for (auto [name, def] : std::vector<std::pair<const char*, int>>{{"Key soft box", 100}, {"Fill soft box", 60}, {"Rim strip", 80}, {"Top light", 40}}) {
    auto* row = new QHBoxLayout;
    auto* on = new QCheckBox(name);
    on->setChecked(true);
    auto* s = slider(0, 200);
    s->setValue(QSettings().value(QString("render/light/%1").arg(name), def).toInt());
    connect(s, &QSlider::valueChanged, this, [n = QString(name)](int v) { QSettings().setValue("render/light/" + n, v); });
    row->addWidget(on);
    row->addWidget(s, 1);
    lights->addLayout(row);
  }
  lights->addWidget(soonNote("Each light's strength and position"));
  addPanel(page, "Lights", lights);
  connect(rigBox_, &QComboBox::activated, this, [this] { QSettings().setValue("render/bounces", rigBox_->currentData()); syncControls(); changed(); });
  connect(bounces_, &QSlider::sliderReleased, this, [this] { QSettings().setValue("render/bounces", bounces_->value()); syncControls(); changed(); });
  connect(bounces_, &QSlider::valueChanged, this, [this](int v) { bouncesVal_->setText(QString::number(v)); });

  // ---- Camera
  page = project_->addPage("Camera");
  auto* cl = new QVBoxLayout;
  cams_ = new QListWidget;
  cams_->setObjectName("studioCameras");
  cams_->setMaximumHeight(140);
  cl->addWidget(cams_);
  auto* cb = new QHBoxLayout;
  auto* addCam = new QPushButton(svgIcon("circle-plus"), "Add");
  addCam->setToolTip("Save this view as a camera");
  auto* updCam = new QPushButton("Update");
  updCam->setToolTip("The selected camera takes this view");
  auto* delCam = new QPushButton(svgIcon("trash"), "");
  delCam->setToolTip("Delete the selected camera");
  cb->addWidget(addCam);
  cb->addWidget(updCam);
  cb->addWidget(delCam);
  cl->addLayout(cb);
  addPanel(page, "Cameras", cl);
  auto* lensF = new QFormLayout;
  lens_ = slider(15, 200);
  lens_->setObjectName("studioLens");
  lensVal_ = new QLabel;
  lensVal_->setMinimumWidth(52);  // "135 mm" whole
  auto* lr = new QHBoxLayout;
  lr->addWidget(lens_, 1);
  lr->addWidget(lensVal_);
  lensF->addRow("Focal length", lr);
  auto* lensPresets = new QHBoxLayout;
  for (int mm : {35, 50, 85, 100, 135}) {
    auto* b = new QToolButton;
    b->setObjectName("headerBtn");
    b->setText(QString("%1").arg(mm));
    b->setToolTip(QString("%1 mm lens").arg(mm));
    connect(b, &QToolButton::clicked, this, [this, mm] { setLensMM(mm); });
    lensPresets->addWidget(b);
  }
  lensF->addRow("Presets", lensPresets);
  auto* lhint2 = new QLabel("Jewellery is shot long: 85–135 mm keeps the band round instead of stretched.");
  lhint2->setObjectName("hint");
  lhint2->setWordWrap(true);
  lensF->addRow(lhint2);
  addPanel(page, "Lens", lensF);
  auto* dof = new QFormLayout;
  auto* dofOn = new QCheckBox("Depth of field");
  dofOn->setChecked(st.value("render/dof", false).toBool());
  auto* fstop = new QComboBox;
  fstop->addItems({"f/1.4", "f/2.8", "f/4", "f/5.6", "f/8", "f/11", "f/16", "f/22"});
  fstop->setCurrentIndex(st.value("render/fstop", 4).toInt());
  auto* pickFocus = new QPushButton(svgIcon("crosshair"), "Pick focus point");
  dof->addRow(dofOn);
  dof->addRow("Aperture", fstop);
  dof->addRow(pickFocus);
  dof->addRow(soonNote("Depth of field"));
  addPanel(page, "Depth of Field", dof, false);
  connect(dofOn, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("render/dof", on); });
  connect(fstop, &QComboBox::activated, this, [](int i) { QSettings().setValue("render/fstop", i); });
  auto* gl = new QVBoxLayout;
  frame_ = new QCheckBox("Show the picture's frame");
  frame_->setChecked(st.value("render/showFrame", true).toBool());
  thirds_ = new QCheckBox("Rule of thirds");
  thirds_->setChecked(st.value("render/thirds", false).toBool());
  gl->addWidget(frame_);
  gl->addWidget(thirds_);
  addPanel(page, "Guides", gl);
  connect(frame_, &QCheckBox::toggled, this, [this](bool on) { QSettings().setValue("render/showFrame", on); guides_->frame = on; guides_->update(); });
  connect(thirds_, &QCheckBox::toggled, this, [this](bool on) { QSettings().setValue("render/thirds", on); guides_->thirds = on; guides_->update(); });
  connect(lens_, &QSlider::valueChanged, this, [this](int mm) {
    lensVal_->setText(QString("%1 mm").arg(mm));
    if (!syncing_) setLensMM(mm);
  });
  connect(addCam, &QPushButton::clicked, this, [this] {
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Add Camera", "Name for this camera:", QLineEdit::Normal, QString("Camera %1").arg(cameraNames().size() + 1), &ok).trimmed();
    if (ok && !name.isEmpty()) saveCamera(name);
  });
  connect(updCam, &QPushButton::clicked, this, [this] { if (cams_->currentItem()) saveCamera(cams_->currentItem()->text()); });
  connect(delCam, &QPushButton::clicked, this, [this] {
    if (!cams_->currentItem()) return;
    QJsonArray a = QJsonDocument::fromJson(QSettings().value("render/cameras").toByteArray()).array(), keep;
    for (const auto& c : a) if (c.toObject()["name"].toString() != cams_->currentItem()->text()) keep.append(c);
    QSettings().setValue("render/cameras", QJsonDocument(keep).toJson(QJsonDocument::Compact));
    refreshCameras();
  });
  connect(cams_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) { recallCamera(it->text()); });

  // ---- Image (output)
  page = project_->addPage("Image");
  auto* imf = new QFormLayout;
  sizeBox_ = new QComboBox;
  sizeBox_->setObjectName("studioSize");
  for (auto [label, w, h] : std::vector<std::tuple<const char*, int, int>>{{"Instagram square 1080 × 1080", 1080, 1080}, {"Instagram portrait 1080 × 1350", 1080, 1350},
                                                                          {"Story / Reel 1080 × 1920", 1080, 1920}, {"Web shop 2000 × 2000", 2000, 2000},
                                                                          {"HD 1920 × 1080", 1920, 1080}, {"4K 3840 × 2160", 3840, 2160},
                                                                          {"Print 3000 × 3000", 3000, 3000}, {"Quick 800 × 800", 800, 800}})
    sizeBox_->addItem(label, QSize(w, h));
  sizeBox_->addItem("Custom", QSize());
  imf->addRow("Preset", sizeBox_);
  width_ = new QSpinBox;
  height_ = new QSpinBox;
  for (QSpinBox* s : {width_, height_}) { s->setRange(64, 8000); s->setSuffix(" px"); }
  auto* wh = new QHBoxLayout;
  wh->addWidget(width_);
  wh->addWidget(new QLabel("×"));
  wh->addWidget(height_);
  imf->addRow("Size", wh);
  quality_ = new QComboBox;
  quality_->setObjectName("studioQuality");
  quality_->addItem("Draft (64 passes)", 64);
  quality_->addItem("Good (256 passes)", 256);
  quality_->addItem("Best (1024 passes)", 1024);
  quality_->addItem("Catalogue (4096 passes)", 4096);
  imf->addRow("Quality", quality_);
  preview_ = new QComboBox;
  preview_->setObjectName("studioPreview");
  preview_->addItem("Fast (half resolution)", 0.5);
  preview_->addItem("Sharp (full resolution)", 1.0);
  imf->addRow("Live view", preview_);
  auto* denoise = new QCheckBox("Clean up speckle");
  denoise->setToolTip("Removes the grain in stones and soft shadows while the picture is still sharpening");
  denoise->setObjectName("studioDenoise");
  denoise->setChecked(st.value("render/denoise", true).toBool());
  connect(denoise, &QCheckBox::toggled, this, [this](bool on) { QSettings().setValue("render/denoise", on); changed(); });
  imf->addRow("Denoiser", denoise);
  format_ = new QComboBox;
  format_->addItems({"PNG", "JPEG", "TIFF"});
  format_->setCurrentIndex(st.value("render/format", 0).toInt());
  imf->addRow("Format", format_);
  addPanel(page, "Output", imf);
  auto* go = new QVBoxLayout;
  auto* renderBtn = new QPushButton(svgIcon("camera"), "Render   F12");
  renderBtn->setObjectName("bigBtn");
  auto* batch = new QPushButton(svgIcon("layout-grid"), "Batch: front, top, right, 3/4…");
  auto* turn = new QPushButton(svgIcon("rotate-360"), "Turntable…");
  go->addWidget(renderBtn);
  go->addWidget(batch);
  go->addWidget(turn);
  addPanel(page, "Render", go);
  connect(renderBtn, &QPushButton::clicked, this, &RenderStudio::renderRequested);
  connect(batch, &QPushButton::clicked, this, &RenderStudio::batchRequested);
  connect(turn, &QPushButton::clicked, this, &RenderStudio::turntableRequested);
  auto storeSize = [this] {
    QSettings s;
    s.setValue("render/width", width_->value());
    s.setValue("render/height", height_->value());
    syncControls();
  };
  connect(sizeBox_, &QComboBox::activated, this, [this, storeSize] {
    const QSize sz = sizeBox_->currentData().toSize();
    if (sz.isEmpty()) return;
    syncing_ = true;
    width_->setValue(sz.width());
    height_->setValue(sz.height());
    syncing_ = false;
    storeSize();
  });
  for (QSpinBox* s : {width_, height_}) connect(s, &QSpinBox::editingFinished, this, storeSize);
  connect(quality_, &QComboBox::activated, this, [this] { QSettings().setValue("render/samples", quality_->currentData()); });
  connect(preview_, &QComboBox::activated, this, [this] { QSettings().setValue("render/livePreview", preview_->currentData()); changed(); });
  connect(format_, &QComboBox::activated, this, [](int i) { QSettings().setValue("render/format", i); });
  project_->setCurrent("Material");
  return project_;
}

QWidget* RenderStudio::buildBottom() {
  auto* w = new QWidget;
  w->setObjectName("areaHeader");
  auto* h = new QHBoxLayout(w);
  h->setContentsMargins(8, 4, 8, 4);
  h->setSpacing(6);
  auto* t = new QLabel("Cameras");
  t->setObjectName("areaTitle");
  h->addWidget(t);
  camStrip_ = new QHBoxLayout;
  camStrip_->setSpacing(4);
  h->addLayout(camStrip_);
  auto* add = new QToolButton;
  add->setObjectName("headerBtn");
  add->setIcon(svgIcon("circle-plus", QColor(210, 210, 214)));
  add->setText("Camera");
  add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  add->setToolTip("Save this view as a camera");
  connect(add, &QToolButton::clicked, this, [this] { saveCamera(QString("Camera %1").arg(cameraNames().size() + 1)); });
  h->addWidget(add);
  h->addStretch();
  status_ = new QLabel;
  status_->setObjectName("studioStatus");
  h->addWidget(status_);
  return w;
}

void RenderStudio::refreshScene() {
  if (!scene_ || !isVisible()) return;
  scene_->clear();
  const facet::Result& r = doc_->result();
  QSettings st;
  const QString metalOver = st.value("render/metal").toString(), stoneOver = st.value("render/stone").toString();
  auto* metals = new QTreeWidgetItem(scene_, {"Metal", metalOver.isEmpty() ? "as designed" : QString::fromStdString(facet::metal(metalOver.toStdString()).label)});
  auto* stones = new QTreeWidgetItem(scene_, {"Stones", stoneOver.isEmpty() ? "as designed" : QString::fromStdString(facet::stone(stoneOver.toStdString()).label)});
  metals->setIcon(0, svgIcon("sphere"));
  stones->setIcon(0, svgIcon("diamond"));
  for (const auto& p : r.parts) {
    if (p.role != facet::Part::Metal && p.role != facet::Part::Gem) continue;
    const QString id = QString::fromStdString(p.nodeId);
    const facet::Node* n = doc_->node(id);
    QString name = n && !n->name.empty() ? QString::fromStdString(n->name) : QString();
    if (name.isEmpty() && n) if (const facet::BuilderDef* d = facet::builder(n->type)) name = QString::fromStdString(d->label);
    const bool gem = p.role == facet::Part::Gem;
    const QString mat = gem ? QString::fromStdString(facet::stone(stoneOver.isEmpty() ? p.material : stoneOver.toStdString()).label)
                            : QString::fromStdString(facet::metal(metalOver.isEmpty() ? p.material : metalOver.toStdString()).label);
    auto* it = new QTreeWidgetItem(gem ? stones : metals, {gem && p.count > 1 ? QString("%1 × %2").arg(name).arg(p.count) : name, mat});
    it->setData(0, Qt::UserRole, id);
  }
  scene_->expandAll();
  scene_->resizeColumnToContents(0);
}

QStringList RenderStudio::cameraNames() const {
  QStringList n;
  for (const auto& c : QJsonDocument::fromJson(QSettings().value("render/cameras").toByteArray()).array()) n << c.toObject()["name"].toString();
  return n;
}

void RenderStudio::saveCamera(const QString& name) {
  QJsonArray a = QJsonDocument::fromJson(QSettings().value("render/cameras").toByteArray()).array(), out;
  const QVector3D e = view_->cameraEye(), t = view_->cameraTarget();
  QJsonObject cam{{"name", name}, {"eye", QJsonArray{e.x(), e.y(), e.z()}}, {"target", QJsonArray{t.x(), t.y(), t.z()}}, {"fov", view_->fovY()}};
  bool replaced = false;
  for (const auto& c : a) {
    if (c.toObject()["name"].toString() == name) { out.append(cam); replaced = true; }
    else out.append(c);
  }
  if (!replaced) out.append(cam);
  QSettings().setValue("render/cameras", QJsonDocument(out).toJson(QJsonDocument::Compact));
  refreshCameras();
}

bool RenderStudio::recallCamera(const QString& name) {
  for (const auto& c : QJsonDocument::fromJson(QSettings().value("render/cameras").toByteArray()).array()) {
    const QJsonObject o = c.toObject();
    if (o["name"].toString() != name) continue;
    const QJsonArray e = o["eye"].toArray(), t = o["target"].toArray();
    view_->setCamera({float(e[0].toDouble()), float(e[1].toDouble()), float(e[2].toDouble())}, {float(t[0].toDouble()), float(t[1].toDouble()), float(t[2].toDouble())});
    view_->setFovY(float(o["fov"].toDouble(30)));
    syncControls();
    return true;
  }
  return false;
}

void RenderStudio::refreshCameras() {
  const QStringList names = cameraNames();
  cams_->clear();
  for (const QString& n : names) cams_->addItem(new QListWidgetItem(svgIcon("camera"), n));
  while (QLayoutItem* it = camStrip_->takeAt(0)) { delete it->widget(); delete it; }
  for (const QString& n : names) {
    auto* b = new QToolButton;
    b->setObjectName("studioCamChip");
    b->setText(n);
    b->setIcon(svgIcon("camera", QColor(210, 210, 214)));
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setToolTip("Look through " + n);
    connect(b, &QToolButton::clicked, this, [this, n] { recallCamera(n); });
    camStrip_->addWidget(b);
  }
}

namespace {
const QStringList kLookKeys{"render/metal", "render/stone", "render/roughness", "render/finish", "render/env", "render/studio", "render/exposure",
                            "render/bounces", "render/width", "render/height", "render/samples", "render/envRotation", "render/background"};
}

QStringList RenderStudio::studioNames() const { return QJsonDocument::fromJson(QSettings().value("render/studios").toByteArray()).object().keys(); }

void RenderStudio::saveStudio(const QString& name) {
  QSettings st;
  QJsonObject all = QJsonDocument::fromJson(st.value("render/studios").toByteArray()).object(), look;
  for (const QString& k : kLookKeys) if (st.contains(k)) look[k] = QJsonValue::fromVariant(st.value(k));
  const QVector3D e = view_->cameraEye(), t = view_->cameraTarget();
  look["camera"] = QJsonObject{{"eye", QJsonArray{e.x(), e.y(), e.z()}}, {"target", QJsonArray{t.x(), t.y(), t.z()}}, {"fov", view_->fovY()}};
  all[name] = look;
  st.setValue("render/studios", QJsonDocument(all).toJson(QJsonDocument::Compact));
  refreshStudios();
}

bool RenderStudio::applyStudio(const QString& name) {
  QSettings st;
  const QJsonObject all = QJsonDocument::fromJson(st.value("render/studios").toByteArray()).object();
  if (!all.contains(name)) return false;
  const QJsonObject look = all[name].toObject();
  for (const QString& k : kLookKeys) {
    if (look.contains(k)) st.setValue(k, look[k].toVariant());
    else st.remove(k);
  }
  const QJsonObject cam = look["camera"].toObject();
  if (!cam.isEmpty()) {
    const QJsonArray e = cam["eye"].toArray(), t = cam["target"].toArray();
    view_->setCamera({float(e[0].toDouble()), float(e[1].toDouble()), float(e[2].toDouble())}, {float(t[0].toDouble()), float(t[1].toDouble()), float(t[2].toDouble())});
    view_->setFovY(float(cam["fov"].toDouble(30)));
  }
  syncControls();
  changed();
  return true;
}

void RenderStudio::refreshStudios() {
  studios_->clear();
  for (const QString& n : studioNames()) studios_->addItem(new QListWidgetItem(svgIcon("photo"), n));
}

// 35 mm film is 24 mm tall: a focal length gives the vertical field of view
double RenderStudio::lensMM() const { return 12.0 / std::tan(view_->fovY() * M_PI / 360); }
void RenderStudio::setLensMM(double mm) {
  // a longer lens backs the camera off so the piece stays the same size in the frame
  const double before = std::tan(view_->fovY() * M_PI / 360);
  view_->setFovY(float(2 * std::atan(12.0 / mm) * 180 / M_PI));
  const double after = std::tan(view_->fovY() * M_PI / 360);
  const QVector3D t = view_->cameraTarget(), e = view_->cameraEye();
  view_->setCamera(t + (e - t) * float(before / after), t);
  syncControls();
}

void RenderStudio::syncControls() {
  syncing_ = true;
  QSettings st;
  metal_->setCurrentIndex(std::max(0, metal_->findData(st.value("render/metal", QString()))));
  stone_->setCurrentIndex(std::max(0, stone_->findData(st.value("render/stone", QString()))));
  const double rough = st.value("render/roughness", 0.035).toDouble();
  rough_->setValue(int(std::lround(rough * 100)));
  roughVal_->setText(QString::number(rough, 'f', 2));
  int fi = finish_->count() - 1;
  for (int i = 0; i < finish_->count() - 1; i++) if (std::fabs(finish_->itemData(i).toDouble() - rough) < 0.005) fi = i;
  finish_->setCurrentIndex(fi);
  const QString sk = stone_->currentData().toString();
  stoneInfo_->setText(sk.isEmpty() ? "Each stone keeps the material it was set with."
                                   : QString("Refractive index %1 · dispersion (fire) %2").arg(facet::stone(sk.toStdString()).ior).arg(facet::stone(sk.toStdString()).disp));
  envBox_->setCurrentIndex(std::max(0, envBox_->findData(st.value("render/env", QString::number(st.value("render/studio", 0).toInt())))));
  exposure_->setValue(st.value("render/exposure", 0).toInt());
  const int b = st.value("render/bounces", 24).toInt();
  bounces_->setValue(b);
  bouncesVal_->setText(QString::number(b));
  rigBox_->setCurrentIndex(std::max(0, rigBox_->findData(b)));
  lens_->setValue(int(std::lround(lensMM())));
  lensVal_->setText(QString("%1 mm").arg(lens_->value()));
  const QSize sz(st.value("render/width", 1080).toInt(), st.value("render/height", 1080).toInt());
  width_->setValue(sz.width());
  height_->setValue(sz.height());
  const int si = sizeBox_->findData(sz);
  sizeBox_->setCurrentIndex(si >= 0 ? si : sizeBox_->count() - 1);
  quality_->setCurrentIndex(std::max(0, quality_->findData(st.value("render/samples", 256))));
  preview_->setCurrentIndex(std::max(0, preview_->findData(st.value("render/livePreview", 1.0))));
  guides_->aspect = double(sz.width()) / std::max(1, sz.height());
  guides_->frame = frame_->isChecked();
  guides_->thirds = thirds_->isChecked();
  guides_->update();
  resLabel_->setText(QString("%1 × %2 px · %3 mm lens").arg(sz.width()).arg(sz.height()).arg(lens_->value()));
  syncing_ = false;
}

void RenderStudio::changed() {
  view_->restartLive();
  refreshScene();
}

void RenderStudio::refreshStatus() {
  if (!status_ || !isVisible()) return;
  const auto& s = doc_->result().stats;
  const int passes = view_->livePasses();
  status_->setText(QString("%1  ·  %2 stones  ·  %3 g metal")
                       .arg(view_->shading() != Viewport::Shading::Studio ? QString("Live render paused")
                            : passes ? QString("Live render · pass %1").arg(passes) : QString("Live render starting…"))
                       .arg(s.stones).arg(s.metalGrams, 0, 'f', 2));
}

void RenderStudio::activate(Viewport* from) {
  if (!started_ && from) {
    started_ = true;
    view_->setCamera(from->cameraEye(), from->cameraTarget());
    setLensMM(85);  // jewellery photographers' lens; the piece keeps its size in the frame
  }
  view_->setShading(Viewport::Shading::Studio);
  view_->restartLive();
  refreshScene();
  refreshCameras();
  syncControls();
}

void RenderStudio::deactivate() { view_->setShading(Viewport::Shading::Material); }
