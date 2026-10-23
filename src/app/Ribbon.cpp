#include "Ribbon.h"

#include <QPainter>
#include <QPainterPath>

// MatrixGold's ⚡ on a parametric command (one you can reopen and change later): a small cyan bolt, top right
QIcon withBolt(const QIcon& icon) {
  QPixmap pm(96, 96);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  icon.paint(&p, QRect(0, 8, 86, 86));
  QPainterPath bolt;
  bolt.moveTo(82, 0); bolt.lineTo(68, 22); bolt.lineTo(78, 22); bolt.lineTo(70, 40); bolt.lineTo(92, 14); bolt.lineTo(81, 14); bolt.lineTo(90, 0);
  bolt.closeSubpath();
  p.setPen(QPen(QColor(10, 40, 48), 2.5));
  p.setBrush(QColor(64, 210, 230));
  p.drawPath(bolt);
  p.end();
  return QIcon(pm);
}

#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <map>
#include <QLineEdit>
#include <QMenu>
#include <QResizeEvent>
#include <QSettings>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include "Icons.h"

Ribbon::Ribbon(QWidget* parent) : QWidget(parent) {
  setObjectName("ribbon");
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(0);
  auto* top = new QWidget;
  top->setObjectName("ribbonTop");
  auto* h = top_ = new QHBoxLayout(top);
  h->setContentsMargins(8, 3, 8, 0);
  h->setSpacing(4);
  auto* logoMark = new QLabel;
  logoMark->setObjectName("logoMark");
  logoMark->setFixedSize(24, 24);
  logoMark->setPixmap(svgIcon("facet-mark", QColor(212, 179, 90)).pixmap(24, 24));
  h->addWidget(logoMark);
  auto* logo = new QLabel("FACET");
  logo->setObjectName("logo");
  QFont logoFont = logo->font();
  logoFont.setPointSize(10);
  logoFont.setWeight(QFont::DemiBold);
  logoFont.setLetterSpacing(QFont::AbsoluteSpacing, 1.4);
  logo->setFont(logoFont);
  logo_ = logo;
  h->addWidget(logo);
  h->addSpacing(10);
  quick_ = new QHBoxLayout;
  quick_->setSpacing(1);
  h->addLayout(quick_);
  h->addSpacing(14);
  tabs_ = new QTabBar;
  tabs_->setObjectName("ribbonTabs");
  tabs_->setDrawBase(false);
  tabs_->setExpanding(false);
  tabs_->setUsesScrollButtons(true);  // narrow windows: arrows, never tabs cut off out of reach
  tabs_->setElideMode(Qt::ElideNone);
  h->addWidget(tabs_, 1);
  search_ = new QLineEdit;
  search_->setObjectName("cmdSearch");
  search_->setPlaceholderText("Search commands…   ⌘K");
  search_->setClearButtonEnabled(true);
  search_->setFixedWidth(165);
  search_->addAction(svgIcon("search", QColor(150, 150, 150)), QLineEdit::LeadingPosition);
  h->addWidget(search_);
  pin_ = new QToolButton;
  pin_->setObjectName("ribbonPin");
  pin_->setAutoRaise(true);
  pin_->setCheckable(true);
  pin_->setChecked(true);
  pin_->setToolTip("Keep the ribbon open, or fold it to its tabs for a bigger view (⇧Ctrl+F1)");
  connect(pin_, &QToolButton::clicked, this, [this](bool open) { setFolded(!open); });
  h->addWidget(pin_);
  pin_->hide();  // folding: ⇧Ctrl+F1 or double-click a tab
  v->addWidget(top);
  pages_ = new QStackedWidget;
  pages_->setObjectName("ribbonPages");
  v->addWidget(pages_);
  connect(tabs_, &QTabBar::currentChanged, this, [this](int i) { if (!search_->text().isEmpty()) search_->clear(); pages_->setCurrentIndex(i); });
  connect(tabs_, &QTabBar::tabBarClicked, this, [this](int i) {
    if (!folded_ || i < 0) return;
    pages_->setCurrentIndex(i);
    peek();
  });
  connect(tabs_, &QTabBar::tabBarDoubleClicked, this, [this] { setFolded(!folded_); });
  pages_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(pages_, &QWidget::customContextMenuRequested, this, [this](QPoint pt) {
    QSettings st;
    QMenu m;
    auto* labels = m.addAction("Show Labels");
    labels->setCheckable(true);
    labels->setChecked(st.value("ribbon/labels", true).toBool());
    auto* small = m.addAction("Small Icons");
    small->setCheckable(true);
    small->setChecked(st.value("ribbon/smallIcons", false).toBool());
    m.addSeparator();
    m.addAction(folded_ ? "Keep the Ribbon Open" : "Fold the Ribbon   ⇧Ctrl+F1", this, [this] { setFolded(!folded_); });
    QAction* got = m.exec(pages_->mapToGlobal(pt));
    if (got == labels) st.setValue("ribbon/labels", labels->isChecked());
    if (got == small) st.setValue("ribbon/smallIcons", small->isChecked());
    if (got == labels || got == small) applyLook();
  });
  // a command chosen from the drop-down closes it
  connect(this, &Ribbon::run, this, [this] { if (folded_) pages_->hide(); });
  setFolded(false);
}

