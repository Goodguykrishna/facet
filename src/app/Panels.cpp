#include "Panels.h"
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QApplication>
#include <QInputDialog>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QMouseEvent>
#include <QMimeData>
#include <QDrag>
#include <QTabBar>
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
  setAcceptDrops(true);
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(4, 4, 4, 4);
  v->setSpacing(4);
  auto* top = new QHBoxLayout;
  bar_ = new QTabBar;
  bar_->setObjectName("quickTabs");
  bar_->setExpanding(false);
  bar_->setDrawBase(false);
  bar_->setUsesScrollButtons(true);
  bar_->setContextMenuPolicy(Qt::CustomContextMenu);
  top->addWidget(bar_, 1);
  auto* plus = new QToolButton;
  plus->setObjectName("quickAddTab");
  plus->setText("+");
  plus->setToolTip("New Quick Commands tab");
  plus->setAutoRaise(true);
  top->addWidget(plus);
  v->addLayout(top);
  gridHost_ = new QWidget;
  gridHost_->setObjectName("quickGrid");
  grid_ = new QGridLayout(gridHost_);
  grid_->setContentsMargins(0, 0, 0, 0);
  grid_->setSpacing(2);
  scroll_ = new QScrollArea;  // with names on, a long tab scrolls instead of squeezing
  scroll_->setWidget(gridHost_);
  scroll_->setWidgetResizable(true);
  scroll_->setFrameShape(QFrame::NoFrame);
  scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  v->addWidget(scroll_, 1);
  names_ = QSettings().value("quick/names", true).toBool();
  gridHost_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(gridHost_, &QWidget::customContextMenuRequested, this, [this](QPoint pt) {
    QMenu m;
    m.addAction(names_ ? "Icons Only" : "Show Names", this, [this] { toggleNames(); });
    m.addAction("Reset Quick Commands", this, [this] { emit resetRequested(); });
    m.exec(gridHost_->mapToGlobal(pt));
  });
  connect(bar_, &QTabBar::currentChanged, this, [this] { fill(); });
  connect(plus, &QToolButton::clicked, this, [this] {
    bool ok = false;
    const QString name = QInputDialog::getText(this, "Quick Commands", "Name of the new tab:", QLineEdit::Normal, QString("Tab %1").arg(tabs_.size() + 1), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    tabs_.push_back({name.trimmed(), {}});
    emit tabsChanged(tabs_);
  });
  connect(bar_, &QTabBar::customContextMenuRequested, this, [this](QPoint pt) {
    const int t = bar_->tabAt(pt);
    if (t < 0) return;
    QMenu m;
    m.addAction("Rename Tab…", this, [this, t] {
      bool ok = false;
      const QString name = QInputDialog::getText(this, "Quick Commands", "Tab name:", QLineEdit::Normal, tabs_[size_t(t)].first, &ok);
      if (ok && !name.trimmed().isEmpty()) { tabs_[size_t(t)].first = name.trimmed(); emit tabsChanged(tabs_); }
    });
    auto* del = m.addAction("Delete Tab", this, [this, t] { tabs_.erase(tabs_.begin() + t); emit tabsChanged(tabs_); });
    del->setEnabled(tabs_.size() > 1);
    m.addSeparator();
    m.addAction("Reset Quick Commands", this, [this] { emit resetRequested(); });
    m.exec(bar_->mapToGlobal(pt));
  });
}

int QuickCommandsPanel::currentTab() const { return std::clamp(bar_->currentIndex(), 0, std::max(0, int(tabs_.size()) - 1)); }

void QuickCommandsPanel::build(const std::vector<Command>& cmds, const QuickTabs& tabs, const std::vector<Command>& extra) {
  cmds_ = cmds;
  extra_ = extra;
  tabs_ = tabs.empty() ? QuickTabs{{"Main", {}}} : tabs;
  const int keep = bar_->currentIndex();
  const QSignalBlocker block(bar_);  // the tab list is being replaced: fill once at the end
  while (bar_->count()) bar_->removeTab(0);
  for (auto& [name, ids] : tabs_) bar_->addTab(name);
  bar_->setCurrentIndex(std::clamp(keep, 0, bar_->count() - 1));
  bar_->setVisible(tabs_.size() > 1 || true);
  fill();
}

