#include "Panels.h"
#include <map>
#include <QPainter>
#include <QDateTime>
#include <QFileDialog>
#include <QPushButton>
#include <QUrl>
#include <QDesktopServices>
#include <QStandardPaths>
#include <QJsonObject>
#include <QJsonDocument>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QFileSystemWatcher>
#include <QListWidget>
#include <QMenu>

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
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(6, 6, 6, 6);
  v->setSpacing(4);
  recentLabel_ = new QLabel("RECENT");
  recentLabel_->setObjectName("section");
  recentLabel_->hide();
  v->addWidget(recentLabel_);
  recent_ = new QHBoxLayout;
  recent_->setSpacing(2);
  v->addLayout(recent_);
  grid_ = new QGridLayout;
  grid_->setSpacing(2);
  v->addLayout(grid_, 1);
}

void QuickCommandsPanel::setRecent(const std::vector<Command>& cmds, const QStringList& ids) {
  while (QLayoutItem* it = recent_->takeAt(0)) { if (it->widget()) it->widget()->deleteLater(); delete it; }  // later: the click that got here may be on one of them
  int n = 0;
  for (auto& id : ids)
    for (auto& c : cmds)
      if (c.id == id) {
        auto* b = new QToolButton;
        b->setObjectName("quickCmd");
        b->setIcon(c.icon);
        b->setIconSize(QSize(20, 20));
        b->setText(c.label);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setToolTip("<b>" + c.label + "</b> (recent)<br>" + c.tip + "<br><i>Shift-click: last time's values</i>");
        b->setAutoRaise(true);
        connect(b, &QToolButton::clicked, this, [this, id] { emit run(id); });
        recent_->addWidget(b);
        n++;
        break;
      }
  recent_->addStretch();
  recentLabel_->setVisible(n > 0);
}

void QuickCommandsPanel::build(const std::vector<Command>& cmds, const QStringList& ids, const std::vector<Command>& extra) {
  while (QLayoutItem* it = grid_->takeAt(0)) { if (it->widget()) it->widget()->deleteLater(); delete it; }  // rebuilt when the user adds / removes one
  for (int r = 0; r < grid_->rowCount(); r++) grid_->setRowStretch(r, 0);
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
      if (c.id == id) {
        add(c, [this, id] { emit run(id); });
        auto* b = static_cast<QToolButton*>(grid_->itemAt(grid_->count() - 1)->widget());
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(b, &QWidget::customContextMenuRequested, this, [this, b, id](QPoint pt) {
          QMenu m;
          m.addAction("Remove from Quick Commands", this, [this, id] { emit removeRequested(id); });
          m.addAction("Reset Quick Commands", this, [this] { emit resetRequested(); });
          m.addSeparator();
          m.addAction("Add more: right-click any command on the ribbon")->setEnabled(false);
          m.exec(b->mapToGlobal(pt));
        });
        break;
      }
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

// ---------------------------------------------------------------- Projects

QString ProjectsPanel::folder() {
  return QSettings().value("prefs/projectsFolder", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/Facet").toString();
}

ProjectsPanel::ProjectsPanel(QWidget* parent) : QWidget(parent) {
  setObjectName("projectsPanel");
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(6, 6, 6, 6);
  v->setSpacing(4);
  auto* row = new QHBoxLayout;
  where_ = new QLabel;
  where_->setObjectName("hint");
  where_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  row->addWidget(where_, 1);
  auto* pick = new QPushButton("Folder…");
  pick->setToolTip("Choose the folder your designs are kept in");
  connect(pick, &QPushButton::clicked, this, [this] {
    const QString d = QFileDialog::getExistingDirectory(this, "Projects folder", folder());
    if (d.isEmpty()) return;
    QSettings().setValue("prefs/projectsFolder", d);
    refresh();
  });
  row->addWidget(pick);
  auto* reveal = new QPushButton("Show");
  reveal->setToolTip("Open the folder in Finder / Explorer");
  connect(reveal, &QPushButton::clicked, this, [] { QDir().mkpath(folder()); QDesktopServices::openUrl(QUrl::fromLocalFile(folder())); });
  row->addWidget(reveal);
  v->addLayout(row);
  list_ = new QListWidget;
  list_->setObjectName("projectsList");
  list_->setViewMode(QListView::IconMode);
  list_->setIconSize(QSize(96, 72));
  list_->setGridSize(QSize(108, 100));
  list_->setResizeMode(QListView::Adjust);
  list_->setMovement(QListView::Static);
  list_->setWordWrap(true);
  list_->setTextElideMode(Qt::ElideMiddle);
  connect(list_, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { emit open(it->data(Qt::UserRole).toString()); });
  v->addWidget(list_, 1);
  watch_ = new QFileSystemWatcher(this);
  connect(watch_, &QFileSystemWatcher::directoryChanged, this, [this] { refresh(); });
}

void ProjectsPanel::showEvent(QShowEvent* e) {
  QWidget::showEvent(e);
  refresh();
}

int ProjectsPanel::count() const {
  int n = 0;
  for (int i = 0; i < list_->count(); i++) n += !list_->item(i)->data(Qt::UserRole).toString().isEmpty();
  return n;
}

void ProjectsPanel::refresh() {
  const QString dir = folder();
  where_->setText(QDir::toNativeSeparators(dir).replace(QDir::homePath(), "~"));
  where_->setToolTip(dir);
  if (!watch_->directories().isEmpty()) watch_->removePaths(watch_->directories());
  if (QFileInfo(dir).isDir()) watch_->addPath(dir);
  // the picture is read from inside each .facet, once per file version
  static std::map<QString, std::pair<qint64, QIcon>> cache;
  const QFileInfoList files = QDir(dir).entryInfoList({"*.facet"}, QDir::Files, QDir::Time);
  list_->clear();
  for (const QFileInfo& fi : files) {
    QIcon icon;
    auto c = cache.find(fi.absoluteFilePath());
    if (c != cache.end() && c->second.first == fi.lastModified().toMSecsSinceEpoch()) icon = c->second.second;
    else {
      QPixmap pm;
      QFile f(fi.absoluteFilePath());
      if (fi.size() < (64 << 20) && f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        pm.loadFromData(QByteArray::fromBase64(o.value("thumbnail").toString().toLatin1()), "PNG");
      }
      if (pm.isNull()) {  // saved before pictures were kept: a plain card
        pm = QPixmap(96, 72);
        pm.fill(QColor(48, 48, 54));
        QPainter p(&pm);
        p.setPen(QColor(150, 150, 158));
        p.drawText(pm.rect(), Qt::AlignCenter, ".facet");
      }
      icon = QIcon(pm);
      cache[fi.absoluteFilePath()] = {fi.lastModified().toMSecsSinceEpoch(), icon};
    }
    auto* it = new QListWidgetItem(icon, fi.completeBaseName());
    it->setData(Qt::UserRole, fi.absoluteFilePath());
    it->setToolTip(fi.fileName() + "\n" + fi.lastModified().toString("d MMM yyyy, HH:mm"));
    list_->addItem(it);
  }
  if (files.isEmpty()) {
    auto* it = new QListWidgetItem("Designs you save here show up as pictures");
    it->setFlags(Qt::NoItemFlags);
    list_->addItem(it);
  }
}
