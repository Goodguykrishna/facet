#include "Areas.h"

#include <QMouseEvent>
#include <QSettings>

#include <QEvent>
#include <QResizeEvent>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QMenu>
#include <QPainter>
#include <QSplitter>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

#include "Icons.h"
#include "Viewport.h"

namespace {
const char* kKindNames[4] = {"top", "front", "right", "perspective"};
const char* kKindLabels[4] = {"Top", "Front", "Right", "Perspective"};
const Viewport::ViewKind kKinds[4] = {Viewport::ViewKind::Top, Viewport::ViewKind::Front, Viewport::ViewKind::Right, Viewport::ViewKind::Perspective};

int kindIndex(Viewport::ViewKind k) { return int(std::find(kKinds, kKinds + 4, k) - kKinds); }

/** Small line icons for the area header: split side by side, split top / bottom, join. */
QIcon areaIcon(const QString& what) {
  QPixmap pm(32, 32);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(QColor(200, 200, 200), 2.2));
  if (what == "join") {
    p.drawLine(9, 9, 23, 23);
    p.drawLine(23, 9, 9, 23);
  } else {
    p.drawRoundedRect(QRectF(5, 7, 22, 18), 2, 2);
    if (what == "splitH") p.drawLine(16, 7, 16, 25);
    else p.drawLine(5, 16, 27, 16);
  }
  return QIcon(pm);
}
}  // namespace

ViewArea::ViewArea(Viewport* v, QWidget* parent) : QFrame(parent), view_(v) {
  setObjectName("viewPane");
  // set explicitly, so a view never forces the window bigger than the screen (Four Views, side-by-side views,
  // full screen on a laptop): a narrow view clips its header and sidebar, like Blender, instead of growing the window
  setMinimumSize(240, 180);
  auto* pv = new QVBoxLayout(this);
  pv->setContentsMargins(0, 0, 0, 0);
  pv->setSpacing(0);
  auto* head = head_ = new QWidget;
  head->setObjectName("viewHead");
  head->setMinimumWidth(100);
  auto* hl = new QHBoxLayout(head);
  hl->setContentsMargins(4, 2, 4, 2);
  hl->setSpacing(2);
  // Blender's editor-type button at the header's left: here the view's own menu (which view, split, join, maximise)
  title_ = new QToolButton;
  title_->setObjectName("viewTitle");
  title_->setPopupMode(QToolButton::InstantPopup);
  title_->setIcon(svgIcon("box"));
  title_->setToolButtonStyle(Qt::ToolButtonIconOnly);
  title_->setToolTip("3D View: which view, split the area, join, maximise (Ctrl+Space) · double-click the header to maximise");
  auto* menu = new QMenu(title_);
  for (int k = 0; k < 4; k++)
    menu->addAction(kKindLabels[k], this, [this, k] { view_->setViewKind(kKinds[k]); view_->frameAll(); refreshTitle(); });
  menu->addSeparator();
  menu->addAction(areaIcon("splitH"), "Split Side by Side", this, [this] { emit splitRequested(this, Qt::Horizontal); });
  menu->addAction(areaIcon("splitV"), "Split Top / Bottom", this, [this] { emit splitRequested(this, Qt::Vertical); });
  menu->addAction(svgIcon("maximize"), "Maximise / Restore   Ctrl+Space", this, [this] { emit maximizeRequested(this); });
  menu->addAction(areaIcon("join"), "Join Into Neighbour", this, [this] { emit closeRequested(this); });
  menu->addSeparator();
  menu->addAction(svgIcon("focus-centered"), "Frame All", this, [this] { view_->frameAll(); });
  title_->setMenu(menu);
  hl->addWidget(title_);
  bar_ = new QHBoxLayout;
  bar_->setSpacing(2);
  hl->addLayout(bar_, 1);
  head->installEventFilter(this);
  pv->addWidget(head);
  body_ = new QHBoxLayout;
  body_->setSpacing(0);
  body_->addWidget(v, 1);
  pv->addLayout(body_, 1);
  v->show();  // a view moved here from another area was hidden by the move
  refreshTitle();
}

void ViewArea::addOverlay(QWidget* w, Qt::Alignment corner, QPoint margin) {
  w->setParent(this);
  overlays_.push_back({w, corner, margin});
  w->show();
  w->raise();
  placeOverlays();
}