void QuickCommandsPanel::fill() {
  while (QLayoutItem* it = grid_->takeAt(0)) { if (it->widget()) { it->widget()->hide(); it->widget()->deleteLater(); } delete it; }  // later: the click that got here may be on one of them
  for (int r = 0; r < grid_->rowCount(); r++) grid_->setRowStretch(r, 0);
  if (tabs_.empty()) return;
  const int cols = cols_ = columns();
  colW_ = colWidth();
  int i = 0;
  auto add = [&](const Command& c, std::function<void()> run, const QString& id) {
    auto* b = new QToolButton;
    b->setObjectName("quickCmd");
    b->setIcon(c.dynamic ? withBolt(c.icon) : c.icon);
    b->setIconSize(names_ ? QSize(24, 24) : QSize(28, 28));
    b->setText(c.label);
    b->setToolButtonStyle(names_ ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    if (names_) {  // icon and its name: no hovering to find out what a ring icon is
      const int w = colWidth();
      b->setFixedWidth(w);
      QFont f = b->font();
      f.setPixelSize(11);
      b->setText(QFontMetrics(f).elidedText(c.label, Qt::ElideRight, w - 24 - 18));
    }
    b->setToolTip("<b>" + c.label + "</b>" + (c.dynamic ? QString(" ⚡") : QString()) + "<br>" + c.tip);
    b->setAutoRaise(true);
    b->setProperty("cmdId", id);
    connect(b, &QToolButton::clicked, this, run);
    if (!id.isEmpty()) {
      b->installEventFilter(this);  // drag to move it
      b->setContextMenuPolicy(Qt::CustomContextMenu);
      connect(b, &QWidget::customContextMenuRequested, this, [this, b, id](QPoint pt) {
        QMenu m;
        m.addAction("Remove from this tab", this, [this, id] {
          auto& ids = tabs_[size_t(currentTab())].second;
          ids.removeAll(id);
          emit tabsChanged(tabs_);
        });
        m.addAction(names_ ? "Icons Only" : "Show Names", this, [this] { toggleNames(); });
        m.addAction("Reset Quick Commands", this, [this] { emit resetRequested(); });
        m.addSeparator();
        m.addAction("Add more: drag a command here from the ribbon")->setEnabled(false);
        m.exec(b->mapToGlobal(pt));
      });
    }
    grid_->addWidget(b, i / cols, i % cols);
    i++;
  };
  for (auto& c : extra_) add(c, c.run, QString());
  for (auto& id : tabs_[size_t(currentTab())].second)
    for (auto& c : cmds_)
      if (c.id == id) { add(c, [this, id] { emit run(id); }, id); break; }
  if (tabs_[size_t(currentTab())].second.isEmpty()) {
    auto* hint = new QLabel("Drag commands here from the ribbon");
    hint->setObjectName("hint");
    hint->setWordWrap(true);
    grid_->addWidget(hint, i / cols + 1, 0, 1, cols);
    i += cols;
  }
  grid_->setRowStretch(i / cols + 1, 1);
  grid_->setColumnStretch(cols, 1);
}

bool QuickCommandsPanel::eventFilter(QObject* o, QEvent* e) {
  auto* b = qobject_cast<QToolButton*>(o);
  if (!b) return QWidget::eventFilter(o, e);
  if (e->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(e)->button() == Qt::LeftButton) {
    pressAt_ = static_cast<QMouseEvent*>(e)->pos();
    pressId_ = b->property("cmdId").toString();
  } else if (e->type() == QEvent::MouseMove && (static_cast<QMouseEvent*>(e)->buttons() & Qt::LeftButton) && !pressId_.isEmpty() &&
             (static_cast<QMouseEvent*>(e)->pos() - pressAt_).manhattanLength() > QApplication::startDragDistance()) {
    auto* drag = new QDrag(b);
    auto* md = new QMimeData;
    md->setData(kCommandMime, pressId_.toUtf8());
    md->setProperty("fromQuick", true);
    drag->setMimeData(md);
    drag->setPixmap(b->icon().pixmap(28, 28));
    b->setDown(false);
    pressId_.clear();
    drag->exec(Qt::MoveAction | Qt::CopyAction);
    return true;
  }
  return QWidget::eventFilter(o, e);
}

int QuickCommandsPanel::columns() const {
  const int w = scroll_->viewport()->width() > 50 ? scroll_->viewport()->width() : width() - 8;
  return names_ ? std::clamp(w / 104, 1, 4) : std::clamp((w + 2) / 38, 3, 12);
}
int QuickCommandsPanel::colWidth() const {
  const int w = scroll_->viewport()->width() > 50 ? scroll_->viewport()->width() : width() - 8;
  return std::max(80, (w - 2 * (columns() - 1)) / columns());
}
void QuickCommandsPanel::toggleNames() {
  names_ = !names_;
  QSettings().setValue("quick/names", names_);
  fill();
}

void QuickCommandsPanel::resizeEvent(QResizeEvent* e) {
  QWidget::resizeEvent(e);
  if (columns() != cols_ || (names_ && colWidth() != colW_)) fill();  // reflow instead of squeezing the buttons over each other
}

int QuickCommandsPanel::indexAt(QPoint p) const {
  // the command under the drop point (or after the last); the fixed tools at the start don't count
  const int fixed = int(extra_.size());
  int idx = 0;
  for (int k = 0; k < grid_->count(); k++) {
    QWidget* w = grid_->itemAt(k)->widget();
    if (!w || w->property("cmdId").toString().isEmpty()) continue;
    const QRect r(w->mapTo(this, QPoint(0, 0)), w->size());
    if (p.y() > r.bottom() || (p.y() >= r.top() && p.x() > r.center().x())) idx++;
  }
  (void)fixed;
  return idx;
}

void QuickCommandsPanel::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasFormat(kCommandMime)) e->acceptProposedAction(); }
void QuickCommandsPanel::dragMoveEvent(QDragMoveEvent* e) { if (e->mimeData()->hasFormat(kCommandMime)) e->acceptProposedAction(); }
void QuickCommandsPanel::dropEvent(QDropEvent* e) {
  const QString id = QString::fromUtf8(e->mimeData()->data(kCommandMime));
  if (id.isEmpty() || tabs_.empty()) return;
  auto& ids = tabs_[size_t(currentTab())].second;
  int at = indexAt(e->position().toPoint());
  const int was = int(ids.indexOf(id));
  if (was >= 0) { ids.removeAt(was); if (was < at) at--; }  // a move within the tab
  ids.insert(std::clamp(at, 0, int(ids.size())), id);
  e->acceptProposedAction();
  emit tabsChanged(tabs_);
}