void Ribbon::addTopWidget(QWidget* w) { top_->insertWidget(top_->indexOf(search_), w); }
void Ribbon::addLeadingWidget(QWidget* w) { top_->insertWidget(0, w); }
void Ribbon::addMenuWidget(QWidget* w) { top_->insertWidget(top_->indexOf(logo_) + 1 + menus_++, w); }

QString Ribbon::currentTab() const { return tabNames_.value(tabs_->currentIndex()); }

void Ribbon::setBarMode() {
  bar_ = true;
  tabs_->hide();
  pin_->hide();
  setFolded(true);
  barAt_ = top_->indexOf(tabs_);
  top_->insertStretch(top_->indexOf(search_), 1);
}

void Ribbon::addBarWidget(QWidget* w) { top_->insertWidget(barAt_ < 0 ? top_->indexOf(tabs_) : barAt_++, w); }

void Ribbon::setFolded(bool on) {
  if (bar_) on = true;  // the top bar never opens a command band
  folded_ = on;
  pin_->setChecked(!on);
  pin_->setText(on ? "▾" : "▴");
  auto* v = static_cast<QVBoxLayout*>(layout());
  if (on) {
    v->removeWidget(pages_);
    pages_->setParent(this, Qt::Popup);  // floats over the view, closes on any click outside
    pages_->hide();
  } else {
    pages_->setParent(this);
    pages_->setWindowFlags(Qt::Widget);
    v->addWidget(pages_);
    pages_->show();
  }
}

void Ribbon::peek() {
  const QPoint at = tabs_->parentWidget()->mapToGlobal(QPoint(0, tabs_->parentWidget()->height()));
  pages_->setGeometry(at.x(), at.y(), width(), pages_->height());
  pages_->show();
  pages_->raise();
}

static QToolButton* makeButton(const Command& c, bool big) {
  auto* b = new QToolButton;
  b->setIcon(c.icon);
  b->setText(c.label);
  b->setToolTip(QString("<b>%1</b><br>%2").arg(c.label, c.tip));
  b->setAutoRaise(true);
  b->setObjectName(big ? "bigCmd" : "smallCmd");
  b->setToolButtonStyle(big ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonTextBesideIcon);
  b->setIconSize(big ? QSize(30, 30) : QSize(16, 16));
  if (big) b->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);  // spans the band; icon + label centred
  // size to the full label once the stylesheet font/padding apply (Qt elides styled tool buttons otherwise)
  b->ensurePolished();
  const int text = QFontMetrics(b->font()).horizontalAdvance(c.label);
  b->setMinimumWidth(big ? std::max(62, text + 14) : text + b->iconSize().width() + 28);
  return b;
}

