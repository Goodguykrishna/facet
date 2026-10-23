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

class Ribbon;
/** One category's command row. Its groups fold into ▾ buttons when the window is too narrow for every command. */
struct Group {
  std::vector<QToolButton*> buttons;
  QToolButton* folded = nullptr;
  class QFrame* divider = nullptr;
};
class RibbonPage : public QWidget {
 public:
  std::vector<Group> groups;
  Ribbon* ribbon = nullptr;
  void fit();
  QSize minimumSizeHint() const override { return {0, 0}; }  // never makes the window wider: it folds instead
 protected:
  void resizeEvent(class QResizeEvent* e) override;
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

 public slots:
  void applyLookNow() { applyLook(); }  // after the ribbon settings changed elsewhere (tests)
 signals:
  void run(const QString& commandId);

 private:
  friend class RibbonPage;
  QToolButton* makeRowButton(const Command& c);
  void filter(const QString& text);  // the search's "Filtered Commands" row
  void applyLook();                  // labels / icon size from the ribbon settings, then refit every row
  std::vector<Command> all_;
  QWidget* filtered_ = nullptr;
  int buttonW_ = 90;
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
