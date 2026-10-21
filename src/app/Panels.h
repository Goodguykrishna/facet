// Blender-style side editors.
//  PropertiesEditor: one panel with a column of icon tabs (Blender's Properties editor); one topic shows at a time.
#pragma once
#include <QUrl>
#include <functional>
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
class QuickCommandsPanel : public QWidget {
  Q_OBJECT
 public:
  explicit QuickCommandsPanel(QWidget* parent = nullptr);
  /** extra: tools that are not commands (select, move…) as {label, icon, run}. */
  void build(const std::vector<Command>& cmds, const QStringList& ids, const std::vector<Command>& extra);
  /** MatrixGold's Recent Commands: the last few, newest first, above the grid. */
  void setRecent(const std::vector<Command>& cmds, const QStringList& ids);
 signals:
  void run(const QString& commandId);
  void removeRequested(const QString& commandId);
  void resetRequested();
 private:
  class QGridLayout* grid_;
  class QHBoxLayout* recent_ = nullptr;
  class QLabel* recentLabel_ = nullptr;
};

/** MatrixGold's Display Modes: big buttons, one per shading. */
class DisplayModesPanel : public QWidget {
  Q_OBJECT
 public:
  explicit DisplayModesPanel(QWidget* parent = nullptr);
  void addMode(const QString& name, const QIcon& icon, std::function<void()> apply, bool checked = false);
 private:
  class QHBoxLayout* row_;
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
  class QListWidget* list_;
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
