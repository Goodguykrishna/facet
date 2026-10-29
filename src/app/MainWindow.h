#pragma once
#include <QJsonObject>
#include <QMainWindow>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <map>
#include <optional>
#include <string>
#include <vector>

class QPagedPaintDevice;
class QDragEnterEvent;
class QDropEvent;
#include "Panels.h"
#include "RenderWindow.h"
#include "Ribbon.h"
#include "Viewport.h"
#include "core/analysis.h"
#include "core/graph.h"

class Document;
class GemLibrary;
class LayersPanel;
class SideBar;
class QTreeWidget;
class QTreeWidgetItem;
class QScrollArea;
class QLabel;
class QTextBrowser;
class QDockWidget;
class QComboBox;
class QMenu;
class QTableWidget;
class QHBoxLayout;
class QToolButton;
class QGridLayout;
class QLineEdit;
class QPushButton;
class ProductionPanel;
class AreaHost;
class ViewArea;

class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  MainWindow();
  Viewport* viewport() const { return view_; }  // the active viewport
  bool editJobDetails();  // File ▸ Job Details (⌘I); false = cancelled
  /** MatrixGold's Eternity builder: band, stones filling the coverage, and the setting, as one group of live steps. */
  struct EternitySpec {
    QString region = "us", shape = "round", coverage = "full", setting = "shared", metal = "au18w";
    double size = 6.5, stone = 2.2;
  };
  QStringList addEternity(const EternitySpec& e);  // the new nodes' ids (one undo step)
  int paintGemMap(class QPainter& p, const QRect& area);  // MatrixGold's Gem Map page; how many stone sizes it keyed
  Document* document() const { return doc_; }
  static QList<QPointer<MainWindow>>& windows();
  static MainWindow* newWindow();
  /** Run a builder the Matrix way: pre-selected input, or prompts to pick each input. */
  void runBuilder(const std::string& type, std::map<std::string, facet::Value> preset = {});
  /** Every ribbon/toolbar/menu command (the UI audit runs them all). */
  const std::vector<Command>& commands() const { return cmds_; }
  void runCommand(const QString& id);
  void cancelCommand();   // ends any running tool/prompt and accepts the open Dynamic Command (starting something new)
  void escape();          // Esc: stop the tool, or cancel the open Dynamic Command, or clear the selection
  void editSelected();    // F5 / Edit: reopen the selected object's Dynamic Command
  void maximizeView(int index);  // -1 = four views
  void applySettings();  // after Settings change (every window)
  ProductionPanel* productionPanel() const { return production_; }
  QString propertiesTab() const { return propsEd_ ? propsEd_->current() : QString(); }
  /** Workspaces: named arrangements of views, panels and the ribbon, kept between sessions. */
  QStringList workspaceNames() const;
  QString workspace() const { return workspace_; }
  class RenderStudio* studio() const { return studio_; }
  void applyWorkspace(const QString& name, bool storeFirst = true);
  void storeWorkspace();
  void resetWorkspace();
  AreaHost* areaHost() const { return areas_; }
  /** The largest 3D view's share of the window (the "viewport-first" measure). */
  double mainViewShare() const;

 protected:
  friend int runAudit(MainWindow& w, const QString& dir);  // main.cpp: presses every command
  void closeEvent(QCloseEvent* e) override;
  void keyPressEvent(QKeyEvent* e) override;
  bool eventFilter(QObject* o, QEvent* e) override;
  void resizeEvent(QResizeEvent* e) override;

 private:
  void buildCommands();
  void buildMenus();
  void buildToolbar();
  void buildStatusBar();
  void buildKeymap();
  void pie(const QString& title, const std::vector<std::pair<QString, std::function<void()>>>& items);
  void addMenuAtCursor();
  QWidget* buildViewports();
  Viewport* makeView();
  void retireView(Viewport* v);
  void wireViewport(Viewport* v);
  void syncViews();
  void setActiveView(Viewport* v);
  void toggleMaximize();
  QJsonObject defaultLayout(const QString& ws) const;
  void defaultDocks(const QString& ws);
  bool defaultFolded() const;
  void newWorkspace();
  void deleteWorkspace();
  void refreshWorkspaceBox();
  void showPanel(const QString& id);  // a Properties editor tab (object, layers, library, info, metalweights, gemreport, production)
  void buildTopMenus();
  // Blender's shell (MainWindowBlender.cpp)
  void openCommandLine();  // / : show the command line and type into it
  // keyboards and habits (MainWindowKeys.cpp)
  bool matrix9Keys() const;               // Settings ▸ Keys ▸ Keyboard style = Matrix 9 / Rhino
  void applyKeyboard();                   // Windows Ctrl = ⌘ on a Mac; Matrix 9 mode turns Blender's single keys off
  bool matrix9Key(QKeyEvent* e);          // type-anywhere and repeat-last; true = handled
  bool runMatrix9(const QString& typed);  // a Matrix 9 / Rhino command name; also says where it is in Facet
  QString whereIs(const QString& id) const;
  void showMatrix9Guide();                // Help ▸ Coming from Matrix 9
  QString lastCmd_;                       // Enter / Space repeats it (Matrix 9)
  void buildTopBar();                      // logo, File Edit Render Window Help, workspace tabs, search, design name
  QWidget* areaHeader(const QString& kind);  // Outliner / Properties area header: editor icon and its choices
  void decorateArea(ViewArea* a);          // 3D-view header, toolbar, view name, navigation gizmo, sidebar
  void fillSidebar(SideBar* bar);          // Item + every MatrixGold category as Blender add-on panels
  void toggleSidebar();                    // N
  void quickFavorites();                   // Q
  void refreshViewInfo();
  void refreshHints();                     // the status bar's mouse hints for the tool in use
  void refreshHistory();
  void refreshProperties();
  void refreshProduction();
  void refreshInfo();
  void refreshStatus();
  void refreshTitle();
  bool confirmDiscard();
  void openFile();
  bool saveFile(bool as);
  void exportStl(bool withGems, bool threeMf = false);  // threeMf: the same gate and scale, written as a 3MF package
  void exportObj();
  void importMesh();
  void saveImage();
  void techReport();
  void printReport();
  bool paintTechReport(QPagedPaintDevice& dev, const QString& base);
  void gemMapPdf();
  void importMeshFile(const QString& file);
 public:
  static QStringList recentFiles();
  static void addRecent(const QString& file);
  static void openPath(const QString& file);  // open a design (Finder, drag & drop, Open Recent)
  void showGuide();
  void showWelcome();
  /** Autosaved designs left by a crash: offered in the splash, or by askRecovery() when there's no splash. */
  void setPendingRecovery(const QStringList& files) { pendingRecovery_ = files; }
  void askRecovery();
  void recoverFiles(const QStringList& files);
 protected:
  void dragEnterEvent(QDragEnterEvent* e) override;
  void dropEvent(QDropEvent* e) override;
 private:
  void clashCheck();
  /** Analyze ▸ Production Check: run it on the current design and show the panel and the markers. */
  void productionCheck();
  /** The check on the design as it is now, off the UI thread. Empty = cancelled while waiting for a rebuild. */
  std::optional<facet::ProductionReport> runProductionCheck(const QString& purpose);
  void exportGemCsv();
  /** Exports, reports and checks use the design as shown: wait for a rebuild in progress. False = cancelled. */
  bool waitForCurrentResult(const QString& purpose);

  void setToolAll(Viewport::Tool t);
  void startDraw(Viewport::Tool tool, const std::string& builderType, const QString& prompt);
  void promptNext();
  void onPicked(const QString& id);
  void onDrawn(Viewport::Tool tool, const std::vector<facet::V3>& pts, const QString& plane);
  void onSurfacePoint(const facet::V3& p, const facet::V3& n);
  void finishCommand();
  void resetTool();
  void runCommandLine(const QString& text);
  void saveStyle(const QString& id);
  void applyStyle(const QString& id, const QString& name);
  void setPrompt(const QString& text, const std::vector<std::pair<QString, QString>>& suggestions = {});
  bool fits(const facet::Node& n, const facet::ParamDef& pd) const;

  Document* doc_;
  Viewport* view_ = nullptr;
  QPointer<RenderWindow> renderWin_;
  class RenderStudio* studio_ = nullptr;       // the Render workspace (replaces everything under the top bar)
  class QStackedWidget* centreStack_ = nullptr;  // 0: the modelling areas, 1: the Render workspace
  QString lastEditing_;
  QString histSig_;                                 // shape of the Dynamic Commands tree
  std::map<QString, QTreeWidgetItem*> histItems_;   // node id → its row
  std::map<QString, QTreeWidgetItem*> histGroups_;  // group id → its foldable row
  QSet<QString> histCollapsed_;
  std::map<std::string, std::map<std::string, facet::Value>> lastParams_;  // Shift + command: last accepted values
  void noteRecent(const QString& id);
  std::vector<Command> quickExtra_;
 public:
  QStringList quickIds() const;  // the current Quick Commands tab
  QuickTabs quickTabs() const;
  void setQuickTabs(const QuickTabs& tabs);
  QTreeWidget* historyTree() const { return history_; }
  const std::map<std::string, std::map<std::string, facet::Value>>& lastParams() const { return lastParams_; }
  void setQuickIds(const QStringList& ids);
  void rebuildQuick();
 private:
 public:
  RenderWindow* openRender();
 private:
  std::vector<Viewport*> views_;
  std::vector<QWidget*> panes_;  // the area around each view, same order
  AreaHost* areas_ = nullptr;
  std::map<QString, QDockWidget*> docks_;
  QString workspace_;
  QComboBox* workspaceBox_ = nullptr;
  Ribbon* ribbon_;
  std::vector<Command> cmds_;
  GemLibrary* library_;
  LayersPanel* layers_;
  PropertiesEditor* propsEd_ = nullptr;    // right: Blender Properties editor (icon tabs)
  QuickCommandsPanel* quickPanel_ = nullptr;
  ProjectsPanel* projects_ = nullptr;
  RecentCommandsPanel* recentPanel_ = nullptr;
  QPoint dragFrom_;  // optional left panel: Matrix categories as a list
  class QTabBar* wsTabs_ = nullptr;         // workspace tabs in the top bar
  ProductionPanel* production_ = nullptr;
  std::shared_ptr<const facet::Result> checkedFor_;  // the result the panel's check was made on
  QTreeWidget* history_ = nullptr;
  QScrollArea* props_;
  QTextBrowser* info_;
  QTableWidget *metalTable_, *gemTable_;
  QLabel *status_, *coords_, *promptLabel_;
  QWidget* promptBar_;
  QHBoxLayout* promptButtons_;
  QLineEdit* cmdLine_;
  QStringList pendingRecovery_;
  QWidget* topBar_ = nullptr;
  class QHBoxLayout* topMenus_ = nullptr;
  class QHBoxLayout* wsSlot_ = nullptr;
  class QHBoxLayout* topRight_ = nullptr;
  QMenu *viewMenu_ = nullptr, *selectMenu_ = nullptr, *addMenu_ = nullptr, *objectMenu_ = nullptr, *snapMenu_ = nullptr, *overlayMenu_ = nullptr;
  QWidget* snapPanel_ = nullptr;
  class QStackedWidget* outlinerStack_ = nullptr;
  QLabel* statusHints_ = nullptr;
  std::vector<QPointer<class ToolStrip>> toolStrips_;
  std::vector<QPointer<class ViewInfo>> viewInfos_;
  std::vector<QPointer<class CommandBanner>> banners_;
  QTimer bannerTimer_;
  QString lastParam_;  // the value last changed: where a bare typed number goes
  const facet::ParamDef* primaryParam(const facet::Node& n) const;
  class QPlainTextEdit* cmdHistory_ = nullptr;
  int osnapMask_ = 0;
  class QCheckBox* gemWireBox_ = nullptr;
  QLineEdit* histFilter_ = nullptr;
  class QButtonGroup* histShow_ = nullptr;
  class QLabel* fileLabel_ = nullptr;
  QPushButton* escBtn_;
  QToolButton* viewBtn_ = nullptr;
  QComboBox* layerBox_;
  class QAbstractButton *snapBtn_, *orthoBtn_, *osnapBtn_, *gumballBtn_;
  bool frameNext_ = true;
  bool dwt_ = false;
  bool refreshingHistory_ = false;

  struct Pending {
    std::string type;
    std::map<std::string, facet::Value> params;
    std::vector<facet::ParamDef> todo;
    size_t idx = 0;
    QStringList list;
  };
  std::optional<Pending> pending_;
  QString placingNode_;
  std::string drawType_;
};
