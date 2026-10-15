#pragma once
#include <QMainWindow>
#include <QPointer>
#include <map>
#include <string>
#include <vector>

#include "Viewport.h"
#include "core/graph.h"

class Document;
class GemLibrary;
class LayersPanel;
class QTreeWidget;
class QScrollArea;
class QLabel;
class QTabBar;
class QToolBar;
class QTextBrowser;
class QDockWidget;
class QComboBox;

class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  MainWindow();
  Viewport* viewport() const { return view_; }
  Document* document() const { return doc_; }
  /** Every open design window (several designs at once, like Rhino/Matrix). */
  static QList<QPointer<MainWindow>>& windows();
  static MainWindow* newWindow();
  // commands: run a builder the Matrix way (pre-selection, or prompts to pick each input)
  void runBuilder(const std::string& type, std::map<std::string, facet::Value> preset = {});

 protected:
  void closeEvent(QCloseEvent* e) override;
  void keyPressEvent(QKeyEvent* e) override;

 private:
  void buildMenus();
  void buildRibbon();
  void buildToolbar();
  void showCategory(int i);
  void refreshHistory();
  void refreshProperties();
  void refreshProduction();
  void refreshInfo();
  void refreshStatus();
  void refreshTitle();
  bool confirmDiscard();
  void openFile();
  bool saveFile(bool as);
  void exportStl(bool withGems);
  void saveImage();

  void startDraw(Viewport::Tool tool, const std::string& builderType, const QString& prompt);
  void promptNext();
  void onPicked(const QString& id);
  void onDrawn(Viewport::Tool tool, const std::vector<facet::V3>& pts, const QString& plane);
  void onSurfacePoint(const facet::V3& p, const facet::V3& n);
  void finishCommand();
  void cancelCommand();
  void setPrompt(const QString& text);
  bool fits(const facet::Node& n, const facet::ParamDef& pd) const;

  Document* doc_;
  Viewport* view_;
  GemLibrary* library_;
  LayersPanel* layers_;
  QDockWidget* libDock_;
  QTabBar* ribbonTabs_;
  QToolBar* ribbonBar_;
  QTreeWidget* history_;
  QScrollArea* props_;
  QTextBrowser* production_;
  QTextBrowser* info_;
  QLabel *status_, *coords_, *prompt_;
  QComboBox *cplane_, *snap_;
  QStringList categories_;
  bool frameNext_ = true;

  struct Pending {
    std::string type;
    std::map<std::string, facet::Value> params;
    std::vector<facet::ParamDef> todo;
    size_t idx = 0;
    QStringList list;  // RefList picks so far
  };
  std::optional<Pending> pending_;
  QString placingNode_;  // gemsOnSurface node receiving clicks
  std::string drawType_;
};
