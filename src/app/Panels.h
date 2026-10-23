// Blender-style side editors.
//  PropertiesEditor: one panel with a column of icon tabs (Blender's Properties editor); one topic shows at a time.
#pragma once
#include <QUrl>
#include <functional>
#include <QColor>
#include <QIcon>
#include <QWidget>
#include <map>
#include <vector>

#include "Ribbon.h"  // Command

class QStackedWidget;
class QToolButton;
class QVBoxLayout;
class QLineEdit;
class QLabel;
class QButtonGroup;

class PropertiesEditor : public QWidget {
  Q_OBJECT
 public:
  explicit PropertiesEditor(QWidget* parent = nullptr);
  /** A page behind an icon tab. `title` heads the page and is the tab's tooltip. */
  void addPage(const QString& id, const QIcon& icon, const QString& title, QWidget* page);
  void setCurrent(const QString& id);
  QString current() const { return current_; }
  QWidget* page(const QString& id) const;

 signals:
  void currentChanged(const QString& id);

 private:
  QVBoxLayout* tabs_;
  QStackedWidget* stack_;
  QButtonGroup* group_;
  std::map<QString, std::pair<QToolButton*, QWidget*>> pages_;
  QString current_;
};


/** MatrixGold's Quick Commands: the commands used all day as a grid of icons (tooltips name them). */
using QuickTabs = std::vector<std::pair<QString, QStringList>>;  // (tab name, command ids)
/** A job's stage, with the colour its badge shows in Projects (MatrixGold's job-bag status). */
inline std::vector<std::pair<QString, QColor>> jobStatuses() {
  return {{"Design", QColor(138, 138, 146)}, {"Awaiting approval", QColor(224, 164, 58)}, {"Approved", QColor(76, 175, 106)},
          {"In production", QColor(74, 143, 224)}, {"Delivered", QColor(154, 106, 224)}};
}
inline constexpr const char* kCommandMime = "application/x-facet-command";

/** MatrixGold's Quick Commands: your own tabs of commands. Drag a command in from the ribbon (or drag one to move it),
    right-click to remove; "+" adds a tab, right-click a tab to rename or delete it. */
class QuickCommandsPanel : public QWidget {
  Q_OBJECT
 public:
  explicit QuickCommandsPanel(QWidget* parent = nullptr);
  /** extra: tools that are not commands (select, move…), always first on every tab. */
  void build(const std::vector<Command>& cmds, const QuickTabs& tabs, const std::vector<Command>& extra);
  int currentTab() const;
  QuickTabs tabs() const { return tabs_; }
 signals:
  void run(const QString& commandId);
  void tabsChanged(const QuickTabs& tabs);  // the owner saves and rebuilds
  void resetRequested();
 protected:
  void dragEnterEvent(class QDragEnterEvent* e) override;
  void dragMoveEvent(class QDragMoveEvent* e) override;
  void dropEvent(class QDropEvent* e) override;
  bool eventFilter(QObject* o, QEvent* e) override;
  void resizeEvent(class QResizeEvent* e) override;
 private:
  void fill();
  int columns() const;  // as many 36 px buttons as the panel's width holds (names on: ~104 px cells)
  int colWidth() const;
  void toggleNames();
  int cols_ = 0, colW_ = 0;
  bool names_ = true;  // icon + name (default) or icons only; right-click switches
  class QScrollArea* scroll_;
  int indexAt(QPoint p) const;  // where a drop lands in the current tab's list
  class QTabBar* bar_;
  class QGridLayout* grid_;
  class QWidget* gridHost_;
  std::vector<Command> cmds_, extra_;
  QuickTabs tabs_;
  QPoint pressAt_;
  QString pressId_;
};

/** MatrixGold's Recent Commands: the last commands you ran, newest first; click to run again (Shift: last values). */
class RecentCommandsPanel : public QWidget {
  Q_OBJECT
 public:
  explicit RecentCommandsPanel(QWidget* parent = nullptr);
  void show(const std::vector<Command>& cmds, const QStringList& ids);
  int count() const;
 signals:
  void run(const QString& commandId);
 private:
  class QListWidget* list_;
};

/** MatrixGold's Display Modes: big buttons, one per shading. */
class DisplayModesPanel : public QWidget {
  Q_OBJECT
 public:
  explicit DisplayModesPanel(QWidget* parent = nullptr);
  void addMode(const QString& name, const QIcon& icon, std::function<void(bool allViews)> apply, bool checked = false);  // click: the active view; right-click: every view
 private:
  class QGridLayout* grid_;  // three to a row: every name reads whole in the narrow column
  QButtonGroup* group_;
};

/** MatrixGold's Projects: the designs in your projects folder with their pictures; double-click opens one. */
class ProjectsPanel : public QWidget {
  Q_OBJECT
 public:
  explicit ProjectsPanel(QWidget* parent = nullptr);
  static QString folder();  // Settings ▸ General (default ~/Documents/Facet)
  void refresh();
  int count() const;
 signals:
  void open(const QString& file);
 protected:
  void showEvent(class QShowEvent* e) override;
 private:
  void filter();  // the search box: every word must match the name, customer, job no., designer, tags or status
  class QListWidget* list_;
  class QLineEdit* search_;
  class QLabel* where_;
  class QFileSystemWatcher* watch_;
};

/** Receives URLs the app hands to the system (QDesktopServices): the audit records them instead of opening Finder. */
class UrlSink : public QObject {
  Q_OBJECT
 public:
  using QObject::QObject;
  std::function<void(const QUrl&)> fn;
 public slots:
  void open(const QUrl& u) { if (fn) fn(u); }
};
