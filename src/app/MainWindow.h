#pragma once
#include <QJsonObject>
#include <QMainWindow>
#include <QPointer>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Ribbon.h"
#include "Viewport.h"
#include "core/analysis.h"
#include "core/graph.h"

class Document;
class GemLibrary;
class LayersPanel;
class QTreeWidget;
class QScrollArea;
class QLabel;
class QTextBrowser;
class QDockWidget;
class QComboBox;
class QTableWidget;
class QHBoxLayout;
class QToolButton;
class QGridLayout;
class QLineEdit;
class QPushButton;
class ProductionPanel;
class RenderStudioPanel;
class AreaHost;
class ViewArea;

class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  MainWindow();
  Viewport* viewport() const { return view_; }  // the active viewport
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
  ProductionPanel* productionPanel() const { return production_; }
  /** Workspaces: named arrangements of views, panels and the ribbon, kept between sessions. */
  QStringList workspaceNames() const;
  QString workspace() const { return workspace_; }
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
  void previewRender();
  void techReport();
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
  QDockWidget* libDock_;
  ProductionPanel* production_ = nullptr;
  QDockWidget* prodDock_ = nullptr;
  RenderStudioPanel* renderStudio_ = nullptr;
  QDockWidget* renderDock_ = nullptr;
  std::shared_ptr<const facet::Result> checkedFor_;  // the result the panel's check was made on
  QTreeWidget* history_;
  QScrollArea* props_;
  QTextBrowser* info_;
  QTableWidget *metalTable_, *gemTable_;
  QLabel *status_, *coords_, *promptLabel_;
  QWidget* promptBar_;
  QHBoxLayout* promptButtons_;
  QLineEdit* cmdLine_;
  QPushButton* escBtn_;
  QToolButton* viewBtn_ = nullptr;
  QComboBox* layerBox_;
  QToolButton *snapBtn_, *orthoBtn_, *osnapBtn_, *gumballBtn_;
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
