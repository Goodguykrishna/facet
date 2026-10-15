#pragma once
#include <QMainWindow>

class Document;
class Viewport;
class QTreeWidget;
class QScrollArea;
class QLabel;
class QTabBar;
class QToolBar;
class QTextBrowser;

class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  MainWindow();
  Viewport* viewport() const { return view_; }
  Document* document() const { return doc_; }

 protected:
  void closeEvent(QCloseEvent* e) override;
  void keyPressEvent(QKeyEvent* e) override;

 private:
  void buildMenus();
  void buildRibbon();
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

  Document* doc_;
  Viewport* view_;
  QTabBar* ribbonTabs_;
  QToolBar* ribbonBar_;
  QTreeWidget* history_;
  QScrollArea* props_;
  QTextBrowser* production_;
  QTextBrowser* info_;
  QLabel* status_;
  QStringList categories_;
  bool frameNext_ = true;
};