namespace {
// Blender's region edge: drag the sidebar's left edge to make it wider or narrower; drag it nearly shut and it
// closes, drag the closed edge out and it opens again.
class SideGrip : public QWidget {
 public:
  SideGrip(QWidget* side, ViewArea* area) : side_(side), area_(area) {
    setObjectName("sideGrip");
    setFixedWidth(5);
    setCursor(Qt::SizeHorCursor);
    setToolTip("Drag to resize the sidebar; drag it shut to hide it (N)");
    setAttribute(Qt::WA_StyledBackground);
  }

 protected:
  void mousePressEvent(QMouseEvent* e) override { x0_ = e->globalPosition().x(); w0_ = side_->isHidden() ? 0 : side_->width(); }
  void mouseMoveEvent(QMouseEvent* e) override {
    if (!(e->buttons() & Qt::LeftButton)) return;
    const int w = int(w0_ - (e->globalPosition().x() - x0_));
    if (w < 140) { if (!side_->isHidden()) { side_->hide(); changed(); } return; }
    side_->setFixedWidth(std::min(w, 560));
    if (side_->isHidden()) side_->show();
    changed();
  }
  void mouseReleaseEvent(QMouseEvent*) override {
    if (!side_->isHidden()) QSettings().setValue("ui/sidebarWidth", side_->width());
  }

 private:
  void changed() {
    QSettings().setValue("ui/sidebar", !side_->isHidden());
    if (auto* h = qobject_cast<QWidget*>(side_->property("handle").value<QObject*>())) h->setVisible(side_->isHidden());  // the ‹ tab only while it is shut
    area_->relayoutOverlays();
  }
  QWidget* side_;
  ViewArea* area_;
  double x0_ = 0;
  int w0_ = 0;
};
}  // namespace

void ViewArea::setSidebar(QWidget* w) {
  if (sidebar_) { body_->removeWidget(sidebar_); sidebar_->deleteLater(); }
  if (grip_) { body_->removeWidget(grip_); grip_->deleteLater(); grip_ = nullptr; }
  sidebar_ = w;
  if (w) {
    w->setFixedWidth(std::clamp(QSettings().value("ui/sidebarWidth", 260).toInt(), 140, 560));
    grip_ = new SideGrip(w, this);
    body_->addWidget(grip_);
    body_->addWidget(w);
  }
  placeOverlays();
}

void ViewArea::relayoutOverlays() { placeOverlays(); }

void ViewArea::placeOverlays() {
  // over the view itself (not the header or the sidebar), each in its corner
  const QRect r = view_->geometry();
  for (auto& o : overlays_) {
    if (!o.w) continue;
    o.w->adjustSize();
    const QSize s = o.w->size();
    const int x = o.corner & Qt::AlignHCenter ? r.left() + (r.width() - s.width()) / 2
                : o.corner & Qt::AlignRight   ? r.right() - s.width() - o.margin.x() + 1 : r.left() + o.margin.x();
    const int y = o.corner & Qt::AlignBottom ? r.bottom() - s.height() - o.margin.y() + 1 : r.top() + o.margin.y();
    o.w->move(x, y);
    o.w->raise();
  }
}

void ViewArea::resizeEvent(QResizeEvent* e) {
  QFrame::resizeEvent(e);
  QMetaObject::invokeMethod(this, [this] { placeOverlays(); }, Qt::QueuedConnection);  // after the layout placed the view
}

void ViewArea::refreshTitle() {
  const int k = kindIndex(view_->viewKind());
  title_->setText(k < 4 ? kKindLabels[k] : "View");
  title_->setToolTip(QString("3D View (%1): which view, split the area, join, maximise (Ctrl+Space)").arg(title_->text()));
  emit titleChanged(this);
}

void ViewArea::setHeaderShown(bool on) { head_->setVisible(on); }
QMenu* ViewArea::menu() const { return title_->menu(); }
QString ViewArea::title() const { return title_->text(); }

void ViewArea::setActive(bool on) {
  setProperty("active", on);
  style()->unpolish(this);
  style()->polish(this);
}

bool ViewArea::eventFilter(QObject* o, QEvent* e) {
  if (e->type() == QEvent::MouseButtonDblClick) { emit maximizeRequested(this); return true; }
  return QFrame::eventFilter(o, e);
}

// ---------------------------------------------------------------- host