RecentCommandsPanel::RecentCommandsPanel(QWidget* parent) : QWidget(parent) {
  setObjectName("recentPanel");
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(4, 4, 4, 4);
  list_ = new QListWidget;
  list_->setObjectName("recentList");
  list_->setIconSize(QSize(24, 24));
  list_->setToolTip("Click to run again · Shift-click: with last time's values");
  v->addWidget(list_);
  connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) { if (!it->data(Qt::UserRole).toString().isEmpty()) emit run(it->data(Qt::UserRole).toString()); });
}

void RecentCommandsPanel::show(const std::vector<Command>& cmds, const QStringList& ids) {
  list_->clear();
  for (auto& id : ids)
    for (auto& c : cmds)
      if (c.id == id) {
        auto* it = new QListWidgetItem(c.dynamic ? withBolt(c.icon) : c.icon, c.label);
        it->setData(Qt::UserRole, id);
        it->setToolTip(c.tip);
        list_->addItem(it);
        break;
      }
  if (!list_->count()) {
    auto* it = new QListWidgetItem("Commands you run show up here");
    it->setFlags(Qt::NoItemFlags);
    list_->addItem(it);
  }
}

int RecentCommandsPanel::count() const {
  int n = 0;
  for (int i = 0; i < list_->count(); i++) n += !list_->item(i)->data(Qt::UserRole).toString().isEmpty();
  return n;
}

DisplayModesPanel::DisplayModesPanel(QWidget* parent) : QWidget(parent) {
  setObjectName("displayPanel");
  grid_ = new QGridLayout(this);
  grid_->setContentsMargins(6, 6, 6, 6);
  grid_->setSpacing(4);
  group_ = new QButtonGroup(this);
  group_->setExclusive(true);
}