void Ribbon::build(const std::vector<Command>& cmds, const std::vector<Command>& quick) {
  for (auto& q : quick) {
    auto* b = new QToolButton;
    b->setIcon(q.icon);
    b->setToolTip(q.label);
    b->setAutoRaise(true);
    b->setObjectName("quickBtn");
    b->setIconSize(QSize(16, 16));
    connect(b, &QToolButton::clicked, this, [this, id = q.id] { emit run(id); });
    quick_->addWidget(b);
  }
  // MatrixGold's ribbon: category tabs (coloured dot) over ONE row of equal buttons, icon above a short label, a thin
  // divider between groups. File / Edit / View live in the main menu, not on the ribbon.
  static const QStringList order = {"Curve", "Surface", "Solid", "Tools", "Gems", "Settings", "Cutters", "Transform", "Render", "View", "Mesh", "Dimension", "Analyze"};
  static const std::map<QString, QColor> dot = {{"Curve", QColor(214, 196, 106)}, {"Surface", QColor(110, 200, 190)}, {"Solid", QColor(170, 120, 230)},
                                                {"Tools", QColor(176, 108, 214)}, {"Gems", QColor(110, 150, 240)}, {"Settings", QColor(220, 110, 200)},
                                                {"Cutters", QColor(240, 140, 100)}, {"Transform", QColor(236, 96, 96)}, {"Analyze", QColor(170, 170, 176)}, {"Render", QColor(240, 196, 90)}, {"Dimension", QColor(110, 210, 120)}, {"Mesh", QColor(120, 200, 200)},
                                                {"View", QColor(110, 130, 230)}};
  QStringList groupOrder;
  for (auto& c : cmds) {
    if (c.tab == "File") continue;
    if (!tabNames_.contains(c.tab)) tabNames_ << c.tab;
    QString key = c.tab + "/" + c.group;
    if (!groupOrder.contains(key)) groupOrder << key;
  }
  std::stable_sort(tabNames_.begin(), tabNames_.end(), [](const QString& a, const QString& b) {
    const int ia = order.indexOf(a), ib = order.indexOf(b);
    return (ia < 0 ? 999 : ia) < (ib < 0 ? 999 : ib);
  });
  for (auto& t : tabNames_) {
    QPixmap pm(10, 10);
    pm.fill(Qt::transparent);
    {
      QPainter p(&pm);
      p.setRenderHint(QPainter::Antialiasing);
      p.setPen(Qt::NoPen);
      p.setBrush(dot.count(t) ? dot.at(t) : QColor(150, 150, 150));
      p.drawRoundedRect(QRectF(1, 1, 8, 8), 2, 2);
    }
    tabs_->addTab(QIcon(pm), t);
    auto* page = new RibbonPage;
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(6, 2, 6, 2);
    row->setSpacing(0);
    for (auto& key : groupOrder) {
      if (!key.startsWith(t + "/")) continue;
      const QString groupName = key.mid(t.size() + 1);
      Group g;
      if (!page->groups.empty()) {
        g.divider = new QFrame;
        g.divider->setObjectName("ribbonDivider");
        g.divider->setFixedWidth(1);
        row->addSpacing(4);
        row->addWidget(g.divider);
        row->addSpacing(4);
      }
      // MatrixGold's ▾ group: the same commands folded into one button, shown only when the row runs out of room
      g.folded = new QToolButton;
      g.folded->setObjectName("rowGroup");
      g.folded->setPopupMode(QToolButton::InstantPopup);
      g.folded->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
      g.folded->setAutoRaise(true);
      g.folded->setToolTip(QString("<b>%1</b><br>%2 commands").arg(groupName).arg(0));
      auto* menu = new QMenu(g.folded);
      int n = 0;
      for (auto& c : cmds) {
        if (c.tab != t || c.group != groupName) continue;
        auto* b = makeRowButton(c);
        b->setToolTip(QString("<b>%1</b><br>%2<br><span style='color:#8f8f97'>%3</span>").arg(c.label, c.tip, groupName));
        row->addWidget(b);
        g.buttons.push_back(b);
        menu->addAction(c.dynamic ? withBolt(c.icon) : c.icon, c.label, this, [this, id = c.id] { emit run(id); })->setToolTip(c.tip);
        if (!n++) g.folded->setIcon(c.dynamic ? withBolt(c.icon) : c.icon);
      }
      g.folded->setMenu(menu);
      g.folded->setText(groupName + " ▾");
      g.folded->setToolTip(QString("<b>%1</b><br>%2 commands").arg(groupName).arg(n));
      g.folded->hide();
      row->addWidget(g.folded);
      page->groups.push_back(std::move(g));
    }
    row->addStretch();
    page->ribbon = this;
    pages_->addWidget(page);
  }
  // MatrixGold's search: typing shows every matching command as a "Filtered Commands" row; Enter runs the first
  filtered_ = new QWidget;
  filtered_->setObjectName("filteredRow");
  auto* frow = new QHBoxLayout(filtered_);
  frow->setContentsMargins(6, 2, 6, 2);
  frow->setSpacing(0);
  pages_->addWidget(filtered_);
  all_ = cmds;
  connect(search_, &QLineEdit::textChanged, this, [this](const QString& text) { filter(text); });
  connect(search_, &QLineEdit::returnPressed, this, [this] {
    for (auto* b : filtered_->findChildren<QToolButton*>("filteredCmd")) { const QString id = b->property("cmdId").toString(); search_->clear(); emit run(id); return; }
  });
  applyLook();
}

QToolButton* Ribbon::makeRowButton(const Command& c) {
  auto* b = new QToolButton;
  b->setObjectName("rowCmd");
  b->setProperty("cmdId", c.id);
  b->setProperty("label", c.label);
  b->setIcon(c.dynamic ? withBolt(c.icon) : c.icon);
  b->setText(c.label);
  b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
  b->setAutoRaise(true);
  connect(b, &QToolButton::clicked, this, [this, id = c.id] { emit run(id); });
  return b;
}

