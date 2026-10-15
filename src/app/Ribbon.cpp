#include "Ribbon.h"

#include <QCompleter>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QStackedWidget>
#include <QStringListModel>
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
  auto* h = new QHBoxLayout(top);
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
  h->addWidget(tabs_, 1);
  search_ = new QLineEdit;
  search_->setObjectName("cmdSearch");
  search_->setPlaceholderText("Search commands…   ⌘K");
  search_->setClearButtonEnabled(true);
  search_->setFixedWidth(260);
  search_->addAction(svgIcon("search", QColor(150, 150, 150)), QLineEdit::LeadingPosition);
  h->addWidget(search_);
  v->addWidget(top);
  pages_ = new QStackedWidget;
  pages_->setObjectName("ribbonPages");
  pages_->setFixedHeight(106);
  v->addWidget(pages_);
  connect(tabs_, &QTabBar::currentChanged, pages_, &QStackedWidget::setCurrentIndex);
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
  // tabs and groups in first-appearance order
  QStringList groupOrder;
  for (auto& c : cmds) {
    if (!tabNames_.contains(c.tab)) tabNames_ << c.tab;
    QString key = c.tab + "/" + c.group;
    if (!groupOrder.contains(key)) groupOrder << key;
  }
  for (auto& t : tabNames_) {
    tabs_->addTab(t.toUpper());
    auto* page = new QWidget;
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(6, 4, 6, 2);
    row->setSpacing(0);
    for (auto& key : groupOrder) {
      if (!key.startsWith(t + "/")) continue;
      const QString groupName = key.mid(t.size() + 1);
      auto* grp = new QFrame;
      grp->setObjectName("ribbonGroup");
      grp->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);  // full height: every caption on one baseline
      auto* gv = new QVBoxLayout(grp);
      gv->setContentsMargins(4, 0, 4, 0);
      gv->setSpacing(0);
      auto* buttons = new QHBoxLayout;
      buttons->setSpacing(1);
      QVBoxLayout* smallCol = nullptr;
      int inCol = 0;
      for (auto& c : cmds) {
        if (c.tab != t || c.group != groupName) continue;
        QToolButton* b;
        if (c.big) {
          b = makeButton(c, true);
          buttons->addWidget(b);
          smallCol = nullptr;
        } else {
          if (!smallCol || inCol == 3) {
            smallCol = new QVBoxLayout;
            smallCol->setSpacing(0);
            smallCol->setAlignment(Qt::AlignTop);
            buttons->addLayout(smallCol);
            inCol = 0;
          }
          b = makeButton(c, false);
          smallCol->addWidget(b);
          inCol++;
        }
        connect(b, &QToolButton::clicked, this, [this, id = c.id] { emit run(id); });
      }
      gv->addLayout(buttons, 1);
      gv->addStretch(0);
      auto* cap = new QLabel(groupName);
      cap->setObjectName("groupCaption");
      cap->setAlignment(Qt::AlignHCenter);
      gv->addWidget(cap);
      row->addWidget(grp);
    }
    row->addStretch();
    pages_->addWidget(page);
  }
  // command search: type a few letters, Enter runs it
  QStringList names;
  for (auto& c : cmds) names << c.label;
  names.removeDuplicates();
  auto* comp = new QCompleter(names, search_);
  comp->setCaseSensitivity(Qt::CaseInsensitive);
  comp->setFilterMode(Qt::MatchContains);
  search_->setCompleter(comp);
  auto launch = [this, cmds](const QString& text) {
    for (auto& c : cmds)
      if (c.label.compare(text, Qt::CaseInsensitive) == 0) {
        emit run(c.id);
        search_->clear();
        return;
      }
  };
  connect(comp, QOverload<const QString&>::of(&QCompleter::activated), this, launch);
  connect(search_, &QLineEdit::returnPressed, this, [this, launch] { launch(search_->text()); });
}

void Ribbon::setCurrentTab(const QString& tab) {
  int i = tabNames_.indexOf(tab);
  if (i >= 0) tabs_->setCurrentIndex(i);
}