AreaHost::AreaHost(MakeView make, RetireView retire, QWidget* parent) : QWidget(parent), make_(std::move(make)), retire_(std::move(retire)) {
  setObjectName("viewHost");
  layout_ = new QVBoxLayout(this);
  layout_->setContentsMargins(1, 1, 1, 1);
  layout_->setSpacing(0);
}

QWidget* AreaHost::root() const { return layout_->count() ? layout_->itemAt(0)->widget() : nullptr; }

ViewArea* AreaHost::makeArea(Viewport* v) {
  auto* a = new ViewArea(v);
  connect(a, &ViewArea::splitRequested, this, [this](ViewArea* x, Qt::Orientation o) { split(x, o); });
  connect(a, &ViewArea::closeRequested, this, [this](ViewArea* x) { close(x); });
  connect(a, &ViewArea::maximizeRequested, this, [this](ViewArea* x) { maximize(maximized_ == x ? nullptr : x); });
  connect(a, &ViewArea::titleChanged, this, &AreaHost::titleChanged);
  emit areaMade(a);
  return a;
}

void AreaHost::replace(QWidget* old, QWidget* now) {
  if (auto* sp = qobject_cast<QSplitter*>(old->parentWidget())) {
    const QList<int> sizes = sp->sizes();
    sp->replaceWidget(sp->indexOf(old), now);
    sp->setSizes(sizes);
  } else {
    layout_->replaceWidget(old, now);
  }
}

ViewArea* AreaHost::split(ViewArea* a, Qt::Orientation o) {
  if (!a) return nullptr;
  maximize(nullptr);
  Viewport* v = make_();
  v->setViewKind(a->view()->viewKind());
  ViewArea* b = makeArea(v);
  auto* sp = qobject_cast<QSplitter*>(a->parentWidget());
  if (sp && sp->orientation() == o) {  // same direction: a new slot beside it
    QList<int> sizes = sp->sizes();
    const int i = sp->indexOf(a), half = sizes[i] / 2;
    sp->insertWidget(i + 1, b);
    sizes[i] -= half;
    sizes.insert(i + 1, half);
    sp->setSizes(sizes);
  } else {
    auto* ns = new QSplitter(o);
    ns->setChildrenCollapsible(false);
    ns->setHandleWidth(4);
    replace(a, ns);
    ns->addWidget(a);
    ns->addWidget(b);
    ns->setSizes({1000, 1000});
  }
  b->view()->frameAll();
  emit changed();
  return b;
}

bool AreaHost::close(ViewArea* a) {
  if (!a || areas().size() <= 1) return false;
  maximize(nullptr);
  auto* sp = qobject_cast<QSplitter*>(a->parentWidget());
  if (!sp) return false;
  retire_(a->view());
  a->hide();
  a->setParent(nullptr);
  a->deleteLater();
  if (sp->count() == 1) {  // one left: it takes the splitter's place
    QWidget* only = sp->widget(0);
    replace(sp, only);
    sp->hide();
    sp->deleteLater();
  }
  emit changed();
  return true;
}

void AreaHost::maximize(ViewArea* a) {
  // show everything, then hide whatever is not on the way from the root to `a`
  std::function<void(QWidget*)> showAll = [&](QWidget* w) {
    w->show();
    if (auto* sp = qobject_cast<QSplitter*>(w)) for (int i = 0; i < sp->count(); i++) showAll(sp->widget(i));
  };
  if (QWidget* r = root()) showAll(r);
  maximized_ = a;
  for (QWidget* w = a; w && w != root(); w = w->parentWidget())
    if (auto* sp = qobject_cast<QSplitter*>(w->parentWidget()))
      for (int i = 0; i < sp->count(); i++)
        if (sp->widget(i) != w) sp->widget(i)->hide();
  emit changed();
}

std::vector<ViewArea*> AreaHost::areas() const {
  std::vector<ViewArea*> out;
  std::function<void(QWidget*)> walk = [&](QWidget* w) {
    if (auto* a = qobject_cast<ViewArea*>(w)) out.push_back(a);
    else if (auto* sp = qobject_cast<QSplitter*>(w)) for (int i = 0; i < sp->count(); i++) walk(sp->widget(i));
  };
  if (QWidget* r = root()) walk(r);
  return out;
}

ViewArea* AreaHost::areaOf(const Viewport* v) const {
  for (auto* a : areas()) if (a->view() == v) return a;
  return nullptr;
}

