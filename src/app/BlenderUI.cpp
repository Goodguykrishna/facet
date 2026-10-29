#include "BlenderUI.h"

#include <QButtonGroup>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QPushButton>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtMath>
#include <algorithm>
#include <cmath>

#include "Icons.h"
#include "Viewport.h"

// ---------------------------------------------------------------- navigation gizmo

namespace {
constexpr int kBall = 84, kBtn = 28, kGap = 6;
// Blender's axis colours (theme: X red, Y green, Z blue)
const QColor kAxis[3] = {QColor(0xff, 0x33, 0x52), QColor(0x8b, 0xdc, 0x00), QColor(0x28, 0x90, 0xff)};
}  // namespace

NavGizmo::NavGizmo(Viewport* v, QWidget* parent) : QWidget(parent), view_(v) {
  setObjectName("navGizmo");
  setAttribute(Qt::WA_TranslucentBackground);
  setMouseTracking(true);
  connect(v, &Viewport::cameraChanged, this, qOverload<>(&QWidget::update));
  setToolTip("Click an axis to look along it · drag the ball to orbit");
}

QSize NavGizmo::sizeHint() const { return {kBall, kBall + kGap + 4 * (kBtn + 4)}; }
QRectF NavGizmo::ball() const { return QRectF(0, 0, kBall, kBall); }
QRectF NavGizmo::button(int i) const { return QRectF((kBall - kBtn) / 2.0, kBall + kGap + i * (kBtn + 4), kBtn, kBtn); }

std::vector<NavGizmo::Dot> NavGizmo::dots() const {
  // the camera's right, up and towards-the-eye axes, as the Viewport draws them
  const float y = qDegreesToRadians(view_->yaw()), p = qDegreesToRadians(view_->pitch());
  const QVector3D f(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)), r(-std::sin(y), std::cos(y), 0);
  const QVector3D u = QVector3D::crossProduct(f, r);
  const QPointF c = ball().center();
  const double R = kBall / 2.0 - 11;
  std::vector<Dot> out;
  for (int a = 0; a < 3; a++)
    for (int s : {1, -1}) {
      QVector3D v;
      v[a] = float(s);
      out.push_back({c + QPointF(QVector3D::dotProduct(v, r) * R, -QVector3D::dotProduct(v, u) * R), kAxis[a], s > 0 ? QString("XYZ"[a]) : QString(), s > 0,
                     QVector3D::dotProduct(v, f), a * 2 + (s > 0 ? 0 : 1)});
    }
  std::sort(out.begin(), out.end(), [](const Dot& a, const Dot& b) { return a.depth < b.depth; });  // far ones first
  return out;
}

void NavGizmo::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const QRectF b = ball().adjusted(1, 1, -1, -1);
  if (hot_ >= 0 || drag_ == 10) {  // Blender lights the disc under the mouse
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 22));
    p.drawEllipse(b);
  }
  const QPointF c = b.center();
  QFont f = font();
  f.setPixelSize(11);
  f.setBold(true);
  p.setFont(f);
  for (auto& d : dots()) {
    if (d.positive) {
      p.setPen(QPen(d.colour, 2.2, Qt::SolidLine, Qt::RoundCap));
      p.drawLine(c, d.at);
    }
    const bool hot = hot_ == d.axis;
    const double r = d.positive ? 8.5 : 7;
    QColor fill = d.colour;
    if (!d.positive) fill = QColor(d.colour.red(), d.colour.green(), d.colour.blue(), 90);
    p.setPen(d.positive ? Qt::NoPen : QPen(d.colour, 1.5));
    p.setBrush(hot ? fill.lighter(140) : fill);
    p.drawEllipse(d.at, r, r);
    if (d.positive || hot) {
      p.setPen(d.positive ? QColor(20, 20, 20) : Qt::white);
      p.drawText(QRectF(d.at.x() - r, d.at.y() - r, 2 * r, 2 * r), Qt::AlignCenter, d.positive ? d.label : QString("-") + QString("XYZ"[d.axis / 2]));
    }
  }
  // zoom, pan, perspective / orthographic, frame all
  const char* icons[4] = {"zoom-in", "hand-stop", view_->parallel() ? "perspective" : "grid-pattern", "focus-centered"};
  for (int i = 0; i < 4; i++) {
    const QRectF r = button(i);
    p.setPen(Qt::NoPen);
    p.setBrush(hot_ == 20 + i || drag_ == 20 + i ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 70));
    p.drawEllipse(r);
    svgIcon(icons[i], QColor(220, 220, 220), true).paint(&p, r.adjusted(6, 6, -6, -6).toRect());
  }
}

void NavGizmo::mousePressEvent(QMouseEvent* e) {
  last_ = e->position();
  moved_ = false;
  drag_ = -1;
  for (int i = 0; i < 4; i++) if (button(i).contains(last_)) drag_ = 20 + i;
  if (drag_ < 0 && ball().contains(last_)) drag_ = 10;
  update();
}