void DisplayModesPanel::addMode(const QString& name, const QIcon& icon, std::function<void(bool allViews)> apply, bool checked) {
  auto* b = new QToolButton;
  b->setObjectName("displayMode");
  b->setIcon(icon);
  b->setIconSize(QSize(30, 30));
  b->setText(name);
  b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
  b->setCheckable(true);
  b->setChecked(checked);
  b->setToolTip("<b>" + name + "</b><br>Click: the active view · right-click: all views");
  group_->addButton(b);
  connect(b, &QToolButton::clicked, this, [apply] { apply(false); });
  b->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(b, &QWidget::customContextMenuRequested, this, [b, apply] { b->setChecked(true); apply(true); });
  b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  const int n = int(group_->buttons().size()) - 1;
  grid_->addWidget(b, n / 3, n % 3);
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
  search_ = new QLineEdit;
  search_->setObjectName("projectsSearch");
  search_->setPlaceholderText("Search name, customer, job no., tags");
  search_->setClearButtonEnabled(true);
  connect(search_, &QLineEdit::textChanged, this, [this] { filter(); });
  v->addWidget(search_);
  list_ = new QListWidget;
  list_->setObjectName("projectsList");
  list_->setViewMode(QListView::IconMode);
  list_->setIconSize(QSize(96, 72));
  list_->setGridSize(QSize(108, 116));  // name and customer under the picture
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

void ProjectsPanel::filter() {
  const QStringList words = search_->text().split(' ', Qt::SkipEmptyParts);
  for (int i = 0; i < list_->count(); i++) {
    auto* it = list_->item(i);
    const QString hay = it->data(Qt::UserRole + 1).toString();
    bool hit = true;
    for (auto& w : words) hit &= hay.contains(w, Qt::CaseInsensitive);
    it->setHidden(!hay.isEmpty() && !hit);
  }
}

void ProjectsPanel::refresh() {
  const QString dir = folder();
  where_->setText(QDir::toNativeSeparators(dir).replace(QDir::homePath(), "~"));
  where_->setToolTip(dir);
  if (!watch_->directories().isEmpty()) watch_->removePaths(watch_->directories());
  if (QFileInfo(dir).isDir()) watch_->addPath(dir);
  // the picture is read from inside each .facet, once per file version
  struct Card { qint64 stamp; QIcon icon; QJsonObject job; };
  static std::map<QString, Card> cache;
  const QFileInfoList files = QDir(dir).entryInfoList({"*.facet"}, QDir::Files, QDir::Time);
  list_->clear();
  for (const QFileInfo& fi : files) {
    QIcon icon;
    QJsonObject job;
    auto c = cache.find(fi.absoluteFilePath());
    if (c != cache.end() && c->second.stamp == fi.lastModified().toMSecsSinceEpoch()) { icon = c->second.icon; job = c->second.job; }
    else {
      QPixmap pm;
      QFile f(fi.absoluteFilePath());
      if (fi.size() < (64 << 20) && f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        pm.loadFromData(QByteArray::fromBase64(o.value("thumbnail").toString().toLatin1()), "PNG");
        job = o.value("job").toObject();
      }
      if (pm.isNull()) {  // saved before pictures were kept: a plain card
        pm = QPixmap(96, 72);
        pm.fill(QColor(48, 48, 54));
        QPainter p(&pm);
        p.setPen(QColor(150, 150, 158));
        p.drawText(pm.rect(), Qt::AlignCenter, ".facet");
      }
      for (auto& [name, colour] : jobStatuses())  // the job's stage as a dot in the corner
        if (name == job["status"].toString() && name != "Design") {
          pm = pm.scaled(96, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation);
          QPainter p(&pm);
          p.setRenderHint(QPainter::Antialiasing);
          p.setPen(QPen(QColor(20, 20, 24), 1.5));
          p.setBrush(colour);
          p.drawEllipse(QRectF(pm.width() - 15, 3, 12, 12));
        }
      icon = QIcon(pm);
      cache[fi.absoluteFilePath()] = {fi.lastModified().toMSecsSinceEpoch(), icon, job};
    }
    const QString customer = job["customer"].toString(), jobNo = job["jobNo"].toString();
    auto* it = new QListWidgetItem(icon, customer.isEmpty() ? fi.completeBaseName() : fi.completeBaseName() + "\n" + customer);
    it->setData(Qt::UserRole, fi.absoluteFilePath());
    // what the search looks through
    it->setData(Qt::UserRole + 1, QStringList{fi.completeBaseName(), customer, jobNo, job["designer"].toString(), job["tags"].toString(), job["status"].toString()}.join(' '));
    QStringList tip{"<b>" + fi.fileName().toHtmlEscaped() + "</b>"};
    for (auto [key, label] : std::vector<std::pair<const char*, const char*>>{{"customer", "Customer"}, {"jobNo", "Job"}, {"designer", "Designer"}, {"status", "Status"}, {"fingerSize", "Finger size"}, {"tags", "Tags"}})
      if (!job[key].toString().isEmpty()) tip << QString(label) + ": " + job[key].toString().toHtmlEscaped();
    if (const int t = job["cadSeconds"].toInt()) tip << QString("CAD time: %1 h %2 min").arg(t / 3600).arg(t / 60 % 60);
    tip << fi.lastModified().toString("d MMM yyyy, HH:mm");
    it->setToolTip(tip.join("<br>"));
    list_->addItem(it);
  }
  filter();
  if (files.isEmpty()) {
    auto* it = new QListWidgetItem("Designs you save here show up as pictures");
    it->setFlags(Qt::NoItemFlags);
    list_->addItem(it);
  }
}