QJsonObject AreaHost::save() const {
  std::function<QJsonObject(QWidget*)> node = [&](QWidget* w) -> QJsonObject {
    if (auto* a = qobject_cast<ViewArea*>(w)) {
      const int k = kindIndex(a->view()->viewKind());
      QJsonObject o{{"view", k < 4 ? kKindNames[k] : "perspective"}};
      if (a == maximized_) o["maximized"] = true;
      return o;
    }
    auto* sp = qobject_cast<QSplitter*>(w);
    if (!sp) return {};
    QJsonArray children, sizes;
    const QList<int> px = sp->sizes();
    int total = 0;
    for (int s : px) total += s;
    for (int i = 0; i < sp->count(); i++) {
      children.append(node(sp->widget(i)));
      sizes.append(total > 0 ? double(px[i]) / total : 1.0 / sp->count());
    }
    return {{"split", sp->orientation() == Qt::Horizontal ? "h" : "v"}, {"sizes", sizes}, {"children", children}};
  };
  QWidget* r = root();
  return r ? node(r) : preset("single");
}

QWidget* AreaHost::build(const QJsonObject& n, std::vector<Viewport*>& pool) {
  if (n.contains("split")) {
    const QJsonArray children = n["children"].toArray(), sizes = n["sizes"].toArray();
    if (children.isEmpty()) return nullptr;
    auto* sp = new QSplitter(n["split"].toString() == "v" ? Qt::Vertical : Qt::Horizontal);
    sp->setChildrenCollapsible(false);
    sp->setHandleWidth(4);
    QList<int> px;
    for (int i = 0; i < children.size() && i < 16; i++)  // a saved layout is user data: bounded
      if (QWidget* c = build(children[i].toObject(), pool)) {
        sp->addWidget(c);
        px << std::max(1, int(std::clamp(sizes.at(i).toDouble(1.0 / children.size()), 0.0, 1.0) * 10000));
      }
    if (sp->count() == 0) { delete sp; return nullptr; }
    if (sp->count() == 1) { QWidget* only = sp->widget(0); only->setParent(nullptr); delete sp; return only; }
    sp->setSizes(px);
    return sp;
  }
  Viewport* v = nullptr;
  if (!pool.empty()) { v = pool.front(); pool.erase(pool.begin()); }
  else v = make_();
  const QString kind = n["view"].toString("perspective");
  for (int k = 0; k < 4; k++) if (kind == kKindNames[k]) v->setViewKind(kKinds[k]);
  ViewArea* a = makeArea(v);
  if (n["maximized"].toBool()) a->setProperty("wantMax", true);
  return a;
}

void AreaHost::load(const QJsonObject& layout) {
  // keep the views (their GPU state and camera) and rebuild the frames around them
  std::vector<Viewport*> pool;
  for (auto* a : areas()) pool.push_back(a->view());
  for (auto* v : pool) v->setParent(nullptr);
  maximized_ = nullptr;
  if (QWidget* old = root()) { layout_->removeWidget(old); old->hide(); old->deleteLater(); }
  QWidget* r = build(layout, pool);
  if (!r) r = build(preset("single"), pool);
  layout_->addWidget(r);
  for (auto* v : pool) { retire_(v); v->deleteLater(); }  // views the new layout doesn't use
  ViewArea* want = nullptr;
  for (auto* a : areas()) if (a->property("wantMax").toBool()) want = a;
  if (want) maximize(want);
  emit changed();
}

QJsonObject AreaHost::preset(const QString& name) {
  auto view = [](const char* k) { return QJsonObject{{"view", k}}; };
  if (name == "four")
    return {{"split", "v"}, {"sizes", QJsonArray{0.5, 0.5}},
            {"children", QJsonArray{QJsonObject{{"split", "h"}, {"sizes", QJsonArray{0.5, 0.5}}, {"children", QJsonArray{view("top"), view("perspective")}}},
                                    QJsonObject{{"split", "h"}, {"sizes", QJsonArray{0.5, 0.5}}, {"children", QJsonArray{view("front"), view("right")}}}}}};
  if (name == "pair") return {{"split", "h"}, {"sizes", QJsonArray{0.62, 0.38}}, {"children", QJsonArray{view("perspective"), view("top")}}};
  return view("perspective");
}