void NavGizmo::mouseMoveEvent(QMouseEvent* e) {
  const QPointF d = e->position() - last_;
  if (drag_ < 0) {  // hover: which dot or button
    int h = -1;
    for (auto& dt : dots()) if (QLineF(dt.at, e->position()).length() < 9) h = dt.axis;
    for (int i = 0; i < 4; i++) if (button(i).contains(e->position())) h = 20 + i;
    if (h != hot_) { hot_ = h; update(); }
    setCursor(h >= 20 && h < 22 ? Qt::SizeAllCursor : Qt::ArrowCursor);
    return;
  }
  if (std::abs(d.x()) + std::abs(d.y()) > 2) moved_ = true;
  if (!moved_) return;
  last_ = e->position();
  if (drag_ == 10) view_->orbitBy(-float(d.x()) * 0.5f, float(d.y()) * 0.5f);
  else if (drag_ == 20) view_->zoomBy(std::pow(1.01f, float(d.y())));
  else if (drag_ == 21) view_->panBy(d);
}

void NavGizmo::mouseReleaseEvent(QMouseEvent* e) {
  const int was = drag_;
  drag_ = -1;
  if (!moved_) {
    if (was == 22) view_->setParallel(!view_->parallel());
    else if (was == 23) view_->frameAll();
    else if (was == 20) view_->zoomBy(0.8f);
    else if (was == 10)
      for (auto& d : dots())  // the nearest axis dot: look along it (the exact standard views for +Z, -Y, +X)
        if (QLineF(d.at, e->position()).length() < 10) {
          if (d.axis == 4) view_->setViewKind(Viewport::ViewKind::Top);
          else if (d.axis == 3) view_->setViewKind(Viewport::ViewKind::Front);
          else if (d.axis == 0) view_->setViewKind(Viewport::ViewKind::Right);
          else { QVector3D v; v[d.axis / 2] = d.positive ? 1.f : -1.f; view_->viewFrom(v); }
          view_->frameAll();
          break;
        }
  }
  update();
}

void NavGizmo::leaveEvent(QEvent*) { hot_ = -1; update(); }

// ---------------------------------------------------------------- toolbar

ToolStrip::ToolStrip(const std::vector<Tool>& tools, QWidget* parent) : QWidget(parent) {
  setObjectName("toolStrip");
  setAttribute(Qt::WA_StyledBackground);
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(3, 3, 3, 3);
  v->setSpacing(1);
  group_ = new QButtonGroup(this);
  group_->setExclusive(true);
  for (auto& t : tools) {
    if (t.groupStart && v->count()) v->addSpacing(8);
    auto* b = new QToolButton;
    b->setObjectName("toolBtn");
    b->setProperty("toolId", t.id);
    b->setIcon(svgIcon(t.icon, QColor(225, 225, 225), true));  // Blender's toolbar: flat white line icons, over the view
    b->setIconSize(QSize(22, 22));
    b->setCheckable(true);
    b->setAutoRaise(true);
    b->setToolTip("<b>" + t.label + "</b><br>" + t.tip);
    group_->addButton(b);
    connect(b, &QToolButton::clicked, this, [run = t.run] { if (run) run(); });
    v->addWidget(b);
  }
  if (!group_->buttons().isEmpty()) group_->buttons().first()->setChecked(true);
}

void ToolStrip::setActive(const QString& id) {
  for (auto* b : group_->buttons())
    if (b->property("toolId").toString() == id) { b->setChecked(true); return; }
}

QString ToolStrip::active() const { return group_->checkedButton() ? group_->checkedButton()->property("toolId").toString() : QString(); }

// ---------------------------------------------------------------- view name

ViewInfo::ViewInfo(QWidget* parent) : QLabel(parent) {
  setObjectName("viewInfo");
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setTextFormat(Qt::RichText);
}

void ViewInfo::set(const QString& view, const QString& context) {
  setText(view.toHtmlEscaped() + "<br>" + context.toHtmlEscaped());
  adjustSize();
}

// ---------------------------------------------------------------- panels and the sidebar

FoldPanel::FoldPanel(const QString& title, QWidget* body, bool open, QWidget* parent) : QWidget(parent), body_(body) {
  setObjectName("foldPanel");
  setAttribute(Qt::WA_StyledBackground);
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(0);
  head_ = new QToolButton;
  head_->setObjectName("foldPanelHead");
  head_->setText(title);
  head_->setCheckable(true);
  head_->setChecked(open);
  head_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  head_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  auto chevron = [this] { head_->setIcon(svgIcon(head_->isChecked() ? "chevron-down" : "chevron-right", QColor(200, 200, 200))); };
  chevron();
  head_->setIconSize(QSize(12, 12));
  v->addWidget(head_);
  body->setObjectName(body->objectName().isEmpty() ? "foldPanelBody" : body->objectName());
  v->addWidget(body);
  body->setVisible(open);
  connect(head_, &QToolButton::toggled, this, [this, chevron](bool on) { body_->setVisible(on); chevron(); });
}

bool FoldPanel::isOpen() const { return head_->isChecked(); }