void Ribbon::filter(const QString& text) {
  auto* row = static_cast<QHBoxLayout*>(filtered_->layout());
  while (QLayoutItem* it = row->takeAt(0)) { if (it->widget()) { it->widget()->hide(); it->widget()->deleteLater(); } delete it; }
  const QString q = text.trimmed();
  if (q.isEmpty()) {
    pages_->setCurrentIndex(tabs_->currentIndex());
    if (folded_) pages_->hide();
    return;
  }
  auto* title = new QLabel("Filtered\nCommands");
  title->setObjectName("filteredTitle");
  row->addWidget(title);
  row->addSpacing(8);
  int n = 0;
  QStringList seen;
  for (auto& c : all_) {
    if (seen.contains(c.id) || c.tab == "File" && c.group == "Exchange") continue;
    if (!c.label.contains(q, Qt::CaseInsensitive) && !c.tip.contains(q, Qt::CaseInsensitive) && !c.group.contains(q, Qt::CaseInsensitive)) continue;
    seen << c.id;
    auto* b = makeRowButton(c);
    b->setObjectName("filteredCmd");
    b->setToolTip(QString("<b>%1</b><br>%2<br><span style='color:#8f8f97'>%3 ▸ %4</span>").arg(c.label, c.tip, c.tab, c.group));
    connect(b, &QToolButton::clicked, search_, &QLineEdit::clear);
    row->addWidget(b);
    if (++n == 40) break;
  }
  if (!n) {
    auto* none = new QLabel("No command matches “" + q.toHtmlEscaped() + "”");
    none->setObjectName("hint");
    row->addWidget(none);
  }
  row->addStretch();
  applyLook();
  pages_->setCurrentWidget(filtered_);
  if (folded_) peek();
}

void Ribbon::applyLook() {
  // ribbon settings (right-click the ribbon): labels on/off, large or small icons
  const QSettings st;
  const bool labels = st.value("ribbon/labels", true).toBool();
  const int icon = st.value("ribbon/smallIcons", false).toBool() ? 28 : 40;
  buttonW_ = labels ? 90 : icon + 18;
  pages_->setFixedHeight(icon + (labels ? 40 : 22));
  QFont small = font();
  small.setPixelSize(11);  // the stylesheet's size: measure with it, not the default font
  for (const char* name : {"rowCmd", "filteredCmd", "rowGroup"})
    for (auto* b : pages_->findChildren<QToolButton*>(name)) {
      const QString label = b->property("label").toString().isEmpty() ? b->text() : b->property("label").toString();
      if (b->property("label").toString().isEmpty()) b->setProperty("label", label);
      b->setIconSize(QSize(icon, icon));
      b->setToolButtonStyle(labels ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly);
      b->setText(QFontMetrics(small).elidedText(label, Qt::ElideRight, buttonW_ - 6));  // "Gems on Cu…", like MatrixGold
      b->setFixedWidth(buttonW_);  // equal buttons; the full name is in the tooltip
    }
  for (int i = 0; i < pages_->count(); i++) if (auto* p = dynamic_cast<RibbonPage*>(pages_->widget(i))) p->fit();
}

void RibbonPage::fit() {
  // fold groups, the biggest first, until the row fits; unfold them again when there is room
  const int bw = ribbon ? ribbon->buttonW_ : 90, avail = width() - 12;
  auto full = [&](const Group& g) { return int(g.buttons.size()) * bw; };
  std::vector<bool> fold(groups.size(), false);
  int total = 0;
  for (auto& g : groups) total += full(g) + (g.divider ? 9 : 0);
  while (total > avail) {
    int pick = -1;
    for (size_t i = 0; i < groups.size(); i++)
      if (!fold[i] && groups[i].buttons.size() > 1 && (pick < 0 || groups[i].buttons.size() > groups[size_t(pick)].buttons.size())) pick = int(i);
    if (pick < 0) break;
    fold[size_t(pick)] = true;
    total -= full(groups[size_t(pick)]) - bw;
  }
  for (size_t i = 0; i < groups.size(); i++) {
    for (auto* b : groups[i].buttons) b->setVisible(!fold[i]);
    groups[i].folded->setVisible(fold[i]);
  }
}

void RibbonPage::resizeEvent(QResizeEvent* e) {
  QWidget::resizeEvent(e);
  fit();
}

void Ribbon::setCurrentTab(const QString& tab) {
  int i = tabNames_.indexOf(tab);
  if (i >= 0) tabs_->setCurrentIndex(i);
}
