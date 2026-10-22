// Ribbon: tabs → captioned groups → large and small command buttons, plus quick-access buttons and command search.
#pragma once
#include <QIcon>
#include <QWidget>
#include <functional>
#include <vector>

class QTabBar;
class QStackedWidget;
class QLineEdit;
class QHBoxLayout;
class QGridLayout;
class QToolButton;

QIcon withBolt(const QIcon& icon);

struct Command {
  QString id, label, tip, tab, group;
  QIcon icon;
  bool big = false;
  std::function<void()> run;
  bool opensDialog = false;  // skipped by the automated button audit
  bool dynamic = false;      // parametric: reopen and change it later (F5) — MatrixGold's ⚡
};

class Ribbon : public QWidget {
  Q_OBJECT
 public:
  explicit Ribbon(QWidget* parent = nullptr);
  /** Builds all tabs/groups from the command list (tab/group order = first appearance). */
  void build(const std::vector<Command>& cmds, const std::vector<Command>& quick);
  void setCurrentTab(const QString& tab);
  QString currentTab() const;
  QLineEdit* search() const { return search_; }
  /** A widget in the top row, before the command search (the workspace switcher). */
  void addTopWidget(QWidget* w);
  void addLeadingWidget(QWidget* w);
  void addMenuWidget(QWidget* w);  // after the logo: File, Edit, View, Window, Help  // at the very start of the top row (the menu button)
  /** Folded: only the top row shows; a tab opens its commands as a drop-down that closes after one is chosen. */
  void setFolded(bool on);
  bool folded() const { return folded_; }
  /** Blender top bar: only the top row (logo, quick buttons, menus, workspace tabs, search). Commands live in the
      left tool strip, so the category rows never show. */
  void setBarMode();
  /** A widget after the quick buttons (menus, workspace tabs), in call order. */
  void addBarWidget(QWidget* w);

 signals:
  void run(const QString& commandId);

 private:
  QTabBar* tabs_;
  QStackedWidget* pages_;
  QLineEdit* search_;
  QHBoxLayout* quick_;
  QHBoxLayout* top_;
  QToolButton* pin_;
  QStringList tabNames_;
  bool folded_ = false;
  bool bar_ = false;
  class QLabel* logo_ = nullptr;
  int menus_ = 0;
  int barAt_ = -1;
  void peek();  // folded: show the current tab's commands below the tab bar
};