SideBar::SideBar(QWidget* parent) : QWidget(parent) {
  setObjectName("sideBar");
  setAttribute(Qt::WA_StyledBackground);
  auto* h = new QHBoxLayout(this);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(0);
  stack_ = new QStackedWidget;
  stack_->setObjectName("sideStack");
  h->addWidget(stack_, 1);
  tabs_ = new QTabBar;
  tabs_->setObjectName("sideTabs");
  tabs_->setShape(QTabBar::RoundedEast);  // Blender: the sidebar's tabs run down its right edge, text turned
  tabs_->setDrawBase(false);
  tabs_->setExpanding(false);
  tabs_->setUsesScrollButtons(true);
  h->addWidget(tabs_, 0, Qt::AlignTop);
  connect(tabs_, &QTabBar::currentChanged, stack_, &QStackedWidget::setCurrentIndex);
  setMinimumWidth(220);
}

QVBoxLayout* SideBar::addPage(const QString& tab) {
  auto* scroll = new QScrollArea;
  scroll->setObjectName("sidePage");
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  auto* page = new QWidget;
  page->setObjectName("sidePageBody");
  auto* v = new QVBoxLayout(page);
  v->setContentsMargins(6, 6, 6, 6);
  v->setSpacing(5);
  v->addStretch();
  scroll->setWidget(page);
  stack_->addWidget(scroll);
  tabs_->addTab(tab);
  return v;
}

void SideBar::setCurrent(const QString& tab) {
  for (int i = 0; i < tabs_->count(); i++) if (tabs_->tabText(i) == tab) tabs_->setCurrentIndex(i);
}
QString SideBar::current() const { return tabs_->tabText(tabs_->currentIndex()); }

// ---------------------------------------------------------------- command banner

CommandBanner::CommandBanner(QWidget* parent) : QWidget(parent) {
  setObjectName("commandBanner");
  setAttribute(Qt::WA_StyledBackground);
  auto* h = new QHBoxLayout(this);
  h->setContentsMargins(14, 7, 8, 7);
  h->setSpacing(10);
  text_ = new QLabel;
  text_->setObjectName("bannerText");
  text_->setTextFormat(Qt::RichText);
  text_->setMaximumWidth(620);
  text_->setWordWrap(true);
  h->addWidget(text_);
  buttons_ = new QHBoxLayout;
  buttons_->setSpacing(6);
  h->addLayout(buttons_);
  hide();
}

QSize CommandBanner::sizeHint() const { return QWidget::sizeHint().boundedTo(QSize(900, 120)); }

void CommandBanner::show(const QString& html, const std::vector<std::pair<QString, std::function<void()>>>& buttons) {
  while (auto* it = buttons_->takeAt(0)) { if (it->widget()) { it->widget()->hide(); it->widget()->deleteLater(); } delete it; }
  if (html.isEmpty()) { hide(); return; }
  text_->setText(html);
  QString plain = html;
  plain.remove(QRegularExpression("<[^>]*>"));
  text_->setWordWrap(plain.size() > 90);  // a short instruction stays on one line; a long one wraps at a readable width
  text_->setMinimumWidth(plain.size() > 90 ? 520 : 0);
  for (auto& [label, fn] : buttons) {
    auto* b = new QPushButton(label);
    b->setObjectName(label.startsWith("Cancel") ? "bannerCancel" : label.startsWith("Done") || label.startsWith("Accept") ? "bannerDone" : "bannerBtn");
    b->setFocusPolicy(Qt::NoFocus);  // the view keeps the keyboard (Enter, Esc, typed values)
    connect(b, &QPushButton::clicked, this, [fn = fn] { fn(); });
    buttons_->addWidget(b);
  }
  adjustSize();
  QWidget::show();
  raise();
  if (parentWidget()) QMetaObject::invokeMethod(parentWidget(), "update");
}

// ---------------------------------------------------------------- shading icons

QIcon shadingIcon(int kind) {
  QPixmap pm(48, 48);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  const QRectF r(7, 7, 34, 34);
  const QColor ink(225, 225, 225);
  if (kind == 0) {  // wireframe: a globe of lines
    p.setPen(QPen(ink, 2.4));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(r);
    p.drawEllipse(QRectF(16, 7, 16, 34));
    p.drawLine(QPointF(7, 24), QPointF(41, 24));
  } else if (kind == 1) {  // solid: a plain white disc
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawEllipse(r);
  } else if (kind == 2) {  // material preview: a disc, half checkered
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawEllipse(r);
    QPainterPath half;
    half.addEllipse(r);
    p.setClipPath(half);
    p.setBrush(QColor(110, 110, 110));
    for (int y = 0; y < 5; y++)
      for (int x = 0; x < 5; x++) if ((x + y) % 2 && x >= 2) p.drawRect(QRectF(7 + x * 7, 7 + y * 7, 7, 7));
  } else {  // rendered: a lit sphere
    QRadialGradient g(QPointF(19, 17), 26);
    g.setColorAt(0, Qt::white);
    g.setColorAt(1, QColor(80, 80, 80));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(r);
  }
  return QIcon(pm);
}
