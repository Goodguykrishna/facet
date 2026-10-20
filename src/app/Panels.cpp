#include "Panels.h"

#include <QButtonGroup>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include "Icons.h"

// ---------------------------------------------------------------- Properties editor

PropertiesEditor::PropertiesEditor(QWidget* parent) : QWidget(parent) {
  setObjectName("propsEditor");
  auto* h = new QHBoxLayout(this);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(0);
  auto* strip = new QWidget;
  strip->setObjectName("iconTabs");
  tabs_ = new QVBoxLayout(strip);
  tabs_->setContentsMargins(2, 6, 2, 6);
  tabs_->setSpacing(2);
  tabs_->addStretch();
  h->addWidget(strip);
  stack_ = new QStackedWidget;
  stack_->setObjectName("propsStack");
  h->addWidget(stack_, 1);
  group_ = new QButtonGroup(this);
  group_->setExclusive(true);
}

void PropertiesEditor::addPage(const QString& id, const QIcon& icon, const QString& title, QWidget* page) {
  auto* b = new QToolButton;
  b->setObjectName("iconTab");
  b->setIcon(icon);
  b->setIconSize(QSize(16, 16));
  b->setCheckable(true);
  b->setToolTip(title);
  b->setText(title);  // for accessibility and the UI audit; shown as an icon only
  b->setToolButtonStyle(Qt::ToolButtonIconOnly);
  group_->addButton(b);
  tabs_->insertWidget(tabs_->count() - 1, b);
  page->setParent(stack_);
  stack_->addWidget(page);
  pages_[id] = {b, page};
  connect(b, &QToolButton::clicked, this, [this, id] { setCurrent(id); });
  if (current_.isEmpty()) setCurrent(id);
}

void PropertiesEditor::setCurrent(const QString& id) {
  auto it = pages_.find(id);
  if (it == pages_.end()) return;
  it->second.first->setChecked(true);
  stack_->setCurrentWidget(it->second.second);
  if (current_ != id) { current_ = id; emit currentChanged(id); }
}

QWidget* PropertiesEditor::page(const QString& id) const {
  auto it = pages_.find(id);
  return it == pages_.end() ? nullptr : it->second.second;
}

// ---------------------------------------------------------------- Quick Commands / Display Modes (MatrixGold)

QuickCommandsPanel::QuickCommandsPanel(QWidget* parent) : QWidget(parent) {
  setObjectName("quickPanel");
  grid_ = new QGridLayout(this);
  grid_->setContentsMargins(6, 6, 6, 6);
  grid_->setSpacing(2);
}

void QuickCommandsPanel::build(const std::vector<Command>& cmds, const QStringList& ids, const std::vector<Command>& extra) {
  int i = 0;
  const int cols = 6;
  auto add = [&](const Command& c, std::function<void()> run) {
    auto* b = new QToolButton;
    b->setObjectName("quickCmd");
    b->setIcon(c.icon);
    b->setIconSize(QSize(20, 20));
    b->setText(c.label);
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    b->setToolTip("<b>" + c.label + "</b><br>" + c.tip);
    b->setAutoRaise(true);
    connect(b, &QToolButton::clicked, this, run);
    grid_->addWidget(b, i / cols, i % cols);
    i++;
  };
  for (auto& c : extra) add(c, c.run);
  for (auto& id : ids)
    for (auto& c : cmds)
      if (c.id == id) { add(c, [this, id] { emit run(id); }); break; }
  grid_->setRowStretch(i / cols + 1, 1);
  grid_->setColumnStretch(cols, 1);
}

DisplayModesPanel::DisplayModesPanel(QWidget* parent) : QWidget(parent) {
  setObjectName("displayPanel");
  row_ = new QHBoxLayout(this);
  row_->setContentsMargins(6, 6, 6, 6);
  row_->setSpacing(4);
  row_->addStretch();
  group_ = new QButtonGroup(this);
  group_->setExclusive(true);
}

void DisplayModesPanel::addMode(const QString& name, const QIcon& icon, std::function<void()> apply, bool checked) {
  auto* b = new QToolButton;
  b->setObjectName("displayMode");
  b->setIcon(icon);
  b->setIconSize(QSize(34, 34));
  b->setText(name);
  b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
  b->setCheckable(true);
  b->setChecked(checked);
  b->setToolTip(name + " shading (all views)");
  group_->addButton(b);
  connect(b, &QToolButton::clicked, this, apply);
  row_->insertWidget(row_->count() - 1, b);
}
