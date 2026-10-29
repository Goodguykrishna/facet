#include <QApplication>
#include <QWindow>
#include <qpa/qwindowsysteminterface.h>
#if __has_include(<execinfo.h>)  // macOS / Linux; MSVC has no backtrace(): the debug trace is skipped there
#include <execinfo.h>
#define FACET_BACKTRACE 1
#endif
#include <QDir>
#include <QPdfWriter>
#include <QPainter>
#include <QFileOpenEvent>
#include <QFileInfo>
#include <QDockWidget>
#include <QFileDialog>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QLayout>
#include <array>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QTableWidget>
#include <QInputDialog>
#include <QMessageBox>
#include <QStackedWidget>
#include <QTabBar>
#include <QSettings>
#include <QDesktopServices>
#include <QBuffer>
#include <QShortcut>
#include <QStyleHints>
#include "Preferences.h"
#include "Icons.h"
#include <QDragEnterEvent>
#include <QNativeGestureEvent>
#include <QMimeData>
#include <QTemporaryDir>
#include <QRegularExpression>
#include <QAbstractButton>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QToolButton>
#include <QToolTip>
#include <QButtonGroup>
#include <QTreeWidget>
#include <QTabBar>
#include <set>
#include <QElapsedTimer>
#include <QScreen>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QThread>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QCommandLineParser>
#include <QStyleFactory>
#include <QTimer>

#include "Document.h"
#include "render/Tracer.h"
#include "GemLibrary.h"
#include "Areas.h"
#include "MainWindow.h"
#include "RenderStudio.h"
#include "LayersPanel.h"
#include "BlenderUI.h"
#include "core/analysis.h"
#include "Perf.h"
#include "ProductionPanel.h"
#include "Ribbon.h"
#include "ScrubField.h"
#include "Viewport.h"
#include "core/builder_util.h"
#include "core/graph.h"

// Graphite theme: one accent (jewellery gold) for primary actions, blue for selection.
static const char* kStyle = R"(
/* Blender's look (its default theme's values): areas on a #0f0f11 window, dark headers, #3b3b42 widgets,
   #c9a24a for what is active or selected, #e9e6df text */
QWidget { font-size: 11px; color: #e9e6df; }
QMainWindow { background: #0f0f11; }
QMainWindow::separator { background: #0f0f11; width: 4px; height: 4px; }
QMainWindow::separator:hover { background: #c9a24a; }
QDockWidget { titlebar-close-icon: none; }
QScrollArea, QScrollArea > QWidget > QWidget { background: #232327; }
QToolTip { background: #18181b; color: #d9d9d9; border: 1px solid #242424; padding: 5px 7px; border-radius: 4px; }
QWidget:disabled { color: #6e6e6e; }

/* menus (Blender: #141416 back, #c9a24a hover) */
QMenuBar { background: #141416; }
QMenu { background: #141416; border: 1px solid #242424; padding: 3px; border-radius: 6px; }
QMenu::item { padding: 4px 26px 4px 10px; border-radius: 3px; color: #dddddd; }
QMenu::item:selected { background: #c9a24a; color: #ffffff; }
QMenu::item:disabled { color: #6e6e6e; }
QMenu::separator { height: 1px; background: #29292d; margin: 3px 6px; }
QMenu::icon { padding-left: 6px; }

/* top bar: logo, File Edit Render Window Help, workspace tabs, search */
QWidget#topBar { background: #141416; }
QToolButton#logoBtn { padding: 2px 6px; border-radius: 4px; }
QToolButton#logoBtn::menu-indicator, QToolButton#topMenu::menu-indicator, QToolButton#headerMenu::menu-indicator { image: none; width: 0; }
QToolButton#topMenu { color: #e9e6df; padding: 3px 7px; border-radius: 4px; min-width: 0; background: transparent; }
QToolButton#topMenu:hover, QToolButton#topMenu:pressed, QToolButton#logoBtn:hover { background: #2e2e33; }
QTabBar#wsTabs::tab { background: transparent; color: #b4b4b4; padding: 3px 10px; margin: 1px 1px 0 1px; border: 0; border-radius: 4px; }
QTabBar#wsTabs::tab:hover { color: #ffffff; background: #29292d; }
QTabBar#wsTabs::tab:selected { color: #ffffff; background: #2e2e33; }
QLineEdit#topSearch { background: #18181b; border: 1px solid #1f1f22; border-radius: 4px; padding: 2px 6px; color: #e9e6df; }
QLineEdit#topSearch:focus { border-color: #c9a24a; }
QLabel#fileLabel { color: #e9e6df; background: #18181b; border-radius: 4px; padding: 2px 8px; }

/* area headers (Outliner, Properties, Info) */
QWidget#areaHeader { background: #18181b; }
QLabel#areaTitle { color: #e9e6df; }
QToolButton#editorType { padding: 2px 6px; border-radius: 4px; color: #e9e6df; }
QToolButton#editorType:hover, QToolButton#headerBtn:hover { background: #2e2e33; }
QToolButton#editorType::menu-indicator { image: none; width: 0; }
QToolButton#headerBtn { padding: 2px 8px; border-radius: 4px; color: #e9e6df; }

/* the 3D view: area frame, header row (#232327 translucent over the view), tool settings strip */
QWidget#viewHost { background: #0f0f11; }
QFrame#viewPane { border: 0; background: #2e2e33; }
QFrame#viewPane[active="true"] { border: 0; }
QWidget#viewHead { background: #232327; }
QToolButton#viewTitle { padding: 2px 4px; border-radius: 4px; min-width: 0; }
QToolButton#viewTitle::menu-indicator { image: none; width: 0; }
QToolButton#viewTitle:hover { background: #2e2e33; }
QComboBox#modeBox { background: #3b3b42; border: 1px solid #2e2e33; border-radius: 4px; padding: 1px 6px; min-width: 104px; }
QToolButton#headerMenu { color: #e9e6df; padding: 2px 7px; border-radius: 4px; min-width: 0; background: transparent; }
QToolButton#headerMenu:hover, QToolButton#headerMenu:pressed { background: #2e2e33; }
QToolButton#headerToggle { padding: 2px 5px; border-radius: 4px; background: transparent; border: 1px solid transparent; color: #d8d8d8; }
QToolButton#headerToggle:hover { background: #2e2e33; }
QToolButton#headerToggle:checked { background: #3d3320; color: #f0d48a; border: 1px solid #8a6f33; }
QToolButton#headerToggle[pill="left"] { border-top-right-radius: 0; border-bottom-right-radius: 0; padding-right: 6px; }
QToolButton#headerPillDrop { background: #2a2a2e; border: 1px solid #3a3a40; border-left: 0; border-top-right-radius: 4px; border-bottom-right-radius: 4px; padding: 2px 2px; }
QToolButton#headerPillDrop::menu-indicator { subcontrol-position: center; }
QToolButton#headerPillDrop:hover { background: #34343a; }
QToolButton#headerDrop { padding: 2px 3px; border-radius: 4px; background: transparent; min-width: 0; }
QToolButton#headerDrop:hover { background: #2e2e33; }
QToolButton#shadeBtn { background: #3b3b42; border: 1px solid #2e2e33; padding: 2px 4px; border-radius: 0; }
QToolButton#shadeBtn[pos="first"] { border-top-left-radius: 4px; border-bottom-left-radius: 4px; }
QToolButton#shadeBtn[pos="last"] { border-top-right-radius: 4px; border-bottom-right-radius: 4px; }
QToolButton#shadeBtn:hover { background: #4a4a52; }
QToolButton#shadeBtn:checked { background: #c9a24a; }
QToolButton#xrayBtn { padding: 2px 4px; border-radius: 4px; background: transparent; }
QToolButton#xrayBtn:hover { background: #2e2e33; }
QToolButton#xrayBtn:checked { background: #c9a24a; }
QWidget#promptBar { background: transparent; }
QWidget#promptBar[active="true"] { background: #3a3628; border-radius: 4px; }
QLabel#prompt { color: #e9e6df; padding: 0 4px; }
QWidget#promptBar[active="true"] QLabel#prompt { color: #f2d98a; }
QLineEdit#cmdLine { background: #18181b; border: 1px solid #2e2e33; border-radius: 4px; padding: 2px 7px; }
QLineEdit#cmdLine:focus { border-color: #c9a24a; }
QPushButton#promptBtn { background: #3b3b42; color: #e9e6df; border: 1px solid #2e2e33; border-radius: 4px; padding: 2px 10px; }
QPushButton#promptBtn:hover { background: #4a4a52; }

/* toolbar, view name, navigation gizmo: floating over the view */
QWidget#toolStrip { background: transparent; }
QToolButton#toolBtn { background: rgb(40, 40, 40); border: 0; border-radius: 4px; padding: 5px; }  /* over the 3D view: rgb() stays dark in the light look */
QToolButton#toolBtn:hover { background: rgb(52, 52, 58); }
QToolButton#toolBtn:checked { background: #c9a24a; color: #141414; }
QLabel#viewInfo { color: rgb(233, 230, 223); font-size: 12px; background: transparent; }  /* on the 3D view, dark in both looks: rgb() is not mapped */

/* the command banner: what the command in progress needs, top centre of the view */
QWidget#commandBanner { background: rgba(24, 24, 26, 235); border: 1px solid #c9a24a; border-radius: 8px; }
QLabel#bannerText { color: #f3e6c4; background: transparent; }
QPushButton#bannerDone { background: #c9a24a; color: #141414; border: 0; font-weight: 600; padding: 4px 12px; }
QPushButton#bannerDone:hover { background: #dcb65e; }
QPushButton#bannerCancel { background: #3a3a3e; color: #e9e6df; border: 0; padding: 4px 10px; }
QPushButton#bannerBtn { background: #4a4a50; color: #ffffff; border: 0; padding: 4px 10px; }
QPushButton#bannerBtn:hover { background: #5a5a62; }

QToolButton#sideHandle { background: #2a2a2e; color: #9a9aa0; border: 1px solid #3a3a40; border-right: 0; border-top-left-radius: 4px; border-bottom-left-radius: 4px; padding: 6px 1px; font-size: 12px; min-width: 0; }
QToolButton#sideHandle:hover { background: #3a3a42; color: #ffffff; }
QWidget#sideGrip { background: #18181b; }
QWidget#sideGrip:hover { background: #c9a24a; }

/* the N sidebar: pages of panels, tabs down its right edge */
QWidget#sideBar { background: #232327; border-left: 1px solid #1c1c1f; }
QStackedWidget#sideStack, QScrollArea#sidePage, QWidget#sidePageBody { background: #232327; }
QTabBar#sideTabs { background: #18181b; }
QTabBar#sideTabs::tab { background: #18181b; color: #989898; padding: 9px 4px; border: 0; margin: 0; font-size: 11px; }
QTabBar#sideTabs::tab:selected { background: #232327; color: #ffffff; }
QTabBar#sideTabs::tab:hover { color: #ffffff; }
QWidget#foldPanel { background: #2e2e33; border-radius: 5px; }
QToolButton#foldPanelHead { background: transparent; color: #e9e6df; text-align: left; padding: 4px 6px; border: 0; font-weight: 600; }
QWidget#foldPanelBody { background: transparent; }
QPushButton#sideCmd { background: #3b3b42; border: 1px solid #2e2e33; border-radius: 4px; padding: 2px 6px; text-align: left; color: #e9e6df; min-height: 26px; }
QPushButton#sideCmd:hover { background: #4a4a52; }
QPushButton#sideCmd:pressed { background: #c9a24a; }

/* snapping popover */
QWidget#snapPopover { background: #141416; }
QLabel#popTitle { color: #989898; font-size: 11px; }
QWidget#snapRow { background: transparent; }
QCheckBox#snapKind, QCheckBox#aidCheck { color: #e9e6df; spacing: 5px; }

/* Info editor (MatrixGold's command history) */
QWidget#infoArea { background: #18181b; }
QPlainTextEdit#cmdHistory { background: #1c1c1f; color: #b4b4b4; border: 0; font-family: Menlo, Consolas, monospace; font-size: 11px; padding: 2px 8px; }

/* Outliner (Dynamic Commands / Layers) */
QStackedWidget#outlinerStack { background: #1f1f22; }
QTreeWidget, QListWidget, QTextBrowser, QTableWidget { background: #1f1f22; color: #c3c3c3; border: 0; outline: 0; }
QTreeWidget::item { padding: 2px 2px; border-radius: 3px; }
QTreeWidget::item:hover { background: #2c2c31; }
QTreeWidget::item:selected, QListWidget::item:selected, QTableWidget::item:selected { background: #4a3d1f; color: #ffffff; }
QLineEdit#panelFilter { background: #18181b; border: 1px solid #2e2e33; border-radius: 4px; padding: 2px 6px; }
QRadioButton#histMode { color: #b4b4b4; font-size: 11px; spacing: 4px; }
QRadioButton#histMode::indicator { width: 11px; height: 11px; border-radius: 6px; border: 1px solid #2e2e33; background: #3b3b42; }
QRadioButton#histMode::indicator:checked { background: #c9a24a; border-color: #c9a24a; }
QTableWidget { gridline-color: #2c2c31; alternate-background-color: #2e2e2e; }
QHeaderView::section { background: #232327; color: #b4b4b4; border: 0; border-right: 1px solid #1c1c1f; border-bottom: 1px solid #1c1c1f; padding: 3px 6px; font-size: 11px; }
QTableCornerButton::section { background: #232327; border: 0; }

/* Properties editor: icon tabs down the left on #18181b, panels on #232327 */
QWidget#iconTabs { background: #18181b; border: 0; }
QToolButton#iconTab { padding: 5px; border-radius: 4px; min-width: 0; background: transparent; }
QToolButton#iconTab:hover { background: #29292d; }
QToolButton#iconTab:checked { background: #232327; }
QStackedWidget#propsStack { background: #232327; }
QWidget#propsPage { background: #232327; }
QLabel#panelTitle { color: #e9e6df; font-size: 13px; font-weight: 600; padding: 2px; }
QWidget#propsPage QLabel { color: #e9e6df; }
QLabel#propTitle { font-size: 13px; font-weight: 600; color: #ffffff; }
QWidget#propHead { background: #2e2e33; border-radius: 5px; }
QWidget#propHeadOn { background: #2e2e33; border: 1px solid #c9a24a; border-radius: 5px; }
QToolButton#propHelp { color: #b4b4b4; border: 1px solid #3b3b42; border-radius: 9px; min-width: 16px; max-width: 16px; min-height: 16px; max-height: 16px; padding: 0; font-size: 10px; font-weight: 700; }
QPushButton#foldHead { background: #2e2e33; color: #e9e6df; font-weight: 600; text-align: left; padding: 5px 8px; border: 0; border-radius: 5px; min-width: 0; }
QPushButton#foldHead:hover { color: #ffffff; }
QPushButton#foldHead:checked { background: #2e2e33; color: #ffffff; border-bottom-left-radius: 0; border-bottom-right-radius: 0; }
QLabel#hint { color: #989898; }
/* Blender's dropdowns: the list opens straight below the box (not macOS's list laid over it) */
QComboBox { combobox-popup: 0; }
QComboBox QAbstractItemView { background: #1d1d20; border: 1px solid #3a3a40; selection-background-color: #3d3320; selection-color: #f0d48a; outline: 0; padding: 2px; }
QLabel#section { color: #989898; font-weight: 600; font-size: 11px; padding-top: 6px; }
QLabel#listHeading { color: #989898; font-size: 10px; font-weight: 700; padding: 6px 4px 2px 4px; }
QListWidget#gemLib { background: #1f1f22; border-radius: 5px; }
QListWidget#gemLib::item { color: #c3c3c3; border-radius: 5px; padding: 2px; }
QListWidget#gemLib::item:selected { background: #4a3d1f; }
QLabel#gemTitle { color: #ffffff; font-size: 13px; padding: 4px 2px; }

/* Blender's widgets: buttons, menus, fields, checkboxes */
QPushButton { background: #3b3b42; color: #e9e6df; border: 1px solid #2e2e33; border-radius: 4px; padding: 3px 10px; }
QPushButton:hover { background: #4a4a52; }
QPushButton:pressed, QPushButton:checked { background: #c9a24a; color: #ffffff; }
QPushButton#bigBtn { background: #c9a24a; color: #ffffff; font-weight: 600; padding: 7px; border: 0; }
QPushButton#bigBtn:hover { background: #dcb65e; }
QPushButton#studioRender { background: #c9a24a; color: #141210; font-weight: 700; padding: 5px 18px; border: 0; border-radius: 4px; }
QPushButton#studioRender:hover { background: #dcb65e; }
QWidget#studioLibrary, QListWidget#studioLibList { background: #1d1d20; border: 0; }
QListWidget#studioLibList::item { color: #cfcfd2; border-radius: 6px; padding: 4px; }
QListWidget#studioLibList::item:hover { background: #2c2c31; }
QListWidget#studioLibList::item:selected { background: #3a3220; color: #ffffff; }
QTabBar#studioLibTabs::tab { background: #18181b; color: #989898; padding: 6px 8px; border: 0; }
QTabBar#studioLibTabs::tab:selected { background: #1d1d20; color: #ffffff; border-bottom: 2px solid #c9a24a; }
QToolButton#studioCamChip { background: #2c2c31; color: #ddd; border: 1px solid #3b3b42; border-radius: 4px; padding: 2px 8px; }
QToolButton#studioCamChip:hover { border-color: #c9a24a; }
QLabel#studioStatus { color: #a8a8ad; }
QTreeWidget#studioScene { background: #1d1d20; border: 0; }
QToolButton { color: #e9e6df; padding: 3px 6px; border-radius: 4px; }
QToolButton:hover { background: #2e2e33; }
QToolButton:checked { background: #c9a24a; color: #ffffff; }
QComboBox { background: #3b3b42; color: #e9e6df; border: 1px solid #2e2e33; border-radius: 4px; padding: 2px 8px; min-height: 16px; }
QComboBox:hover { background: #4a4a52; }
QComboBox QAbstractItemView { background: #141416; selection-background-color: #c9a24a; border: 1px solid #242424; }
QLineEdit { background: #18181b; color: #e9e6df; border: 1px solid #2e2e33; border-radius: 4px; padding: 2px 6px; }
QLineEdit:focus { border-color: #c9a24a; }
QCheckBox::indicator { width: 14px; height: 14px; }
QTabBar::tab { background: #18181b; color: #989898; padding: 4px 10px; border: 0; }
QTabBar::tab:selected { background: #232327; color: #ffffff; }
QTabBar::tab:hover { color: #ffffff; }
QScrollBar:vertical { background: transparent; width: 8px; }
QScrollBar::handle:vertical { background: #3b3b42; border-radius: 4px; min-height: 30px; }
QScrollBar:horizontal { background: transparent; height: 8px; }
QScrollBar::handle:horizontal { background: #3b3b42; border-radius: 4px; min-width: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }

/* splash (Blender's): picture on top, New File and Recent Files below */
QWidget#splashCard { background: #141416; border: 1px solid #29292d; border-radius: 8px; }
QLabel#splashBanner { border-top-left-radius: 8px; border-top-right-radius: 8px; }
QLabel#splashHeading { color: #989898; padding: 0 0 4px 4px; }
QToolButton#splashItem { color: #e9e6df; text-align: left; padding: 3px 4px; border-radius: 3px; background: transparent; }
QToolButton#splashItem:hover { background: #c9a24a; color: #ffffff; }
QWidget#splashRecover { background: #3a3220; border: 1px solid #6b5a2e; border-radius: 6px; }
QPushButton#splashRecoverBtn { background: #c9a24a; color: #141414; border: 0; font-weight: 600; }

/* pie menus */
QPushButton#pieBtn { background: #141416; color: #d9d9d9; border: 1px solid #242424; border-radius: 12px; padding: 5px 14px; }
QPushButton#pieBtn:hover { background: #c9a24a; border-color: #c9a24a; }
QLabel#pieTitle { color: #e9e6df; font-weight: 600; background: #141416; border-radius: 6px; padding: 3px 9px; }

/* labels drawn in the view */
QLabel#thickLegend { background: rgba(24, 24, 24, 220); color: #e9e6df; border: 1px solid #242424; border-radius: 6px; padding: 6px 9px; font-size: 11px; }
QLabel#dimLabel { background: transparent; color: #f2e3a6; font-size: 12px; font-weight: 600; }
QLabel#gemLabel { background: #141416; border-radius: 3px; padding: 0px 3px; font-size: 10px; font-weight: 600; }
QLabel#boxDim { background: #141416; color: #ffd166; border: 1px solid #2e2e33; border-radius: 3px; padding: 1px 5px; font-size: 11px; }

/* status bar: mouse hints left, the design's numbers right */
QStatusBar { background: #141416; color: #b4b4b4; border: 0; }
QStatusBar::item { border: 0; }
QStatusBar QLabel { padding: 0 6px; }
QLabel#statusHints { color: #b4b4b4; }
QLabel#coords { color: #b4b4b4; font-family: Menlo, Consolas, monospace; font-size: 11px; padding: 0 10px; }
QLabel#stats { color: #b4b4b4; padding-right: 8px; }
QLabel#statusMuted { color: #808080; }
QLabel#timerText { color: #e9e6df; font-family: Menlo, Consolas, monospace; font-size: 11px; }
QToolButton#timerBtn { padding: 2px; border-radius: 4px; min-width: 0; }
QToolButton#timerBtn:checked { background: #c9a24a; }
QComboBox#statusCombo { font-size: 11px; padding: 1px 6px; }
)";

// ---- --selftest: drive the real UI with synthetic mouse events and check the design after each step
static bool waitIdle(MainWindow& w, int ms = 8000) {
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < ms) {
    QApplication::processEvents(QEventLoop::AllEvents, 30);
    w.viewport()->update();
    if (w.document()->resultMatchesNodes() && w.viewport()->synced()) {
      for (int i = 0; i < 5; i++) QApplication::processEvents(QEventLoop::AllEvents, 20);
      return true;
    }
    QThread::msleep(15);
  }
  return false;
}
static void click(QWidget* v, QPointF p, Qt::KeyboardModifiers mod = Qt::NoModifier) {
  QMouseEvent move(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::NoButton, Qt::NoButton, mod);
  QApplication::sendEvent(v, &move);
  QMouseEvent press(QEvent::MouseButtonPress, p, v->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton, mod);
  QApplication::sendEvent(v, &press);
  QMouseEvent rel(QEvent::MouseButtonRelease, p, v->mapToGlobal(p), Qt::LeftButton, Qt::NoButton, mod);
  QApplication::sendEvent(v, &rel);
}
static void dragFrom(QWidget* v, QPointF a, QPointF b) {
  QMouseEvent press(QEvent::MouseButtonPress, a, v->mapToGlobal(a), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(v, &press);
  for (int i = 1; i <= 10; i++) {
    QPointF p = a + (b - a) * (i / 10.0);
    QMouseEvent mv(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(v, &mv);
  }
  QMouseEvent rel(QEvent::MouseButtonRelease, b, v->mapToGlobal(b), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QApplication::sendEvent(v, &rel);
}
#ifdef Q_OS_MACOS
void quietMacBackground();  // QuietMac.mm
void quietMacWindow(void* nsView);
#endif

static int selftest(MainWindow& w, const QString& shotDir) {
  using namespace facet;
  QDir().mkpath(shotDir);
  int fails = 0;
  auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "  ✓" : "  ✗", what); fails += !ok; };
  Document* d = w.document();
  Viewport* v = w.viewport();
  waitIdle(w);
  // 1. Front view, draw a 17.3 mm circle by clicking centre + radius
  v->viewFrom({0, -1, 0});
  waitIdle(w);
  w.runBuilder("circle");
  click(v, v->screenOf({0, 0, 0}));
  click(v, v->screenOf({8.65, 0, 0}));
  waitIdle(w);
  facet::Node c = d->nodes().empty() ? facet::Node{} : d->nodes().back();  // copy: the node list grows below
  check(c.type == "circle" && c.str("plane") == "front" && std::fabs(c.num("d") - 17.3) < 0.3, "draw circle by clicking (front plane, Ø≈17.3)");
  // 2. circle is selected → Ring from Curve uses it (pre-select, like Matrix)
  w.runBuilder("ringFromCurve");
  waitIdle(w);
  facet::Node ring = d->nodes().back();
  check(ring.type == "ringFromCurve" && ring.str("curve") == c.id && d->result().stats.metalGrams > 1, "ring from the drawn circle (pre-selected)");
  // 3. click two stones onto the top of the ring
  v->viewFrom({0.2f, -0.6f, 0.8f});
  waitIdle(w);
  w.runBuilder("gemsOnSurface", {{"L", 1.5}, {"W", 1.5}, {"cut", std::string("brilliant")}, {"shape", std::string("round")}, {"depth", 61.5}});
  double top = 8.65 + 1.9;
  click(v, v->screenOf({-0.9, 0, top}));
  waitIdle(w);
  click(v, v->screenOf({0.9, 0, top}));
  waitIdle(w);
  QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
  QApplication::sendEvent(v, &enter);
  waitIdle(w);
  int stones = d->result().stats.stones;
  check(stones == 2, "click 2 stones onto the metal");
  // 4. gumball: drag the stones +X by grabbing the X arrow
  const QString gemId = d->selected();
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  for (auto& p : d->result().parts)
    if (QString::fromStdString(p.nodeId) == gemId && p.role == Part::Gem) for (auto& f : p.frames) { lo = {std::min(lo.x, f.o.x), std::min(lo.y, f.o.y), std::min(lo.z, f.o.z)}; hi = {std::max(hi.x, f.o.x), std::max(hi.y, f.o.y), std::max(hi.z, f.o.z)}; }
  V3 cen = (lo + hi) * 0.5;
  check(stones == 2 && !gemId.isEmpty(), "stones selected after placing");
  waitIdle(w);
  {
    double L = v->gizmoLength();
    // the gizmo sits at the selection's bounding-box centre (gem meshes), recompute it the same way
    V3 blo{1e9, 1e9, 1e9}, bhi{-1e9, -1e9, -1e9};
    for (auto& p : d->result().parts)
      if (QString::fromStdString(p.nodeId) == gemId)
        for (auto& f : p.frames) for (size_t i = 0; i < p.mesh.pos.size(); i += 9) { V3 q = f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}); blo = {std::min(blo.x, q.x), std::min(blo.y, q.y), std::min(blo.z, q.z)}; bhi = {std::max(bhi.x, q.x), std::max(bhi.y, q.y), std::max(bhi.z, q.z)}; }
    cen = (blo + bhi) * 0.5;
    QPointF a = v->screenOf(cen + V3{0.6 * L, 0, 0}), tip = v->screenOf(cen + V3{L, 0, 0}), o = v->screenOf(cen);
    QPointF dir = tip - o;
    double l = std::hypot(dir.x(), dir.y());
    dragFrom(v, a, a + dir / l * 80);
    waitIdle(w);
    double moved = 0;
    for (auto& n : d->nodes()) if (QString::fromStdString(n.id) == gemId) { double sc; bool id; moved = nodeXform(n, sc, id).o.x; }
    std::printf("    gumball moved the stones %.2f mm along X\n", moved);
    check(moved > 0.5, "gumball: drag the X arrow moves the stones");
  }
  // 5. Top view, draw a closed polyline (triangle) and turn it into a custom gem
  v->viewFrom({0, 0, 1});
  waitIdle(w);
  w.runBuilder("drawnCurve");
  QPointF a = v->screenOf({20, 0, 0}), b = v->screenOf({26, 0, 0}), cc = v->screenOf({23, 5, 0});
  click(v, a); click(v, b); click(v, cc); click(v, a);  // click the start again = closed
  waitIdle(w);
  const facet::Node* cv = &d->nodes().back();
  check(cv->type == "drawnCurve" && cv->flag("closed"), "draw a closed curve by clicking");
  w.runBuilder("customGem");
  waitIdle(w);
  check(d->nodes().back().type == "customGem" && d->result().stats.stones == 3, "custom gem from the drawn curve");
  // 6. Matrix Dynamic Command cycle: a new command opens for editing, Esc removes it, Enter keeps it,
  //    fields are locked outside Edit, F5 reopens, the command line sets values, Esc puts values back
  {
    auto key = [&](int k) { QKeyEvent ev(QEvent::KeyPress, k, Qt::NoModifier); QApplication::sendEvent(&w, &ev); waitIdle(w); };
    const size_t before = d->nodes().size();
    w.runBuilder("ringRail");
    waitIdle(w);
    check(d->nodes().size() == before + 1 && d->editing() == QString::fromStdString(d->nodes().back().id), "new command opens in the Dynamic Command panel");
    key(Qt::Key_Escape);
    check(d->nodes().size() == before && d->editing().isEmpty(), "Esc cancels a new command: it disappears");
    w.runBuilder("ringRail");
    waitIdle(w);
    const QString rr = QString::fromStdString(d->nodes().back().id);
    key(Qt::Key_Return);
    check(d->nodes().size() == before + 1 && d->editing().isEmpty(), "Enter accepts it");
    d->select(rr);
    waitIdle(w);
    auto* cmd = w.findChild<QLineEdit*>("cmdLine");
    bool locked = false;
    for (auto* f : w.findChildren<ScrubField*>()) if (f->isVisible() && !f->isEnabled()) locked = true;
    check(!locked, "values can be changed straight away, without Edit / F5 (Blender)");
    key(Qt::Key_F5);
    check(d->editing() == rr, "F5 reopens the selected object's command");
    cmd->setText("size 9");
    QMetaObject::invokeMethod(cmd, "returnPressed");
    waitIdle(w);
    check(std::fabs(d->node(rr)->num("size") - 9) < 1e-9, "command line: 'size 9' sets the finger size");
    key(Qt::Key_Escape);
    check(std::fabs(d->node(rr)->num("size") - 7) < 1e-9 && d->editing().isEmpty(), "Esc puts the old size back");
    key(Qt::Key_F5);
    cmd->setText("size 9");
    QMetaObject::invokeMethod(cmd, "returnPressed");
    waitIdle(w);
    const int undoBefore = d->canUndo();
    key(Qt::Key_Return);
    d->undo();
    waitIdle(w);
    check(undoBefore && std::fabs(d->node(rr)->num("size") - 7) < 1e-9, "accepted edit is one undo step");
    d->removeNode(rr);
    waitIdle(w);
  }
  // 7. Viewport Control Handles: drag the ring size and the stone size on the model
  {
    v->viewFrom({0, -1, 0});
    w.runBuilder("ringRail");
    waitIdle(w);
    const QString rr = d->editing();
    auto hs = d->result().handles.find(rr.toStdString());
    check(hs != d->result().handles.end() && hs->second.size() == 1, "ring rail shows a size handle while editing");
    if (hs != d->result().handles.end()) {
      QPointF a = v->screenOf(hs->second[0].at), b = v->screenOf(hs->second[0].at + V3{0, 0, 1.0});
      dragFrom(v, a, a + (b - a));  // pull 1 mm outward
      waitIdle(w);
      double sz = d->node(rr)->num("size");
      std::printf("    size handle: 7 → %.2f\n", sz);
      check(sz > 8.5 && sz < 10.5, "dragging the size handle 1 mm out grows the ring ≈2 US sizes");
    }
    QKeyEvent ent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(&w, &ent);
    waitIdle(w);
    w.runCommand("gem");
    waitIdle(w);
    const QString gid = d->editing();
    v->viewFrom({0, 0, 1});
    waitIdle(w);
    auto gh = d->result().handles.find(gid.toStdString());
    check(gh != d->result().handles.end() && !gh->second.empty() && gh->second[0].key == "L", "a gem shows its size handle");
    if (gh != d->result().handles.end() && !gh->second.empty()) {
      const double L0 = d->node(gid)->num("L");
      // drag at least 24 px whatever the screen size (small CI screens make 0.5 mm only a few pixels: a click, not a drag)
      const QPointF a = v->screenOf(gh->second[0].at), perMm = v->screenOf(gh->second[0].at + gh->second[0].dir) - a;
      const double mm = std::max(0.5, 24.0 / std::max(1e-6, std::hypot(perMm.x(), perMm.y())));
      dragFrom(v, a, a + perMm * mm);
      waitIdle(w);
      std::printf("    gem L: %.2f → %.2f (handle dragged %.2f mm)\n", L0, d->node(gid)->num("L"), mm);
      check(std::fabs(d->node(gid)->num("L") - (L0 + 2 * mm)) < 0.05 + 0.02 * mm, "dragging the gem handle grows the stone by twice the drag (both sides)");
    }
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&w, &esc);
    waitIdle(w);
    d->removeNode(rr);
    waitIdle(w);
  }
  // 8. keymap through the real key path (shortcut map): G X 2 Enter, Tab, ⌘C/⌘V, H / ⌥H, Esc cancels a move
  {
    for (int tries = 0; tries < 20 && !w.isActiveWindow(); tries++) {  // macOS may keep focus on the terminal that launched us
      w.activateWindow();
      w.raise();
      QWindowSystemInterface::handleFocusWindowChanged<QWindowSystemInterface::SynchronousDelivery>(w.windowHandle(), Qt::ActiveWindowFocusReason);
      waitIdle(w, 100);
    }
    if (!w.isActiveWindow()) std::printf("  - keymap checks SKIPPED: macOS kept keyboard focus on another app\n");
  }
  if (w.isActiveWindow()) {
    auto press = [&](int k, Qt::KeyboardModifiers m = Qt::NoModifier, const QString& txt = {}) {
      QWindow* win = w.windowHandle();
      // the quiet test window sits invisible behind everything and is never made active by macOS (that would take
      // the person's focus): Qt is told directly that it has the keyboard, so shortcuts reach it
      if (!w.isActiveWindow()) QWindowSystemInterface::handleFocusWindowChanged<QWindowSystemInterface::SynchronousDelivery>(win, Qt::ActiveWindowFocusReason);
      if (qEnvironmentVariableIsSet("FACET_KEYDEBUG")) { QWidget* f = QApplication::focusWidget(); std::printf("    key %x focus=%s/%s parentWin=%s activeWin=%d\n", k, f ? f->metaObject()->className() : "none", f ? qPrintable(f->objectName()) : "", f && f->window() ? f->window()->metaObject()->className() : "-", int(w.isActiveWindow())); }
      if (!QWindowSystemInterface::handleShortcutEvent(win, 0, k, m, 0, 0, 0, txt))
        QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(win, QEvent::KeyPress, k, m, txt);
      QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::SynchronousDelivery>(win, QEvent::KeyRelease, k, m, txt);
      waitIdle(w);
    };
    v->setFocus();
    const QString gem = QString::fromStdString(d->nodes().back().id);  // the custom gem
    d->select(gem);
    waitIdle(w);
    double sc; bool idn;
    auto xfo = [&] { return nodeXform(*d->node(gem), sc, idn).o; };
    const V3 o0 = xfo();
    press(Qt::Key_G, Qt::NoModifier, "g");
    press(Qt::Key_X, Qt::NoModifier, "x");
    press(Qt::Key_2, Qt::NoModifier, "2");
    press(Qt::Key_Return);
    std::printf("    G X 2: moved %.3f, %.3f, %.3f\n", xfo().x - o0.x, xfo().y - o0.y, xfo().z - o0.z);
    check(std::fabs(xfo().x - o0.x - 2) < 1e-6 && std::fabs(xfo().y - o0.y) < 1e-6, "G X 2 Enter moves exactly 2 mm along X");
    const V3 o1 = xfo();
    press(Qt::Key_G, Qt::NoModifier, "g");
    press(Qt::Key_Z, Qt::NoModifier, "z");
    press(Qt::Key_5, Qt::NoModifier, "5");
    press(Qt::Key_Escape);
    check(len(xfo() - o1) < 1e-6, "Esc cancels a G move");
    press(Qt::Key_Tab);
    check(d->editing() == gem, "Tab opens the Dynamic Command (like F5)");
    press(Qt::Key_Tab);
    check(d->editing().isEmpty(), "Tab again accepts it");
    const size_t n0 = d->nodes().size();
    press(Qt::Key_C, Qt::ControlModifier, "c");
    press(Qt::Key_V, Qt::ControlModifier, "v");
    check(d->nodes().size() == n0 + 1 && d->nodes().back().type == "customGem", "⌘C ⌘V pastes a copy");
    press(Qt::Key_Escape);  // cancel the pasted command
    check(d->nodes().size() == n0, "Esc right after paste takes it back");
    d->select(gem);
    press(Qt::Key_H, Qt::NoModifier, "h");
    check(!d->node(gem)->visible, "H hides the selection");
    press(Qt::Key_H, Qt::AltModifier, "h");
    check(d->node(gem)->visible, "⌥H shows everything again");
    v->setFocus();
    d->select(gem);
    waitIdle(w);
    press(Qt::Key_F7);
    check(!v->gridOn(), "F7 toggles the grid");
    press(Qt::Key_F7);
  }
  {  // areas and workspaces: split / join / maximise, settings carried over, layouts kept per workspace and between windows
    AreaHost* ah = w.areaHost();
    w.applyWorkspace("Model");
    waitIdle(w);
    check(ah->areas().size() == 1, "Model workspace: one view");
    w.runCommand("v_splitH");
    waitIdle(w);
    check(ah->areas().size() == 2, "Split Side by Side makes two views");
    check(ah->areas()[1]->view()->snap() == ah->areas()[0]->view()->snap() && ah->areas()[1]->view()->gumball() == ah->areas()[0]->view()->gumball(),
          "the new view works like the one it came from (snap, gumball)");
    w.runCommand("v_splitV");
    waitIdle(w);
    check(ah->areas().size() == 3, "Split Top / Bottom makes a third");
    w.runCommand("v_max");
    waitIdle(w);
    int shown = 0;
    for (auto* a : ah->areas()) shown += a->isVisible();
    check(ah->maximized() && shown == 1, "Maximise Area shows only the active view");
    w.runCommand("v_max");
    waitIdle(w);
    w.runCommand("v_join");
    waitIdle(w);
    check(ah->areas().size() == 2, "Join Area closes the active view");
    w.storeWorkspace();
    MainWindow* w2 = MainWindow::newWindow();
    waitIdle(*w2);
    check(w2->workspace() == "Model" && w2->areaHost()->areas().size() == 2, "a new window opens with the Model layout as left (two views)");
    w2->hide();
    w2->deleteLater();
    w.runCommand("ws_fourviews");
    waitIdle(w);
    check(w.workspace() == "Four Views" && ah->areas().size() == 4, "Four Views workspace: Top, Perspective, Front, Right");
    w.grab().save(shotDir + "/ws-four-views.png");
    w.runCommand("ws_production");
    waitIdle(w);
    check(w.productionPanel()->isVisible() && ah->areas().size() == 2, "Production workspace: the check panel and two views");
    w.grab().save(shotDir + "/ws-production.png");
    w.runCommand("ws_stones");
    waitIdle(w);
    check(w.propertiesTab() == "library" && w.findChild<QDockWidget*>("properties")->isVisible(), "Stones workspace: the Gem Library tab is open");
    w.grab().save(shotDir + "/ws-stones.png");
    w.runCommand("ws_model");
    waitIdle(w);
    check(ah->areas().size() == 2, "back in Model, its two views are as they were left");
    w.runCommand("ws_reset");
    waitIdle(w);
    check(ah->areas().size() == 1, "Reset Workspace: one view again");
    // Settings do something: prices give an estimated value, the default metal / finger sizes reach new parts
    {
      QSettings st;
      const QStringList keys{"prefs/price/metal/au18y", "prefs/price/stone/diamond", "prefs/defaultMetal", "prefs/defaultRegion", "prefs/currency"};
      std::map<QString, QVariant> saved;
      for (auto& k : keys) saved[k] = st.value(k);
      st.setValue("prefs/price/metal/au18y", 6000.0);
      st.setValue("prefs/price/stone/diamond", 50000.0);
      st.setValue("prefs/defaultMetal", "pt950");
      st.setValue("prefs/defaultRegion", "eu");
      st.setValue("prefs/currency", "₹");
      w.applySettings();
      waitIdle(w);
      const QString status = w.findChild<QLabel*>("stats") ? w.findChild<QLabel*>("stats")->text() : QString();
      check(status.contains("≈") && status.contains("₹"), "Settings ▸ Prices: an estimated value in the status bar");
      const QString boxId = w.document()->addNodeWith("box", {}, false);
      const QString railId = w.document()->addNodeWith("ringRail", {}, false);
      waitIdle(w);
      check(w.document()->node(boxId)->str("metal") == "pt950", "Settings ▸ metal for new parts");
      check(w.document()->node(railId)->str("region") == "eu", "Settings ▸ finger sizes for new rings");
      w.document()->acceptEdit();
      w.document()->removeNode(railId);
      w.document()->removeNode(boxId);
      for (auto& k : keys) { if (saved[k].isValid()) st.setValue(k, saved[k]); else st.remove(k); }  // the user's own settings back
      w.applySettings();
      waitIdle(w);
    }
    // Multi-select (Shift-click / ⌘-drag box / ⌘A): Delete, Duplicate, Hide and Move act on everything selected
    {
      Document* md = w.document();
      const QString a = md->addNodeWith("box", {{"x", -10.0}}, false);
      md->acceptEdit();
      const QString b = md->addNodeWith("box", {{"x", 10.0}}, false);
      md->acceptEdit();
      waitIdle(w);
      md->select(a);
      md->toggleSelect(b);
      check(md->selection().size() == 2 && md->selected() == b, "Shift-click adds a second object (the last one is active)");
      md->toggleSelect(b);
      check(md->selection() == QStringList{a}, "Shift-click again removes it");
      Viewport* mv = w.viewport();
      mv->frameAll();
      waitIdle(w);
      md->select({});
      const QPointF pa = mv->screenOf({-10, 0, 0}), pb = mv->screenOf({10, 0, 0});
      auto mouse = [&](QEvent::Type t, QPointF p, Qt::MouseButton btn, Qt::MouseButtons btns) {
        QMouseEvent ev(t, p, mv->mapToGlobal(p), btn, btns, Qt::ControlModifier);
        QApplication::sendEvent(mv, &ev);
      };
      const QPointF from(4, 4), to(mv->width() - 4, mv->height() - 4);  // the whole view, dragged to the right: wholly-inside objects
      std::printf("    boxes on screen at %.0f,%.0f and %.0f,%.0f in a %dx%d view\n", pa.x(), pa.y(), pb.x(), pb.y(), mv->width(), mv->height());
      mouse(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
      mouse(QEvent::MouseMove, (from + to) / 2, Qt::NoButton, Qt::LeftButton);
      mouse(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
      mouse(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
      waitIdle(w);
      std::printf("    ⌘-drag box selected %lld object(s)\n", (long long)md->selection().size());
      check(md->selection().contains(a) && md->selection().contains(b), "⌘-drag box selects both boxes");
      md->setSelection({a, b});
      double sc; bool idn;
      auto ox = [&](const QString& id) { return nodeXform(*md->node(id), sc, idn).o; };
      const V3 a0 = ox(a), b0 = ox(b);
      mv->setFocus();
      check(mv->startModal('G'), "G starts a move with two objects selected");
      for (auto [k, t] : std::vector<std::pair<int, QString>>{{Qt::Key_Y, "y"}, {Qt::Key_3, "3"}, {Qt::Key_Return, ""}}) {
        QKeyEvent kp(QEvent::KeyPress, k, Qt::NoModifier, t);
        QApplication::sendEvent(mv, &kp);
      }
      waitIdle(w);
      std::printf("    G Y 3 on two: a moved %.3f, b moved %.3f\n", ox(a).y - a0.y, ox(b).y - b0.y);
      check(std::fabs(ox(a).y - a0.y - 3) < 1e-6 && std::fabs(ox(b).y - b0.y - 3) < 1e-6 && std::fabs(ox(a).x - a0.x) < 1e-6, "G Y 3 moves both by exactly 3 mm");
      const size_t n0 = md->nodes().size();
      md->duplicateNodes(md->selection());
      waitIdle(w);
      check(md->nodes().size() == n0 + 2 && md->selection().size() == 2 && !md->selection().contains(a), "Duplicate copies both; the copies are selected");
      md->undo();
      waitIdle(w);
      check(md->nodes().size() == n0, "one Undo removes both copies");
      md->setSelection({a, b});
      md->removeNodes(md->selection());
      waitIdle(w);
      check(!md->node(a) && !md->node(b), "Delete removes both");
      md->undo();
      waitIdle(w);
      check(md->node(a) && md->node(b), "one Undo brings both back");
      md->removeNodes({a, b});
      waitIdle(w);
    }
    // Control points: drag one to reshape a drawn curve, ⌥-click the curve to add one, Delete removes the one under the mouse
    {
      Document* cd = w.document();
      const QString c = cd->addNodeWith("drawnCurve", {{"points", std::string("0 0 0; 10 0 0; 20 0 0")}, {"style", std::string("poly")}}, false);
      cd->acceptEdit();
      cd->select(c);
      Viewport* cv = w.viewport();
      cv->frameAll();
      waitIdle(w);
      auto ev = [&](QEvent::Type t, QPointF p, Qt::MouseButton b, Qt::MouseButtons bs, Qt::KeyboardModifiers m = Qt::NoModifier) {
        QMouseEvent me(t, p, cv->mapToGlobal(p), b, bs, m);
        QApplication::sendEvent(cv, &me);
      };
      auto npts = [&] { return QString::fromStdString(cd->node(c)->str("points")).split(';', Qt::SkipEmptyParts).size(); };
      const QPointF mid = cv->screenOf({10, 0, 0});
      ev(QEvent::MouseMove, mid, Qt::NoButton, Qt::NoButton);
      check(cv->cpAt(mid) == 1, "the middle control point is under the mouse");
      ev(QEvent::MouseButtonPress, mid, Qt::LeftButton, Qt::LeftButton);
      ev(QEvent::MouseMove, mid + QPointF(0, -20), Qt::NoButton, Qt::LeftButton);
      ev(QEvent::MouseMove, mid + QPointF(0, -60), Qt::NoButton, Qt::LeftButton, Qt::AltModifier);  // ⌥: no snapping
      ev(QEvent::MouseButtonRelease, mid + QPointF(0, -60), Qt::LeftButton, Qt::NoButton, Qt::AltModifier);
      waitIdle(w);
      const QString after = QString::fromStdString(cd->node(c)->str("points"));
      std::printf("    dragged point: %s\n", qPrintable(after));
      const QStringList p1 = after.split(';')[1].simplified().split(' ');
      check(npts() == 3 && std::hypot(p1[0].toDouble() - 10, p1[1].toDouble(), p1[2].toDouble()) > 0.5, "dragging a control point reshapes the curve");
      cd->undo();
      waitIdle(w);
      check(cd->node(c)->str("points") == "0 0 0; 10 0 0; 20 0 0", "one Undo puts the point back");
      const QPointF span = cv->screenOf({5, 0, 0});
      ev(QEvent::MouseButtonPress, span, Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
      ev(QEvent::MouseButtonRelease, span, Qt::LeftButton, Qt::NoButton, Qt::AltModifier);
      waitIdle(w);
      check(npts() == 4, "⌥-click on the curve adds a point");
      const QPointF p20 = cv->screenOf({20, 0, 0});
      ev(QEvent::MouseMove, p20, Qt::NoButton, Qt::NoButton);
      QKeyEvent del(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
      QApplication::sendEvent(cv, &del);
      waitIdle(w);
      check(npts() == 3 && cd->node(c), "Delete over a point removes the point, not the curve");
      cd->removeNode(c);
      waitIdle(w);
    }
    // Mac basics: menus, Open Recent, drag & drop, custom keys, the guide, trackpad gestures
    {
      auto actionNamed = [&](const QString& n) -> QAction* {
        for (QAction* a : w.findChildren<QAction*>()) if (prefs::actionName(a) == n) return a;
        return nullptr;
      };
      for (auto n : {"Open Recent", "Close Window", "Print Tech Report…", "Minimise", "Zoom", "Enter / Exit Full Screen", "Facet Guide", "Welcome Screen", "Keyboard Shortcuts…", "Select All"})
        check(actionNamed(n) != nullptr, qPrintable(QString("menu has %1").arg(n)));
      check(actionNamed("Close Window") && actionNamed("Close Window")->shortcut() == QKeySequence(QKeySequence::Close), "⌘W closes the window");
      check(actionNamed("Minimise") && actionNamed("Minimise")->shortcut() == QKeySequence("Ctrl+M"), "⌘M minimises");
      QSettings st;
      const QVariant savedRecent = st.value("recentFiles"), savedKey = st.value("keys/Duplicate");
      const QString tmp = QDir::temp().filePath("facet-selftest-recent.facet");
      QFile::remove(tmp);
      { QFile f(tmp); f.open(QIODevice::WriteOnly); f.write("{}"); }
      MainWindow::addRecent(tmp);
      check(MainWindow::recentFiles().value(0) == QFileInfo(tmp).absoluteFilePath(), "Open Recent lists the last design first");
      QFile::remove(tmp);
      check(!MainWindow::recentFiles().contains(QFileInfo(tmp).absoluteFilePath()), "Open Recent leaves out files that are gone");
      if (savedRecent.isValid()) st.setValue("recentFiles", savedRecent); else st.remove("recentFiles");
      // custom shortcut, then back to the default
      st.setValue("keys/Duplicate", "Ctrl+Shift+J");
      w.applySettings();
      check(actionNamed("Duplicate") && actionNamed("Duplicate")->shortcut() == QKeySequence("Ctrl+Shift+J"), "Settings ▸ Keys: a changed shortcut takes effect");
      if (savedKey.isValid()) st.setValue("keys/Duplicate", savedKey); else st.remove("keys/Duplicate");
      w.applySettings();
      check(actionNamed("Duplicate")->shortcut() == QKeySequence("Ctrl+D") || savedKey.isValid(), "…and goes back to ⌘D");
      // drop an STL onto the window → imported
      const QString stl = QDir::temp().filePath("facet-selftest-drop.stl");
      QString err;
      if (w.document()->exportStl(stl, false, &err)) {
        const size_t n0 = w.document()->nodes().size();
        QMimeData md;
        md.setUrls({QUrl::fromLocalFile(stl)});
        QDragEnterEvent de(QPoint(200, 200), Qt::CopyAction, &md, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &de);
        check(de.isAccepted(), "dragging an STL over the window is accepted");
        QDropEvent dr(QPointF(200, 200), Qt::CopyAction, &md, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&w, &dr);
        waitIdle(w);
        check(w.document()->nodes().size() == n0 + 1 && w.document()->nodes().back().type == "importedMesh", "dropping an STL imports it");
        w.document()->removeNode(QString::fromStdString(w.document()->nodes().back().id));
        waitIdle(w);
        QFile::remove(stl);
      } else check(false, qPrintable("could not write a test STL: " + err));
      QFile guide(":/guide.html");
      check(guide.open(QIODevice::ReadOnly) && guide.size() > 4000, "Help ▸ Facet Guide is in the app");
      // trackpad: pinch zooms, two-finger swipe orbits, twist spins, double-tap frames
      Viewport* tv = w.viewport();
      const float d0 = tv->cameraEye().distanceToPoint(tv->cameraTarget());
      const QPointingDevice* tp = QPointingDevice::primaryPointingDevice();
      QNativeGestureEvent pinch(Qt::ZoomNativeGesture, tp, 0, QPointF(100, 100), QPointF(100, 100), tv->mapToGlobal(QPointF(100, 100)), 0.25, QPointF(), 0);
      QApplication::sendEvent(tv, &pinch);
      const float d1 = tv->cameraEye().distanceToPoint(tv->cameraTarget());
      check(d1 < d0 * 0.9f, "trackpad pinch zooms in");
      const QVector3D e0 = tv->cameraEye();
      QWheelEvent swipe(QPointF(100, 100), tv->mapToGlobal(QPointF(100, 100)), QPoint(40, 0), QPoint(0, 0), Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
      QApplication::sendEvent(tv, &swipe);
      check((tv->cameraEye() - e0).length() > 0.5f && std::fabs(tv->cameraEye().distanceToPoint(tv->cameraTarget()) - d1) < 0.01f, "two-finger swipe orbits (doesn't zoom)");
      const QVector3D e1 = tv->cameraEye();
      QWheelEvent wheel(QPointF(100, 100), tv->mapToGlobal(QPointF(100, 100)), QPoint(0, 0), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
      QApplication::sendEvent(tv, &wheel);
      check(tv->cameraEye().distanceToPoint(tv->cameraTarget()) < d1, "a mouse wheel zooms");
      QNativeGestureEvent twist(Qt::RotateNativeGesture, tp, 0, QPointF(100, 100), QPointF(100, 100), tv->mapToGlobal(QPointF(100, 100)), 20, QPointF(), 0);
      const QVector3D e2 = tv->cameraEye();
      QApplication::sendEvent(tv, &twist);
      check((tv->cameraEye() - e2).length() > 0.5f, "two-finger twist spins the view");
      (void)e1;
      tv->frameAll();
      waitIdle(w);
    }
    // every command, step type and menu entry has a real icon (none falls back to letters)
    {
      for (auto& b : facet::builders()) builderIcon(b.type);
      QStringList miss = missingIcons();
      miss.removeDuplicates();
      std::printf("    icons drawn as letters: %s\n", miss.isEmpty() ? "none" : qPrintable(miss.join(", ")));
      check(miss.isEmpty(), "every command and step has a real icon");
    }
    // MatrixGold panels: ⋮ on each Dynamic Commands row, Recent Commands, your own Quick Commands, Shift + command = last values
    {
      auto* hist = w.historyTree();
      check(hist && hist->columnCount() == 3 && hist->topLevelItemCount() > 0 && !hist->topLevelItem(0)->icon(2).isNull(), "Dynamic Commands: every row has its ⋮ menu");
      auto quickTexts = [&] { QStringList t; for (auto* b : w.findChild<QuickCommandsPanel*>()->findChildren<QToolButton*>("quickCmd")) if (!b->property("deleting").toBool()) t << b->text(); return t; };
      QSettings st;
      const QVariant savedQuick = st.value("quickCommands"), savedRecent = st.value("recentCommands");
      w.setQuickIds(w.quickIds() << "torus");
      QApplication::processEvents();
      QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
      check(quickTexts().contains("Torus"), "a command added to Quick Commands appears there");
      { auto l = w.quickIds(); l.removeAll("torus"); w.setQuickIds(l); }
      QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
      check(!quickTexts().contains("Torus"), "…and goes again when removed");
      w.runCommand("sphere");
      waitIdle(w);
      w.escape();
      waitIdle(w);
      QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
      auto* rp = w.findChild<RecentCommandsPanel*>();
      check(st.value("recentCommands").toStringList().value(0) == "sphere" && rp && rp->count() >= 1, "Recent Commands panel lists the last command run");
      // drag a ribbon command onto Quick Commands: it lands in the current tab
      {
        const QVariant savedTabs = st.value("quickTabs");
        auto* qp = w.findChild<QuickCommandsPanel*>();
        QMimeData md;
        md.setData(kCommandMime, QByteArray("halo"));
        const QPoint at(qp->width() / 2, qp->height() - 10);
        QDragEnterEvent de(at, Qt::CopyAction, &md, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(qp, &de);
        QDropEvent dr(QPointF(at), Qt::CopyAction, &md, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(qp, &dr);
        QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        check(de.isAccepted() && w.quickIds().contains("halo"), "dragging a ribbon command onto Quick Commands adds it to the tab");
        check(w.quickTabs().size() >= 2, "Quick Commands has tabs (Modeling, Stones…)");
        if (savedTabs.isValid()) st.setValue("quickTabs", savedTabs); else st.remove("quickTabs");
        w.rebuildQuick();
      }
      const QString bx = w.document()->addNodeWith("box", {{"sx", 7.25}}, false);
      w.document()->acceptEdit();
      waitIdle(w);
      check(w.lastParams().count("box") && std::get<double>(w.lastParams().at("box").at("sx")) == 7.25, "an accepted command's values are kept for Shift + the command");
      w.document()->removeNode(bx);
      if (savedQuick.isValid()) st.setValue("quickCommands", savedQuick); else st.remove("quickCommands");
      if (savedRecent.isValid()) st.setValue("recentCommands", savedRecent); else st.remove("recentCommands");
      w.rebuildQuick();
      waitIdle(w);
    }
    // no two commands share a key (Qt fires neither when they clash: Ctrl+F1 was folding AND mirroring, so it did nothing)
    {
      std::map<QString, QStringList> owners;
      for (QShortcut* sc : w.findChildren<QShortcut*>()) if (!sc->key().isEmpty() && sc->isEnabled()) owners[sc->key().toString()] << "shortcut";
      for (QAction* a : w.findChildren<QAction*>())
        if (!a->shortcut().isEmpty() && a->isEnabled() && !a->associatedObjects().isEmpty()) {
          bool inWindow = false;  // counted once however many menus show it
          for (QObject* o : a->associatedObjects()) inWindow |= o == &w;
          if (inWindow) owners[a->shortcut().toString()] << prefs::actionName(a);
        }
      QStringList clashes;
      for (auto& [k, who] : owners) if (who.size() > 1) clashes << k + " (" + who.join(", ") + ")";
      std::printf("    shortcut clashes: %s\n", clashes.isEmpty() ? "none" : qPrintable(clashes.join("; ")));
      check(clashes.isEmpty(), "every key does one thing");
    }
    // Dynamic Power off: changes wait; an export still gets current geometry
    {
      Document* pd = w.document();
      const QString bx = pd->addNodeWith("box", {}, false);
      pd->acceptEdit();
      waitIdle(w);
      pd->setDynamicPower(false);
      pd->setParam(bx, "sx", 9.0);
      for (int i = 0; i < 20; i++) QApplication::processEvents(QEventLoop::AllEvents, 20);
      check(!pd->resultMatchesNodes(), "Dynamic Power off: a change doesn't rebuild");
      pd->buildNow();
      QElapsedTimer t; t.start();
      while (!pd->resultMatchesNodes() && t.elapsed() < 10000) QApplication::processEvents(QEventLoop::AllEvents, 20);
      check(pd->resultMatchesNodes(), "…but an export / report still builds it once");
      pd->setParam(bx, "sx", 10.0);
      pd->setDynamicPower(true);
      waitIdle(w);
      check(pd->resultMatchesNodes(), "switching it back on catches up");
      // copy a stone and its head together: the pasted head holds the pasted stone
      const QString g = pd->addNodeWith("gem", {{"x", 30.0}}, false);
      pd->acceptEdit();
      const QString h = pd->addNodeWith("head", {{"gem", g.toStdString()}}, false);
      pd->acceptEdit();
      waitIdle(w);
      const QStringList copies = pd->duplicateNodes({g, h});
      waitIdle(w);
      check(copies.size() == 2 && pd->node(copies[1])->str("gem") == copies[0].toStdString(), "duplicating a stone with its head: the copy's head holds the copied stone");
      pd->setParams(bx, {{"sx", 10.0}, {"sy", 4.0}, {"sz", 2.5}});
      pd->select(bx);
      waitIdle(w);
      w.viewport()->grabFramebuffer();  // draw a frame: the sizes are placed while the overlay is built
      QStringList dims;
      for (auto* l : w.viewport()->findChildren<QLabel*>("boxDim")) if (l->isVisible()) dims << l->text();
      std::printf("    bounding box: %s\n", qPrintable(dims.join(" · ")));
      check(dims.join(" ").contains("X 10.00 mm") && dims.join(" ").contains("Y 4.00 mm") && dims.join(" ").contains("Z 2.50 mm"), "the selection's bounding box sizes show in the view");
      pd->removeNodes(QStringList{bx, g, h} + copies);
      waitIdle(w);
      w.viewport()->grabFramebuffer();
      bool anyShown = false;
      for (auto* l : w.viewport()->findChildren<QLabel*>("boxDim")) anyShown |= l->isVisible();
      check(!anyShown, "…and go when nothing is selected");
    }
    // object snaps: Int where curves cross, Perp / Tan from the last point, SmartTrack lines, Project
    {
      Document* sd = w.document();
      const QString l1 = sd->addNodeWith("drawnCurve", {{"points", std::string("-10 40 0; 10 40 0")}, {"style", std::string("poly")}}, false);
      sd->acceptEdit();
      const QString l2 = sd->addNodeWith("drawnCurve", {{"points", std::string("3 30 0; 3 50 0")}, {"style", std::string("poly")}}, false);
      sd->acceptEdit();
      const QString c1 = sd->addNodeWith("circle", {{"d", 8.0}, {"plane", std::string("top")}, {"cx", 30.0}, {"cy", 40.0}}, false);
      sd->acceptEdit();
      sd->select({});
      Viewport* sv = w.viewport();
      sv->setViewKind(Viewport::ViewKind::Top);
      sv->frameAll();
      waitIdle(w);
      const int maskBefore = sv->osnap();
      sv->setOsnap(Viewport::Int | Viewport::Perp | Viewport::Tan | Viewport::End);
      V3 at; QString lab;
      const bool gotInt = sv->snapPoint(sv->screenOf({3.2, 40.1, 0}), at, lab);
      std::printf("    near the crossing: %s at %.3f, %.3f\n", qPrintable(lab), at.x, at.y);
      check(gotInt && lab == "Intersection" && len(at - V3{3, 40, 0}) < 1e-3, "Int snaps where two curves cross");
      sv->setDrawnPoints({{0, 48, 0}});
      const bool gotPerp = sv->snapPoint(sv->screenOf({-0.2, 40.15, 0}), at, lab);
      check(gotPerp && lab == "Perp" && len(at - V3{0, 40, 0}) < 1e-3, "Perp snaps square off the last point");
      sv->setDrawnPoints({{30, 20, 0}});
      const double tx = 30 + 4 * std::sqrt(1 - 16.0 / 400), ty = 40 - 0.8;  // tangent point from (30,-20) to the circle r = 4 at (30,0)
      lab.clear();
      const bool gotTan = sv->snapPoint(sv->screenOf({tx, ty, 0}), at, lab);
      std::printf("    tangent: %s at %.2f, %.2f (exact %.2f, %.2f)\n", qPrintable(lab), at.x, at.y, tx, ty);
      check(gotTan && lab == "Tan" && len(at - V3{tx, ty, 0}) < 0.25, "Tan snaps where a line from the last point touches a circle");
      sv->setDrawnPoints({});
      sv->setOsnap(Viewport::End);
      sv->setSmartTrack(true);
      sv->snapPoint(sv->screenOf({10, 40, 0}), at, lab);  // visit an end: it becomes a track point
      const bool tracked = sv->snapPoint(sv->screenOf({10.05, 46, 0}), at, lab);
      check(tracked && lab == "Track" && std::fabs(at.x - 10) < 1e-6, "SmartTrack lines up with a point you snapped to");
      sv->setSmartTrack(false);
      sv->setOsnap(maskBefore);
      sd->removeNodes({l1, l2, c1});
      sv->setViewKind(Viewport::ViewKind::Perspective);
      sv->frameAll();
      waitIdle(w);
    }
    // Dynamic Groups: ⌘G; clicking one member selects all; one foldable row in Dynamic Commands; copies make a new group
    {
      Document* gd = w.document();
      const QString a = gd->addNodeWith("box", {{"x", -40.0}}, false);
      gd->acceptEdit();
      const QString b = gd->addNodeWith("sphere", {{"x", -50.0}}, false);
      gd->acceptEdit();
      const QString c = gd->addNodeWith("torus", {{"x", -60.0}}, false);
      gd->acceptEdit();
      gd->setSelection({a, b});
      const QString g = gd->groupNodes(gd->selection());
      waitIdle(w);
      gd->select(c);
      gd->select(a);
      check(gd->selection().size() == 2 && gd->selection().contains(b) && gd->selected() == a, "clicking one grouped object selects the whole group");
      QTreeWidgetItem* row = nullptr;
      for (int i = 0; i < w.historyTree()->topLevelItemCount(); i++)
        if (w.historyTree()->topLevelItem(i)->data(0, Qt::UserRole).toString() == "group:" + g) row = w.historyTree()->topLevelItem(i);
      check(row && row->childCount() == 2, "Dynamic Commands shows the group as one foldable row with its members");
      gd->toggleSelect(b);
      check(gd->selection().isEmpty(), "Shift-click on a member removes the whole group");
      const QStringList cp = gd->duplicateNodes({a, b});
      waitIdle(w);
      check(cp.size() == 2 && gd->groupOf(cp[0]) == gd->groupOf(cp[1]) && gd->groupOf(cp[0]) != g && !gd->groupOf(cp[0]).isEmpty(), "duplicating a group makes a new group of the copies");
      gd->ungroup({a, b});
      gd->select(a);
      check(gd->selection() == QStringList{a}, "after Ungroup, objects select alone again");
      gd->undo();  // the ungroup
      gd->select(a);
      check(gd->selection().size() == 2, "Undo brings the group back");
      gd->removeNodes(QStringList{a, b, c} + cp);
      waitIdle(w);
    }
    // Projects: the designs in the projects folder, with the picture saved inside each .facet
    {
      QSettings st;
      const QVariant savedFolder = st.value("prefs/projectsFolder");
      QTemporaryDir pdir;
      st.setValue("prefs/projectsFolder", pdir.path());
      auto* pp = w.findChild<ProjectsPanel*>();
      pp->refresh();
      check(pp && pp->count() == 0, "Projects: an empty folder lists nothing");
      QImage pic(240, 180, QImage::Format_RGB32);
      pic.fill(QColor(200, 30, 30));
      QByteArray png; QBuffer pb(&png); pb.open(QIODevice::WriteOnly); pic.save(&pb, "PNG");
      w.document()->setThumbnail(png);
      // the job bag: File ▸ Job Details fills it, the .facet keeps it, Projects shows and searches it
      QTimer::singleShot(0, [shotDir] {
        auto* dlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dlg || dlg->objectName() != "jobDialog") return;
        dlg->findChild<QLineEdit*>("job_customer")->setText("Asha Rao");
        dlg->findChild<QLineEdit*>("job_jobNo")->setText("J-1042");
        dlg->findChild<QComboBox*>("job_status")->setCurrentText("Approved");
        dlg->grab().save(shotDir + "/job-details.png");
        dlg->accept();
      });
      check(w.editJobDetails() && w.document()->job()["customer"].toString() == "Asha Rao" && w.document()->job()["status"].toString() == "Approved",
            "Job Details: customer, job number and status go into the design");
      w.document()->addCadSeconds(3725);
      QString err;
      const QString f = pdir.path() + "/ring-a.facet";
      check(w.document()->save(f, &err), "save into the projects folder");
      {
        Document again;
        check(again.open(f, &err) && again.job()["jobNo"].toString() == "J-1042" && again.cadSeconds() == 3725, "the job details and CAD time are saved inside the .facet");
      }
      pp->refresh();
      {
        auto* search = pp->findChild<QLineEdit*>("projectsSearch");
        auto* list = pp->findChild<QListWidget*>("projectsList");
        auto shown = [&] { int n = 0; for (int i = 0; i < list->count(); i++) n += !list->item(i)->isHidden(); return n; };
        search->setText("asha j-1042");
        const int hit = shown();
        search->setText("nobody");
        const int miss = shown();
        search->clear();
        check(hit == 1 && miss == 0 && list->item(0)->text().contains("Asha Rao"), "Projects: the card shows the customer and the search finds it by customer and job no.");
      }
      QFile ff(f); ff.open(QIODevice::ReadOnly);
      QPixmap back; back.loadFromData(QByteArray::fromBase64(QJsonDocument::fromJson(ff.readAll()).object().value("thumbnail").toString().toLatin1()), "PNG");
      check(pp->count() == 1 && !back.isNull() && back.toImage().pixelColor(10, 10).red() > 150, "Projects lists the saved design with its picture");
      if (savedFolder.isValid()) st.setValue("prefs/projectsFolder", savedFolder); else st.remove("prefs/projectsFolder");
      w.document()->setThumbnail({});
      w.document()->setJob({});
    }
    // Gem Override (many stones at once) and Proxy Gem (stones that follow a base)
    {
      Document* od = w.document();
      QStringList gs;
      for (int i = 0; i < 3; i++) { gs << od->addNodeWith("gem", {{"x", 60.0 + i * 8}, {"L", 3.0 + i}}, false); od->acceptEdit(); }
      od->setSelection(gs);
      waitIdle(w);
      auto* ovL = w.findChild<ScrubField*>("gemOverride_L");
      auto* ovShape = w.findChild<QComboBox*>("gemOverride_shape");
      check(ovL && ovShape && ovShape->currentText() != "(mixed)", "Properties shows Gem Override when several stones are selected");
      od->setParamOn(gs, "L", 4.5);
      od->setParamOn(gs, "shape", std::string("oval"));
      bool all = true;
      for (auto& g : gs) all = all && od->node(g)->num("L") == 4.5 && od->node(g)->str("shape") == "oval";
      check(all, "Gem Override sets size and shape on every selected stone");
      od->undo();
      od->undo();
      check(od->node(gs[0])->num("L") == 3.0 && od->node(gs[2])->num("L") == 5.0, "…and each change is one undo step");
      od->makeProxies(gs[0], gs);
      od->setParam(gs[0], "L", 6.0);
      od->setParam(gs[0], "shape", std::string("pear"));
      check(od->node(gs[1])->num("L") == 6.0 && od->node(gs[2])->str("shape") == "pear", "Proxy Gem: changing the base changes the proxies");
      const QStringList cp = od->duplicateNodes(gs);
      od->setParam(cp[0], "L", 7.0);
      check(od->node(cp[1])->num("L") == 7.0 && od->node(gs[1])->num("L") == 6.0, "a duplicated base leads its own duplicated proxies");
      od->unlinkProxy({gs[1]});
      od->setParam(gs[0], "L", 6.5);
      check(od->node(gs[1])->num("L") == 6.0 && od->node(gs[2])->num("L") == 6.5, "Unlink stops a proxy following");
      od->removeNodes(gs + cp);
      waitIdle(w);
    }
    // Orient to Gem (an object onto every stone) and 3D gem labels
    {
      Document* od = w.document();
      const QString circ = od->addNodeWith("circle", {{"d", 14.0}, {"plane", std::string("top")}, {"cx", -80.0}}, false);
      od->acceptEdit();
      const QString stones = od->addNodeWith("gemsOnCurve", {{"curve", circ.toStdString()}, {"L", 2.0}, {"W", 2.0}}, false);
      od->acceptEdit();
      const QString cup = od->addNodeWith("cylinder", {{"d", 1.0}, {"h", 1.0}}, false);
      od->acceptEdit();
      waitIdle(w);
      int nStones = 0;
      for (auto& p : od->result().parts) if (QString::fromStdString(p.nodeId) == stones) nStones = int(p.frames.size());
      const size_t before = od->nodes().size();
      od->setSelection({cup, stones});
      w.runCommand("orientToGem");
      waitIdle(w);
      std::printf("    Orient to Gem: %d stones, %zu objects added\n", nStones, od->nodes().size() - before);
      check(nStones > 2 && int(od->nodes().size() - before) == nStones - 1, "Orient to Gem puts the object on the first stone and a copy on every other");
      Viewport* lv = w.viewport();
      lv->frameAll();
      lv->setGemLabels(true);
      waitIdle(w);
      lv->grabFramebuffer();
      std::printf("    gem labels shown: %d\n", lv->gemLabelsShown());
      check(lv->gemLabelsShown() >= nStones / 2, "View ▸ Gem Labels writes the size on the stones");
      if (!shotDir.isEmpty()) w.grab().save(shotDir + "/gem-labels.png");
      lv->setGemLabels(false);
      lv->grabFramebuffer();
      check(lv->gemLabelsShown() == 0, "…and they go when switched off");
      QStringList added;
      for (size_t i = before; i < od->nodes().size(); i++) added << QString::fromStdString(od->nodes()[i].id);
      od->removeNodes(QStringList{circ, stones, cup} + added);
      waitIdle(w);
    }
    // MatrixGold MSR on gems: drag one hand-placed stone along its surface, Delete over a stone removes it
    {
      Document* md = w.document();
      const QString gs = md->addNodeWith("gemsOnSurface", {{"points", std::string("0 0 0 0 0 1; 4 0 0 0 0 1")}, {"L", 1.5}, {"W", 1.5}}, false);
      md->acceptEdit();
      md->select(gs);
      Viewport* mv = w.viewport();
      mv->setViewKind(Viewport::ViewKind::Top);
      mv->frameAll();
      waitIdle(w);
      auto ev = [&](QEvent::Type t, QPointF p, Qt::MouseButton b, Qt::MouseButtons bs, Qt::KeyboardModifiers m = Qt::NoModifier) {
        QMouseEvent me(t, p, mv->mapToGlobal(p), b, bs, m);
        QApplication::sendEvent(mv, &me);
      };
      const QPointF s0 = mv->screenOf({0, 0, 0}), s1 = mv->screenOf({0, 2, 0});
      ev(QEvent::MouseMove, s0, Qt::NoButton, Qt::NoButton);
      ev(QEvent::MouseButtonPress, s0, Qt::LeftButton, Qt::LeftButton);
      ev(QEvent::MouseMove, (s0 + s1) / 2, Qt::NoButton, Qt::LeftButton, Qt::AltModifier);
      ev(QEvent::MouseMove, s1, Qt::NoButton, Qt::LeftButton, Qt::AltModifier);
      ev(QEvent::MouseButtonRelease, s1, Qt::LeftButton, Qt::NoButton, Qt::AltModifier);
      waitIdle(w);
      const QStringList first = QString::fromStdString(md->node(gs)->str("points")).split(';').value(0).simplified().split(' ');
      std::printf("    stone dragged to %s\n", qPrintable(first.join(" ")));
      check(first.size() == 6 && std::fabs(first[1].toDouble() - 2) < 0.15 && std::fabs(first[2].toDouble()) < 1e-6 && first[5].toDouble() == 1, "dragging a placed stone moves it along its surface, keeping its normal");
      ev(QEvent::MouseMove, mv->screenOf({4, 0, 0}), Qt::NoButton, Qt::NoButton);
      QKeyEvent del(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
      QApplication::sendEvent(mv, &del);
      waitIdle(w);
      check(md->node(gs) && QString::fromStdString(md->node(gs)->str("points")).split(';', Qt::SkipEmptyParts).size() == 1, "Delete over a stone removes that stone only");
      md->removeNode(gs);
      mv->setViewKind(Viewport::ViewKind::Perspective);
      mv->frameAll();
      waitIdle(w);
    }
    // Gem Guides: rings at half the spacing; stones closer than the spacing show red
    {
      Document* gd = w.document();
      const QString two = gd->addNodeWith("gemsOnSurface", {{"points", std::string("50 0 0 0 0 1; 51.6 0 0 0 0 1; 60 0 0 0 0 1")}, {"L", 1.5}, {"W", 1.5}}, false);
      gd->acceptEdit();
      waitIdle(w);
      Viewport* gv = w.viewport();
      gv->setGemGuides(true, 0.15);
      gv->grabFramebuffer();
      std::printf("    gem guides: %d stone(s) too close\n", gv->guideClashes());
      check(gv->guideClashes() == 2, "Gem Guides mark the two stones 1.6 mm apart (1.5 mm stones need 1.65), not the one far away");
      gv->setGemGuides(false, 0.15);
      gd->removeNode(two);
      waitIdle(w);
    }
    // Analyze: Length of a curve, Area & Volume of metal, Angle by three clicks
    {
      Document* ad = w.document();
      auto prompt = [&] { return w.findChild<QLabel*>("prompt")->text(); };
      const QString ln = ad->addNodeWith("drawnCurve", {{"points", std::string("0 0 0; 14 0 0")}, {"style", std::string("poly")}}, false);
      ad->acceptEdit();
      const QString cube = ad->addNodeWith("box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 10.0}, {"r", 0.0}, {"x", 80.0}}, false);
      ad->acceptEdit();
      waitIdle(w);
      ad->select(ln);
      w.runCommand("length");
      check(prompt().contains("14.000 mm"), qPrintable("Length reads a 14 mm line as 14.000 mm: " + prompt()));
      ad->select(cube);
      w.runCommand("areaVolume");
      check(prompt().contains("600.00 mm²") && prompt().contains("1000.00 mm³"), qPrintable("Area & Volume of a 10 mm cube: 600 mm², 1000 mm³: " + prompt()));
      ad->removeNodes({ln, cube});
      waitIdle(w);
    }
    // Dimension tab: values that stay in the design; a radius follows its circle
    {
      Document* dd = w.document();
      auto labelOf = [&](const QString& id) { for (auto& l : dd->result().labels) if (QString::fromStdString(l.nodeId) == id) return QString::fromStdString(l.text); return QString(); };
      const QString lin = dd->addNodeWith("dimension", {{"kind", std::string("linear")}, {"points", std::string("-40 30 0; -26 30 0; -33 34 0")}}, false);
      dd->acceptEdit();
      const QString circ = dd->addNodeWith("circle", {{"d", 10.0}, {"cx", -33.0}, {"cy", 45.0}}, false);
      dd->acceptEdit();
      const QString rad = dd->addNodeWith("dimension", {{"kind", std::string("radius")}, {"curve", circ.toStdString()}}, false);
      dd->acceptEdit();
      const QString ang = dd->addNodeWith("dimension", {{"kind", std::string("angle")}, {"points", std::string("-20 30 0; -30 30 0; -30 40 0")}}, false);
      dd->acceptEdit();
      const QString note = dd->addNodeWith("dimension", {{"kind", std::string("text")}, {"points", std::string("-33 55 0")}, {"text", std::string("Polish inside")}}, false);
      dd->acceptEdit();
      waitIdle(w);
      std::printf("    dimensions: %s · %s · %s · %s\n", qPrintable(labelOf(lin)), qPrintable(labelOf(rad)), qPrintable(labelOf(ang)), qPrintable(labelOf(note)));
      check(labelOf(lin) == "14.00 mm" && labelOf(rad) == "R 5.00 mm" && labelOf(ang) == "90.0°" && labelOf(note) == "Polish inside", "Dimension tab: linear, radius, angle and note read right");
      dd->setParam(circ, "d", 12.0);
      waitIdle(w);
      check(labelOf(rad) == "R 6.00 mm", "a radius dimension follows its circle (5 → 6 mm)");
      Viewport* dv = w.viewport();
      dv->setViewKind(Viewport::ViewKind::Top);
      dv->frameAll();
      waitIdle(w);
      dv->grabFramebuffer();
      int shown = 0;
      for (auto* l : dv->findChildren<QLabel*>("dimLabel")) shown += l->isVisible();
      check(shown >= 4, "dimension labels show in the view");
      if (!shotDir.isEmpty()) w.grab().save(shotDir + "/dimensions.png");
      dd->removeNodes({lin, circ, rad, ang, note});
      dv->setViewKind(Viewport::ViewKind::Perspective);
      dv->frameAll();
      waitIdle(w);
    }
    // Render Studio: F12 opens it, passes arrive and sharpen the picture, Stop keeps the image
    {
      w.viewport()->frameAll();  // the render takes the active view's camera
      waitIdle(w);
      RenderWindow* rw = w.openRender();
      QApplication::processEvents();
      const QSize sizeAtStart = rw->size();
      rw->start();
      QElapsedTimer rt;
      rt.start();
      QSize biggest = sizeAtStart;
      while (rw->passesDone() < 3 && rt.elapsed() < 90000) { QApplication::processEvents(QEventLoop::AllEvents, 30); biggest = biggest.expandedTo(rw->size()); }
      const int passes = rw->passesDone();
      const QSize needs = rw->layout()->minimumSize();
      std::printf("    render window %dx%d at the start, at most %dx%d while rendering; its layout needs at least %dx%d\n", sizeAtStart.width(), sizeAtStart.height(),
                  biggest.width(), biggest.height(), needs.width(), needs.height());
      check(biggest == sizeAtStart && needs.width() <= sizeAtStart.width() && needs.height() <= sizeAtStart.height(),
            "Render Studio: the window keeps its size while the picture comes in (the picture never demands more room)");
      rw->stop();
      QApplication::processEvents();
      const QImage img = rw->image();
      double sum = 0, sum2 = 0;
      int n = 0;
      for (int y = 0; y < img.height(); y += 7)
        for (int x = 0; x < img.width(); x += 7) { const double g = qGray(img.pixel(x, y)); sum += g; sum2 += g * g; n++; }
      const double mean = n ? sum / n : 0, var = n ? sum2 / n - mean * mean : 0;
      std::printf("    render: %d passes in %.1f s, %dx%d, mean %.0f, contrast %.0f\n", passes, rt.elapsed() / 1000.0, img.width(), img.height(), mean, std::sqrt(std::max(0.0, var)));
      check(passes >= 3 && !img.isNull(), "Render Studio: passes arrive while it renders");
      check(mean > 20 && var > 100, "Render Studio: the picture shows the design (not blank)");
      check(!rw->running(), "Render Studio: Stop stops");
      if (!shotDir.isEmpty()) { img.save(shotDir + "/render.png"); rw->grab().save(shotDir + "/render-window.png"); }
      // materials, batch and turntable at the quick size and draft quality
      rw->findChild<QComboBox*>("renderSize")->setCurrentIndex(5);
      rw->findChild<QComboBox*>("renderQuality")->setCurrentIndex(0);
      auto renderOnce = [&](const QString& metal, const QString& stone) {
        rw->setLook(metal, "Satin", stone);
        rw->start();
        QElapsedTimer t2;
        t2.start();
        while (rw->running() && t2.elapsed() < 120000) QApplication::processEvents(QEventLoop::AllEvents, 30);
        double rs = 0, gs = 0;
        const QImage im = rw->image();
        for (int yy = 0; yy < im.height(); yy += 5)
          for (int xx = 0; xx < im.width(); xx += 5) { const QColor c = im.pixelColor(xx, yy); if (c.saturation() > 40) { rs += c.red(); gs += c.green(); } }
        return gs > 0 ? rs / gs : 1.0;  // warmth of the coloured pixels
      };
      const double white = renderOnce("au18w", ""), rose = renderOnce("au18r", "ruby");
      std::printf("    Render Studio materials: warmth white gold %.2f, rose gold + ruby %.2f\n", white, rose);
      check(rose > white + 0.08, "Render Studio: the Metal and Stones choices change the picture (rose gold and ruby come out warmer)");
      rw->setLook("", "Polished", "");
      QTemporaryDir out;
      rw->batch(out.path(), "t");
      QElapsedTimer t4;
      t4.start();
      while (rw->running() && t4.elapsed() < 300000) QApplication::processEvents(QEventLoop::AllEvents, 30);
      QApplication::processEvents();
      const QStringList views = QDir(out.path()).entryList({"t-*.png"});
      check(views.size() == 4 && views.contains("t-front.png") && views.contains("t-top.png"), QString("Render Studio Batch: 4 views written (%1)").arg(views.join(", ")).toUtf8().constData());
      rw->turntable(out.path(), "tt", 4);
      t4.restart();
      while (rw->running() && t4.elapsed() < 300000) QApplication::processEvents(QEventLoop::AllEvents, 30);
      QApplication::processEvents();
      const QStringList frames = QDir(out.path()).entryList({"tt-turntable-*.png"});
      const bool differ = frames.size() == 4 && QImage(out.filePath(frames[0])) != QImage(out.filePath(frames[1]));
      check(frames.size() == 4 && differ, "Render Studio Turntable: 4 frames written, each from a different angle");
      if (!shotDir.isEmpty() && frames.size() == 4) QFile::copy(out.filePath(frames[1]), shotDir + "/turntable-1.png");
      rw->close();
      QApplication::processEvents();
    }
    // MatrixGold layout: category tabs with one command row, the main menu, Quick Commands, Display Modes, the
    // command line under the views, and Dynamic Commands' search / filter
    {
      auto* rb = w.findChild<Ribbon*>();
      auto* tabs = rb ? rb->findChild<QTabBar*>("ribbonTabs") : nullptr;
      QStringList names;
      for (int i = 0; tabs && i < tabs->count(); i++) names << tabs->tabText(i);
      std::printf("    ribbon tabs: %s\n", qPrintable(names.join(" · ")));
      check(names.size() >= 10 && !names.contains("File") && names.first() == "Curve" && !names.contains("Pavé"), "ribbon: MatrixGold's categories (Curve first; no File or Pavé tab)");
      int rows = 0;
      for (auto* b : rb->findChildren<QToolButton*>("rowCmd")) rows += !b->text().isEmpty();
      check(rows > 80, "ribbon: every category has its command row");
      {  // a narrow window folds command groups into ▾ buttons instead of cutting commands off or widening the window
        const QSize was = w.size();
        auto* pages = rb->findChild<QStackedWidget*>("ribbonPages");
        for (int width : {1200, 1440}) {
          w.resize(width, 800);
          QApplication::processEvents();
          int cut = 0, foldedGroups = 0;
          QString where;
          for (int i = 0; tabs && i < tabs->count(); i++) {
            tabs->setCurrentIndex(i);
            QApplication::processEvents();
            QWidget* page = pages->currentWidget();
            for (auto* b : page->findChildren<QToolButton*>())
              if (b->isVisible() && b->geometry().right() > page->width()) { cut++; where = tabs->tabText(i) + ": " + b->text(); }
            for (auto* b : page->findChildren<QToolButton*>("rowGroup")) foldedGroups += b->isVisible();
            if (width == 1200 && tabs->tabText(i) == "Tools") pages->grab().save(shotDir + "/ribbon-tools-1200.png");
          }
          std::printf("    ribbon at %d px: %d groups folded into ▾ buttons%s\n", w.width(), foldedGroups, cut ? qPrintable(", cut off: " + where) : "");
          check(cut == 0 && w.width() <= width + 2, QString("ribbon at %1 px: every command reachable, nothing cut off").arg(width).toUtf8().constData());
        }
        w.resize(was);
        tabs->setCurrentIndex(0);
        QApplication::processEvents();
        // search shows a Filtered Commands row; Enter runs the first
        rb->search()->setText("gem");
        QApplication::processEvents();
        const int hits = int(pages->currentWidget()->findChildren<QToolButton*>("filteredCmd").size());
        rb->search()->clear();
        QApplication::processEvents();
        check(hits >= 8 && pages->currentIndex() == 0, "ribbon search: a Filtered Commands row while typing, the tab's row again when cleared");
        // ribbon settings: labels off makes the row icon-only
        QSettings st;
        st.setValue("ribbon/labels", false);
        QMetaObject::invokeMethod(rb, "applyLookNow");
        QApplication::processEvents();
        bool iconOnly = true;
        for (auto* b : rb->findChildren<QToolButton*>("rowCmd")) iconOnly &= b->toolButtonStyle() == Qt::ToolButtonIconOnly;
        st.remove("ribbon/labels");
        QMetaObject::invokeMethod(rb, "applyLookNow");
        check(iconOnly, "ribbon settings: labels off shows icons only");
      }
      QStringList menuNames, fileItems;
#ifdef Q_OS_MACOS
      if (auto* mb = w.findChild<QMenuBar*>())  // the Mac's own menu bar (works in full screen)
        for (auto* m : mb->actions()) {
          menuNames << m->text();
          if (m->text() == "File" && m->menu()) for (auto* a : m->menu()->actions()) if (!a->isSeparator()) fileItems << a->text();
        }
      {  // Blender: the menus are in the window's top bar too (the same menus as the Mac's bar)
        QStringList inWindow;
        for (auto* b : w.findChildren<QToolButton*>("topMenu")) inWindow << b->text();
        std::printf("    top bar menus: %s\n", qPrintable(inWindow.join(" · ")));
        check(inWindow == QStringList({"File", "Edit", "Render", "Window", "Help"}), "Blender's top bar: File · Edit · Render · Window · Help in the window");
      }
#else
      for (auto* b : w.findChildren<QToolButton*>("topMenu")) {
        menuNames << b->text();
        if (b->text() == "File") for (auto* a : b->menu()->actions()) if (!a->isSeparator()) fileItems << a->text();
      }
#endif
      std::printf("    menus: %s\n", qPrintable(menuNames.join(" · ")));
      check(menuNames.contains("File") && menuNames.contains("Edit") && menuNames.contains("Render") && menuNames.contains("Window") && menuNames.contains("Help") &&
                fileItems.contains("New") && fileItems.contains("Open") && fileItems.contains("Save"),
            "menus: File · Edit · Render · Window · Help, with New / Open / Save inside File");
      {  // Blender's 3D view: header menus, four shading buttons that change that view, a toolbar that starts tools,
         // the N sidebar holding every MatrixGold command
        QStringList headMenus;
        for (auto* b : w.findChildren<QToolButton*>("headerMenu")) if (b->isVisible()) headMenus << b->text();
        check(headMenus.contains("View") && headMenus.contains("Select") && headMenus.contains("Add") && headMenus.contains("Object"), "3D view header: View · Select · Add · Object");
        QList<QToolButton*> shades;
        for (auto* b : w.findChildren<QToolButton*>("shadeBtn")) if (b->isVisible()) shades << b;
        Viewport* sv = w.viewport();
        bool shadingWorks = shades.size() >= 4;
        if (shadingWorks) {
          shades[0]->click();
          shadingWorks &= sv->shading() == Viewport::Shading::Wireframe;
          shades[1]->click();
          shadingWorks &= sv->shading() == Viewport::Shading::Clay;
          shades[2]->click();
          shadingWorks &= sv->shading() == Viewport::Shading::Material;
        }
        check(shadingWorks, "3D view header: Wireframe / Solid / Material buttons shade the view");
        QToolButton* circleTool = nullptr;
        for (auto* b : w.findChildren<QToolButton*>("toolBtn")) if (b->property("toolId").toString() == "circle" && b->isVisible()) circleTool = b;
        if (circleTool) circleTool->click();
        const bool drawing = circleTool && sv->tool() == Viewport::Tool::Circle;
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&w, &esc);
        QApplication::processEvents();
        check(drawing && sv->tool() == Viewport::Tool::Select, "Toolbar: the Circle tool starts drawing, Esc goes back to Select");
        QSet<QString> onSide;
        for (auto* b : w.findChildren<QPushButton*>("sideCmd")) onSide << b->property("cmdId").toString();
        QStringList missing;  // every command has a button, except File / View / Render ones (those are menus)
        for (auto& c : w.commands()) if (c.tab != "File" && c.tab != "View" && c.tab != "Render" && !c.tab.isEmpty() && !onSide.contains(c.id)) missing << c.id;
        const int sideCmds = int(onSide.size());
        SideBar* side = nullptr;  // the 3D view's N sidebar (not the Render workspace's Project panel)
        for (auto* sb : w.findChildren<SideBar*>()) if (sb->objectName() != "studioProject") { side = sb; break; }
        const bool was = side && side->isVisible();
        QKeyEvent n(QEvent::KeyPress, Qt::Key_N, Qt::NoModifier, "n");
        sv->setFocus();
        QShortcutEvent dummy(QKeySequence(Qt::Key_N), 0);
        Q_UNUSED(dummy);
        for (auto* sc : w.findChildren<QShortcut*>()) if (sc->key() == QKeySequence(Qt::Key_N)) emit sc->activated();
        QApplication::processEvents();
        const bool toggled = side && side->isVisible() != was;
        for (auto* sc : w.findChildren<QShortcut*>()) if (sc->key() == QKeySequence(Qt::Key_N)) emit sc->activated();
        QApplication::processEvents();
        std::printf("    sidebar: %d command buttons%s; N toggled it %s\n", sideCmds, missing.isEmpty() ? "" : qPrintable(", missing: " + missing.join(", ")), toggled ? "off and on" : "NOT");
        check(missing.isEmpty() && toggled, "N sidebar: every MatrixGold command as a button, N shows / hides it");
      }
      {  // the mouse as Blender and MatrixGold users expect: left-drag on empty = box select, right-drag = orbit, click = pick one
        Viewport* mv = w.viewport();
        Document* d = w.document();
        mv->setViewKind(Viewport::ViewKind::Perspective);
        mv->frameAll();
        waitIdle(w);
        mv->grabFramebuffer();
        auto mouse = [&](QEvent::Type t, QPointF p, Qt::MouseButton b, Qt::MouseButtons bs, Qt::KeyboardModifiers m = Qt::NoModifier) {
          QMouseEvent ev(t, p, mv->mapToGlobal(p), b, bs, m);
          QApplication::sendEvent(mv, &ev);
        };
        auto drag = [&](QPointF a, QPointF b, Qt::MouseButton btn) {
          mouse(QEvent::MouseButtonPress, a, btn, btn);
          for (int i = 1; i <= 6; i++) mouse(QEvent::MouseMove, a + (b - a) * (i / 6.0), Qt::NoButton, btn);
          mouse(QEvent::MouseButtonRelease, b, btn, Qt::NoButton);
          QApplication::processEvents();
        };
        d->setSelection({});
        const QPointF tl(8, 8), br(mv->width() - 8.0, mv->height() - 8.0);
        drag(tl, br, Qt::LeftButton);  // a box round everything
        const int boxed = int(d->selection().size());
        const QVector3D eye0 = mv->cameraEye();
        drag(QPointF(mv->width() / 2.0, mv->height() / 2.0), QPointF(mv->width() / 2.0 + 80, mv->height() / 2.0 + 20), Qt::RightButton);
        const bool orbited = (mv->cameraEye() - eye0).length() > 0.5f;
        std::printf("    mouse: left-drag box selected %d objects; right-drag %s the view\n", boxed, orbited ? "orbited" : "did NOT orbit");
        check(boxed >= 2 && orbited, "Left-drag on empty space draws a selection box; right-drag orbits");
        d->setSelection({});
      }
      {  // a command that waits says so where the eyes are: a banner over the view, with the way out
        auto banner = [&]() -> CommandBanner* { for (auto* b : w.findChildren<CommandBanner*>()) if (b->isVisible()) return b; return nullptr; };
        auto bannerText = [&] { auto* b = banner(); auto* l = b ? b->findChild<QLabel*>("bannerText") : nullptr; return l ? l->text() : QString(); };
        auto bannerButtons = [&] { QStringList t; if (auto* b = banner()) for (auto* p : b->findChildren<QPushButton*>()) if (p->isVisibleTo(b)) t << p->text(); return t; };
        Document* d = w.document();
        const QStringList all = [&] { QStringList l; for (auto& n : d->nodes()) l << QString::fromStdString(n.id); return l; }();
        d->setVisible(all, false);  // no metal shown
        waitIdle(w);
        w.runCommand("gemsOnSurface");
        QApplication::processEvents();
        const QString noMetal = bannerText();
        const QStringList fixes = bannerButtons();
        std::printf("    Gems on Surface, no metal: banner '%s' buttons %s\n", qPrintable(QString(noMetal).remove(QRegularExpression("<[^>]*>")).left(70)), qPrintable(fixes.join(" | ")));
        check(noMetal.contains("needs metal") && fixes.contains("Box"), "A command that can't start says why on the view, with buttons that make what it needs");
        d->setVisible(all, true);
        waitIdle(w);
        w.runCommand("gemsOnSurface");
        QApplication::processEvents();
        const QString asks = bannerText();
        const QStringList ways = bannerButtons();
        if (!shotDir.isEmpty()) w.grab().save(shotDir + "/banner.png");
        QPushButton* cancel = nullptr;
        if (auto* b = banner()) for (auto* p : b->findChildren<QPushButton*>()) if (p->isVisibleTo(b) && p->text().startsWith("Cancel")) cancel = p;
        if (cancel) cancel->click();
        QApplication::processEvents();
        std::printf("    Gems on Surface on a ring: banner buttons %s; after Cancel the tool is %s\n", qPrintable(ways.join(" | ")), w.viewport()->tool() == Viewport::Tool::Select ? "Select" : "still placing");
        check(asks.contains("Click on the metal") && ways.size() == 2 && cancel && w.viewport()->tool() == Viewport::Tool::Select && !banner(),
              "A waiting command's banner says what to click, Done and Cancel; Cancel ends it and the banner goes");
      }
      {  // Blender's splash: picture, New File templates, Recent Files; it closes
        QStringList items;
        bool banner = false;
        QTimer::singleShot(300, [&] {
          for (auto* d : QApplication::topLevelWidgets())
            if (d->objectName() == "welcome" && d->isVisible()) {
              for (auto* b : d->findChildren<QToolButton*>("splashItem")) items << b->text();
              auto* l = d->findChild<QLabel*>("splashBanner");
              banner = l && !l->pixmap().isNull();
              if (!shotDir.isEmpty()) d->grab().save(shotDir + "/splash.png");
              static_cast<QDialog*>(d)->reject();
            }
        });
        w.showWelcome();
        std::printf("    splash: %s\n", qPrintable(items.join(" · ")));
        check(banner && items.contains("Halo Ring") && items.contains("Open…"), "Splash: a picture, New File templates and Open…, like Blender's");
      }
      int loose = 0;
      for (auto* b : w.findChildren<QToolButton*>("quickBtn")) loose += b->isVisible();
      check(loose == 0, "no loose file / undo icons in the top bar");
      int quick = int(w.findChildren<QToolButton*>("quickCmd").size());
      check(quick >= 20, "Quick Commands grid");
      {
        QMap<QString, QToolButton*> modes;
        for (auto* b : w.findChildren<QToolButton*>("displayMode")) modes[b->text()] = b;
        check(modes.size() == 5 && modes.contains("Ghosted") && modes.contains("Wire"), "Display Modes: Material, Studio, Clay, Ghosted, Wire");
        if (modes.contains("Ghosted") && modes.contains("Wire") && modes.contains("Material")) {
          Viewport* other = nullptr;
          for (auto* v : w.findChildren<Viewport*>()) if (v != w.viewport()) other = v;
          modes["Ghosted"]->click();
          check(w.viewport()->shading() == Viewport::Shading::Ghosted && (!other || other->shading() != Viewport::Shading::Ghosted), "Display Modes: a click shades only the active view");
          w.viewport()->grabFramebuffer().save(shotDir + "/display-ghosted.png");
          emit modes["Wire"]->customContextMenuRequested(QPoint(4, 4));
          bool all = true;
          for (auto* v : w.findChildren<Viewport*>()) if (v->objectName() != "studioView") all &= v->shading() == Viewport::Shading::Wireframe;
          check(all && modes["Wire"]->isChecked(), "Display Modes: right-click shades every view");
          w.viewport()->grabFramebuffer().save(shotDir + "/display-wire.png");
          emit modes["Material"]->customContextMenuRequested(QPoint(4, 4));
        }
      }
      {  // Window ▸ Reset Window Layout brings hidden and floated panels back
        QDockWidget *layers = nullptr, *display = nullptr;
        for (auto* d : w.findChildren<QDockWidget*>()) { if (d->objectName() == "history") layers = d; if (d->objectName() == "properties") display = d; }  // Outliner, Properties
        QAction* reset = nullptr;
        for (auto* a : w.findChildren<QAction*>()) if (a->text() == "Reset Window Layout") reset = a;
        if (layers && display && reset) {
          layers->hide();
          display->setFloating(true);
          reset->trigger();
          QApplication::processEvents();
          check(layers->isVisible() && !display->isFloating() && display->isVisible(), "Reset Window Layout puts every panel back");
        } else check(false, "Reset Window Layout puts every panel back");
      }
      if (auto* gt = w.findChild<QTableWidget*>("gemTable"); gt && gt->rowCount() > 1) {  // Gem Report ▸ Select
        gt->clearSelection();
        gt->selectRow(0);
        const QString id = gt->item(0, 0)->data(Qt::UserRole).toString();
        if (auto* b = w.findChild<QPushButton*>("gemReportSelect")) b->click();
        check(!id.isEmpty() && w.document()->selection() == QStringList{id}, "Gem Report: Select picks that row's stones in the view");
        w.document()->setSelection({});
      } else check(false, "Gem Report: Select picks that row's stones in the view");
      {  // Text on Curve: letters bent around a circle; text longer than an open curve says so
        Document* d = w.document();
        const QString circ = d->addNodeWith("circle", {{"d", 20.0}, {"plane", std::string("top")}}, false);
        d->acceptEdit();
        const QString t = d->addNodeWith("textOnCurve", {{"curve", circ.toStdString()}, {"text", std::string("Forever")}, {"size", 3.0}, {"depth", 0.8}}, false);
        d->acceptEdit();
        const QString ln = d->addNodeWith("drawnCurve", {{"points", std::string("0 0 0; 5 0 0")}, {"style", std::string("poly")}}, false);
        d->acceptEdit();
        const QString t2 = d->addNodeWith("textOnCurve", {{"curve", ln.toStdString()}, {"text", std::string("A much longer inscription")}, {"size", 3.0}}, false);
        d->acceptEdit();
        waitIdle(w);
        double rMin = 1e9, rMax = 0, vol = 0;
        std::string longErr;
        auto signedVolume = [&](const QString& id) {  // < 0: the letters came out mirrored (inside out)
          double v6 = 0;
          for (auto& p : d->result().parts)
            if (p.nodeId == id.toStdString())
              for (size_t k = 0; k + 2 < p.mesh.tri.size(); k += 3) {
                auto P = [&](int j) { const auto* q = &p.mesh.pos[size_t(p.mesh.tri[k + j]) * 3]; return V3{q[0], q[1], q[2]}; };
                v6 += dot(P(0), cross(P(1), P(2)));
              }
          return v6 / 6;
        };
        for (auto& p : d->result().parts)
          if (p.nodeId == t.toStdString())
            for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) { const double r = std::hypot(p.mesh.pos[i], p.mesh.pos[i + 1]); rMin = std::min(rMin, r); rMax = std::max(rMax, r); }
        const double volOut = signedVolume(t);
        d->setParam(t, "flip", true);
        waitIdle(w);
        const double volIn = signedVolume(t);
        double rInMax = 0;
        for (auto& p : d->result().parts)
          if (p.nodeId == t.toStdString())
            for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) rInMax = std::max(rInMax, double(std::hypot(p.mesh.pos[i], p.mesh.pos[i + 1])));
        std::printf("    Text on Curve: outward letters %.1f mm³, the other side %.1f mm³ (inside r %.2f)\n", volOut, volIn, rInMax);
        check(volOut > 0.5 && volIn > 0.5 && rInMax < 10.05, "Text on Curve: Other side puts the letters inside the circle, never mirrored");
        d->setParam(t, "flip", false);
        waitIdle(w);
        for (auto& e : d->result().stats.errors) if (e.find("longer than the curve") != std::string::npos) longErr = e;
        vol = d->result().stats.metalVolume;
        std::printf("    Text on Curve: letters between r %.2f and %.2f mm of a 10 mm circle; too long: %s\n", rMin, rMax, longErr.c_str());
        check(rMin > 9.95 && rMax < 13.5 && vol > 0, "Text on Curve: on a circle the letters stand outward like a coin's");
        check(longErr.find("longer than the curve") != std::string::npos, "Text on Curve: text longer than an open curve says so");
        w.viewport()->frameAll();
        waitIdle(w);
        w.viewport()->grabFramebuffer().save(shotDir + "/text-on-curve.png");
        d->removeNodes({t, t2, circ, ln});
        waitIdle(w);
      }
      {  // Eternity: every setting and coverage builds a clean ring
        Document* d = w.document();
        const QStringList before = [&] { QStringList l; for (auto& n : d->nodes()) l << QString::fromStdString(n.id); return l; }();
        d->setVisible(before, false);  // judge the eternity ring on its own
        waitIdle(w);
        for (const char* setting : {"shared", "channel", "ucut"})
          for (const char* cov : {"full", "threeQuarter", "half"}) {
            MainWindow::EternitySpec e;
            e.setting = setting;
            e.coverage = cov;
            e.size = 6.5;
            e.stone = 2.2;
            const QStringList ids = w.addEternity(e);
            waitIdle(w, 60000);
            const auto& r = d->result();
            std::vector<V3> at;
            double girdleR = 0;
            for (auto& p : r.parts) if (p.role == facet::Part::Gem) for (auto& f : p.frames) { at.push_back(f.o); girdleR = std::hypot(f.o.x, f.o.z); }
            double closest = 1e9, lowest = 1e9;
            for (size_t i = 0; i < at.size(); i++) {
              lowest = std::min(lowest, at[i].z);
              for (size_t j = i + 1; j < at.size(); j++) closest = std::min(closest, len(at[i] - at[j]));
            }
            // stones that would fit the arc at their own size plus a small gap
            const double arc = (std::string(cov) == "full" ? 1.0 : std::string(cov) == "half" ? 0.5 : 0.75) * 2 * 3.14159265 * girdleR;
            const int most = int(arc / 2.2) + 1, fewest = int(arc / (2.2 + 0.5));
            const bool topOnly = std::string(cov) != "half" || lowest > -0.5;  // half: nothing below the ring's middle
            std::printf("    eternity %-7s %-12s %2zu stones (fit %d-%d), centres %.2f mm apart, metal %s, errors %zu\n", setting, cov, at.size(), fewest, most, closest,
                        r.stats.watertight ? "one closed solid" : "NOT closed", r.stats.errors.size());
            check(r.stats.errors.empty() && r.stats.watertight && int(at.size()) >= fewest && int(at.size()) <= most && closest >= 2.2 - 1e-3 && topOnly,
                  QString("Eternity %1, %2: stones fill the arc without touching, metal is one closed solid").arg(setting, cov).toUtf8().constData());
            if (std::string(cov) == "full") { w.viewport()->frameAll(); waitIdle(w); w.viewport()->grabFramebuffer().save(shotDir + "/eternity-" + setting + ".png"); }
            d->removeNodes(ids);
            waitIdle(w);
          }
        // Gem Map: an eternity of 2.2 mm stones plus one 6 mm centre: two sizes keyed A and B
        {
          MainWindow::EternitySpec e;
          const QStringList ids = w.addEternity(e);
          const QString centre = d->addNodeWith("gem", {{"L", 6.0}, {"W", 6.0}, {"z", 12.0}}, false);
          d->acceptEdit();
          waitIdle(w, 60000);
          QImage page(1240, 1754, QImage::Format_RGB32);
          page.fill(Qt::white);
          QPainter gp(&page);
          const int sizes = w.paintGemMap(gp, QRect(40, 40, 1160, 1674));
          gp.end();
          page.save(shotDir + "/gem-map.png");
          int amber = 0, blue = 0;  // the A and B markers' colours
          for (int yy = 0; yy < page.height(); yy += 2)
            for (int xx = 0; xx < page.width(); xx += 2) {
              const QColor c = page.pixelColor(xx, yy);
              amber += std::abs(c.red() - 214) < 12 && std::abs(c.green() - 158) < 12 && c.blue() < 50;
              blue += c.red() < 50 && std::abs(c.green() - 140) < 12 && std::abs(c.blue() - 210) < 12;
            }
          std::printf("    Gem Map: %d sizes keyed, marker pixels A %d, B %d\n", sizes, amber, blue);
          check(sizes == 2 && amber > 300 && blue > 20, "Gem Map: each stone marked with its size's key on the views, with the key table");
          d->removeNodes(ids + QStringList{centre});
          waitIdle(w);
        }
        d->setVisible(before, true);
        waitIdle(w);
        // Thickness Map: switched on from its ribbon button; the thinnest wall agrees with Production Check's measure
        QToolButton* mapBtn = nullptr;
        for (auto* b : w.findChildren<QToolButton*>("rowCmd")) if (b->property("cmdId").toString() == "thicknessMap") mapBtn = b;
        if (mapBtn) {
          mapBtn->click();
          w.viewport()->frameAll();
          waitIdle(w);
          const QImage img = w.viewport()->grabFramebuffer();
          img.save(shotDir + "/thickness-map.png");
          int red = 0, green = 0;
          for (int yy = 0; yy < img.height(); yy += 3)
            for (int xx = 0; xx < img.width(); xx += 3) {
              const QColor c = img.pixelColor(xx, yy);
              red += c.red() > 140 && c.green() < 70 && c.blue() < 60;
              green += c.green() > 110 && c.red() < 110 && c.blue() < 110;
            }
          const double shown = w.viewport()->thinnestShown(), measured = facet::wallThickness(d->result().metalUnion, 0.8).min;
          auto* legend = w.viewport()->findChild<QLabel*>("thickLegend");
          std::printf("    Thickness Map: thinnest %.3f mm (Production Check measures %.3f), red px %d, green px %d\n", shown, measured, red, green);
          check(green > 200 && std::fabs(shown - measured) < 0.15 && legend && legend->isVisible(), "Thickness Map colours the metal by wall thickness, with its legend");
          mapBtn->click();
          waitIdle(w);
          check(!w.viewport()->thicknessMap() && !legend->isVisible(), "Thickness Map turns off again");
        } else check(false, "Thickness Map colours the metal by wall thickness, with its legend");
      }
      {  // typing values like a jeweller: select the ring, type 9 Enter (no Edit / F5 first); "id 18"; the panel takes values at once
        Document* d = w.document();
        const QString rail = d->addNodeWith("ringRail", {{"size", 7.0}}, false);
        d->acceptEdit();
        waitIdle(w);
        auto* cmd = w.findChild<QLineEdit*>("cmdLine");
        if (!rail.isEmpty() && cmd) {
          d->setSelection({rail});
          QApplication::processEvents();
          w.viewport()->setFocus();
          for (QChar ch : QString("9")) {
            QKeyEvent press(QEvent::KeyPress, Qt::Key_9, Qt::NoModifier, QString(ch));
            QApplication::sendEvent(QApplication::focusWidget() ? QApplication::focusWidget() : w.viewport(), &press);
          }
          const QString inLine = cmd->text();
          QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
          QApplication::sendEvent(cmd, &ret);
          waitIdle(w);
          const double s9 = d->node(rail)->num("size");
          std::printf("    typed '9' from the 3D view: the command line got '%s', ring size now %.2f\n", qPrintable(inLine), s9);
          check(inLine == "9" && std::fabs(s9 - 9) < 1e-9, "Typing a number with the ring selected sets its finger size (no Edit / F5 needed)");
          cmd->setText("id 18");
          QApplication::sendEvent(cmd, &ret);
          waitIdle(w);
          const SizeSystem& sys = facet::sizeSystem(d->node(rail)->str("region"));
          const double idNow = sys.toCirc(d->node(rail)->num("size")) / 3.14159265358979;
          std::printf("    'id 18' -> inner diameter %.3f mm\n", idNow);
          check(std::fabs(idNow - 18) < 0.01, "Typing 'id 18' sets the ring's inner diameter to 18 mm");
          auto* idField = w.findChild<QWidget*>("ringID");
          bool allEnabled = idField && idField->isEnabled();
          for (auto* f : w.findChildren<ScrubField*>()) if (f->isVisible()) allEnabled &= f->isEnabled();
          check(allEnabled, "Properties: the ring's values (and its ID) can be changed straight away, not greyed out");
          d->removeNodes({rail});
          waitIdle(w);
        } else check(false, "Typing a number with the ring selected sets its finger size (no Edit / F5 needed)");
      }
      if (auto* lp = w.findChild<LayersPanel*>()) {  // right-click a layer ▸ Select Objects on Layer
        Document* d = w.document();
        QString metal;
        for (auto& l : d->layers()) if (l.name == "Metal") metal = l.id;
        const int n = lp->selectLayer(metal);
        bool same = n > 0;
        for (auto& id : d->selection()) if (auto* nd = d->node(id)) same &= d->layerOf(*nd) == metal;
        std::printf("    Metal layer: %d objects selected\n", n);
        check(same && d->selection().size() == n, "Layers: select every object on a layer");
        d->setSelection({});
      }
      auto* hist = w.findChild<QLineEdit*>("panelFilter");
      const int visibleBefore = [&] { int n = 0; auto* t = w.historyTree(); for (int i = 0; t && i < t->topLevelItemCount(); i++) n += !t->topLevelItem(i)->isHidden(); return n; }();
      if (hist) hist->setText("zzz-no-such");
      QApplication::processEvents();
      const int visibleAfter = [&] { int n = 0; auto* t = w.historyTree(); for (int i = 0; t && i < t->topLevelItemCount(); i++) n += !t->topLevelItem(i)->isHidden(); return n; }();
      if (hist) hist->clear();
      check(visibleBefore > 0 && visibleAfter == 0, "Dynamic Commands search filters the list");
      if (auto* t = w.historyTree(); t && t->topLevelItemCount()) {  // pointing at a step lights it up in the view
        QTreeWidgetItem* it = nullptr;
        for (int i = 0; i < t->topLevelItemCount() && !it; i++) if (w.document()->node(t->topLevelItem(i)->data(0, Qt::UserRole).toString())) it = t->topLevelItem(i);
        const QString id = it ? it->data(0, Qt::UserRole).toString() : QString();
        if (it) emit t->itemEntered(it, 0);
        const bool lit = !id.isEmpty() && w.viewport()->hover() == QStringList{id};
        w.viewport()->grabFramebuffer().save(shotDir + "/hover.png");
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(t->viewport(), &leave);
        check(lit && w.viewport()->hover().isEmpty(), "Dynamic Commands: hovering a step highlights it in the view, leaving clears it");
      }
    }
    // the "viewport-first" measure: the main view's share of the window, at two common window sizes
    const QSize was = w.size();
    bool measured1440 = false;
    for (QSize sz : {QSize(1440, 900), QSize(1920, 1080)}) {
      if (w.isMaximized() || w.isFullScreen()) w.showNormal();  // a maximised window ignores resize
      w.resize(sz);
      QElapsedTimer settle;  // the window manager applies the size later on some platforms; wait for it and the layout
      settle.start();
      QSize vs;
      for (int still = 0; settle.elapsed() < 3000 && still < 3;) {
        for (QElapsedTimer t; !t.isValid() || t.elapsed() < 50;) { if (!t.isValid()) t.start(); QApplication::processEvents(QEventLoop::AllEvents, 20); QThread::msleep(5); }
        const QSize now = w.viewport()->size();
        still = w.size() == sz && now == vs ? still + 1 : 0;
        vs = now;
      }
      waitIdle(w);
      const double share = w.mainViewShare();
      std::printf("    main view %.1f %% of a %dx%d window (Model workspace, ribbon folded): %dx%d px\n", share * 100, w.width(), w.height(), w.viewport()->width(), w.viewport()->height());
      w.grab().save(shotDir + QString("/model-%1x%2.png").arg(sz.width()).arg(sz.height()));
      if (w.size() != sz) {  // a screen too small for this window (CI machines): say so rather than measure the wrong thing
        const QRect avail = w.screen() ? w.screen()->availableGeometry() : QRect();
        std::printf("    not measured: the window could not be made %dx%d on this screen (it is %dx%d; %dx%d available)\n", sz.width(), sz.height(), w.width(),
                    w.height(), avail.width(), avail.height());
        continue;
      }
      measured1440 = measured1440 || sz == QSize(1440, 900);
      if (share < 0.70) {  // where the rest went
        const QPoint vo = w.viewport()->mapTo(&w, QPoint());
        std::printf("    view at %d,%d; ", vo.x(), vo.y());
        for (auto* dk : w.findChildren<QDockWidget*>())
          if (dk->isVisible() && !dk->isFloating())
            std::printf("dock %s %dx%d (min %dx%d); ", qPrintable(dk->objectName()), dk->width(), dk->height(), dk->minimumSizeHint().width(), dk->minimumSizeHint().height());
        std::printf("\n");
      }
      // MatrixGold's full layout (left column, command row, command line) costs view: ~50 % at 1440x900, like MatrixGold.
      // T (left column) and Ctrl+F1 (command row) give it back; this guards the full layout against creeping further.
      check(share >= (sz.width() < 1600 ? 0.48 : 0.55), "the main view keeps at least MatrixGold's share of the window");
    }
    check(measured1440, "the main view's share was measured in a 1440x900 window");
    w.resize(was);
    waitIdle(w);
    v = w.viewport();  // switching workspaces made and retired views
  }
  {  // production check in a second window (this design stays as it is for the screenshot)
    MainWindow* pw = MainWindow::newWindow();
    Document* pd = pw->document();
    pd->newFromTemplate("solitaire");
    waitIdle(*pw);
    pw->runCommand("prodcheck");
    ProductionPanel* pp = pw->productionPanel();
    check(pp->hasCurrentReport() && pp->rowCount() >= 8, "Production Check lists its checks");
    size_t places = 0;
    for (auto& c : pp->report()->checks) if (c.level != Check::Pass) places += c.where.size();
    check(!pp->report()->notChecked.empty(), "and what Facet cannot check");
    std::printf("    production: %d failed, %d to review, %zu places marked\n", pp->report()->fails(), pp->report()->warnings(), places);
    check(pw->viewport()->markerCount() == int(places), "every finding with a place is marked in the views");
    pw->maximizeView(1);
    waitIdle(*pw);
    pw->grab().save(shotDir + "/production.png");
    pw->maximizeView(-1);
    ProductionRules r = pp->rules();
    r.minWall += 0.1;
    pp->setRules(r);
    check(!pp->hasCurrentReport() && pw->viewport()->markerCount() == 0, "changing a limit puts the check out of date and clears the marks");
    pw->runCommand("prodcheck");
    check(pp->hasCurrentReport(), "checking again");
    // the thickness tool measures the printed metal and warns against the panel's minimum wall
    Viewport* pv = pw->viewport();
    pv->viewFrom({0, -1, 0});
    waitIdle(*pw);
    const Mesh& m = pd->result().metalUnion;
    double zmin = 1e9, front = 1e9;  // the bottom of the shank, and its face towards the camera there
    for (size_t i = 2; i < m.pos.size(); i += 3) zmin = std::min(zmin, double(m.pos[i]));
    for (size_t i = 2; i < m.pos.size(); i += 3) if (m.pos[i] < zmin + 0.6) front = std::min(front, double(m.pos[i - 1]));
    QString read;
    QObject::connect(pv, &Viewport::measured, pw, [&](const QString& t) { read = t; });
    r.minWall = 4.9;
    pp->setRules(r);
    pv->setTool(Viewport::Tool::Thickness);
    click(pv, pv->screenOf({0, front, zmin + 0.3}));
    static const QRegularExpression num("<b>([0-9.]+) mm</b>");
    const double t = num.match(read).captured(1).toDouble();
    std::printf("    thickness tool: %s\n", qPrintable(QString(read).remove(QRegularExpression("<[^>]*>"))));
    check(t > 0.3 && t < 8 && read.contains("4.90 mm minimum wall"), "Thickness reads the band and warns against the set minimum wall");
    pv->setTool(Viewport::Tool::Select);
    pd->setParam(QString::fromStdString(pd->nodes().front().id), "size", 8.0);
    waitIdle(*pw);
    check(!pp->hasCurrentReport(), "editing the design puts the check out of date");
    pp->setRules(productionPresets().front());
    pw->hide();
    pw->deleteLater();
    QApplication::processEvents();
  }
  {  // stones are solid in Solid / Material; Rendered runs the path tracer in the view, refining
    v->viewFrom({0.3f, -1, 0.35f});
    v->setShading(Viewport::Shading::Material);
    waitIdle(w);
    check(!v->gemsAsWire(), "stones draw as solids in Material shading (not wireframe)");
    v->setShading(Viewport::Shading::Clay);
    check(!v->gemsAsWire(), "stones draw as solids in Solid shading");
    v->setShading(Viewport::Shading::Studio);
    QElapsedTimer t;
    t.start();
    while (v->livePasses() < 6 && t.elapsed() < 30000) { v->update(); QApplication::processEvents(QEventLoop::AllEvents, 50); }
    auto* live = v->findChild<QLabel*>("liveRender");
    QImage img = live ? live->pixmap().toImage() : QImage();
    int lo = 255, hi = 0;
    for (int y = 0; y < img.height(); y += 7) for (int x = 0; x < img.width(); x += 7) { const int g = qGray(img.pixel(x, y)); lo = std::min(lo, g); hi = std::max(hi, g); }
    std::printf("    rendered view: %d passes in %lld ms, grey %d..%d\n", v->livePasses(), t.elapsed(), lo, hi);
    check(live && live->isVisible() && v->livePasses() >= 6 && hi - lo > 40, "Rendered shading shows the live path-traced picture in the view");
    if (live) live->grab().save(shotDir + "/rendered-view.png");
    v->orbitBy(40, 0);
    waitIdle(w);
    t.restart();
    while (v->livePasses() < 6 && t.elapsed() < 30000) QApplication::processEvents(QEventLoop::AllEvents, 50);
    const QImage after = live ? live->pixmap().toImage() : QImage();
    int changed = 0;
    for (int y = 0; y < std::min(img.height(), after.height()); y += 7)
      for (int x = 0; x < std::min(img.width(), after.width()); x += 7) changed += std::abs(qGray(img.pixel(x, y)) - qGray(after.pixel(x, y))) > 30;
    check(changed > 20, "orbiting renders the new angle");
    v->setShading(Viewport::Shading::Material);
    waitIdle(w);
    check(live && !live->isVisible(), "leaving Rendered shading removes the picture");
  }
  {  // the command line stays hidden: letters typed in the view never open it, / does, Esc closes it
    auto* cmd = w.findChild<QLineEdit*>("cmdLine");
    d->select({});
    v->setFocus();
    QKeyEvent a(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, "a");
    QApplication::sendEvent(&w, &a);
    const bool stayedHidden = cmd && !cmd->isVisible();
    QKeyEvent slash(QEvent::KeyPress, Qt::Key_Slash, Qt::NoModifier, "/");
    QApplication::sendEvent(&w, &slash);
    const bool opened = cmd && cmd->isVisible();
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&w, &esc);
    check(stayedHidden && opened && cmd && !cmd->isVisible(), "command line: hidden, / opens it, Esc closes it, other keys leave it alone");
    // Matrix 9 from the keyboard: Circle, 0,0 Enter, d17.3 Enter (no mouse); Line, 0,0 Enter, @12,0 Enter
    auto typeIn = [&](const QString& text) {
      for (QChar ch : text) {
        const int key = ch == ',' ? Qt::Key_Comma : ch == '.' ? Qt::Key_Period : ch == '@' ? Qt::Key_At : ch == 'd' ? Qt::Key_D : ch == '-' ? Qt::Key_Minus : Qt::Key_0 + ch.digitValue();
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, QString(ch));
        QApplication::sendEvent(v, &press);
      }
      QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
      QApplication::sendEvent(v, &ret);
      waitIdle(w);
    };
    {
      v->setViewKind(Viewport::ViewKind::Top);
      const size_t n0 = d->nodes().size();
      w.runBuilder("circle");
      v->setFocus();
      typeIn("0,0");
      typeIn("d17.3");
      const bool made = d->nodes().size() == n0 + 1 && d->nodes().back().type == "circle";
      const double dia = made ? d->nodes().back().num("d") : 0, cx = made ? d->nodes().back().num("cx") : 99;
      std::printf("    typed circle: %s, Ø %.3f at x %.3f\n", made ? "made" : "NOT made", dia, cx);
      check(made && std::fabs(dia - 17.3) < 1e-6 && std::fabs(cx) < 1e-9, "keyboard: Circle, 0,0 Enter, d17.3 Enter makes a Ø17.3 circle at the centre");
      w.escape();
      d->acceptEdit();
      w.runBuilder("line");
      v->setFocus();
      typeIn("0,0");
      typeIn("@12,0");
      waitIdle(w);
      const bool lineOk = d->nodes().back().str("points") == "0 0 0; 12 0 0";  // the two typed points, 12 mm apart along X
      std::printf("    typed line: %s named '%s', points '%s'\n", lineOk ? "12 mm" : "WRONG length", d->nodes().back().name.c_str(), d->nodes().back().str("points").c_str());
      check(d->nodes().back().type == "drawnCurve" && lineOk && d->nodes().back().name == "Line", "keyboard: Line, 0,0 Enter, @12,0 Enter draws a 12 mm line named Line");
      w.escape();
      d->acceptEdit();
    }
    {  // Matrix 9 / Rhino way of working: letters type a command anywhere, Enter runs it, and it says where it is
      QSettings().setValue("prefs/keyboard", "matrix9");
      w.applySettings();
      d->select({});
      v->setFocus();
      for (QChar ch : QString("circle")) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_A + (ch.toUpper().unicode() - 'A'), Qt::NoModifier, QString(ch));
        QApplication::sendEvent(&w, &press);
      }
      const QString inLine = cmd ? cmd->text() : QString();
      QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
      if (cmd) QApplication::sendEvent(cmd, &ret);
      waitIdle(w);
      auto* info = w.findChild<QPlainTextEdit*>("cmdHistory");
      const bool taught = info && info->toPlainText().contains("Matrix 9 'circle' = Facet Circle") && info->toPlainText().contains("sidebar ▸ Curve");
      std::printf("    Matrix 9 mode: typed '%s', drawing a circle: %d, taught where it is: %d\n", qPrintable(inLine), int(v->tool() == Viewport::Tool::Circle), int(taught));
      check(inLine == "circle" && v->tool() == Viewport::Tool::Circle && taught, "Matrix 9 mode: typing 'circle' anywhere starts Circle and says where it lives in Facet");
      w.escape();
      QSettings().setValue("prefs/keyboard", "blender");
      w.applySettings();
#ifdef Q_OS_MACOS
      // a Windows keyboard's Ctrl (macOS Control) undoes, saves and redoes like ⌘ does
      bool undoCtrl = false, redoY = false;
      for (auto* a : w.findChildren<QAction*>()) {
        if (a->shortcuts().contains(QKeySequence::Undo)) undoCtrl |= a->shortcuts().contains(QKeySequence(Qt::META | Qt::Key_Z));
        if (a->shortcuts().contains(QKeySequence::Redo)) redoY |= a->shortcuts().contains(QKeySequence(Qt::META | Qt::Key_Y));
      }
      check(undoCtrl && redoY, "Windows keyboard: Ctrl+Z undoes and Ctrl+Y redoes, as well as ⌘");
#endif
    }
    // trackpad: a two-finger swipe in the Right view orbits into perspective (Blender), the slide after lifting is ignored
    v->setViewKind(Viewport::ViewKind::Right);
    const QPointF mid(v->width() / 2.0, v->height() / 2.0);
    QWheelEvent swipe(mid, v->mapToGlobal(mid), QPoint(40, 0), QPoint(40, 0), Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false, Qt::MouseEventSynthesizedBySystem);
    QApplication::sendEvent(v, &swipe);
    const bool persp = !v->parallel();
    const float yawAfter = v->yaw();
    QWheelEvent slide(mid, v->mapToGlobal(mid), QPoint(40, 0), QPoint(40, 0), Qt::NoButton, Qt::NoModifier, Qt::ScrollMomentum, false, Qt::MouseEventSynthesizedBySystem);
    QApplication::sendEvent(v, &slide);
    check(persp && std::fabs(yawAfter) > 0.5f && v->yaw() == yawAfter, "trackpad: orbiting the Right view turns it to perspective; no slide after the fingers lift");
    // the world centre is a snap point, named beside the cursor
    v->viewFrom({0.3f, -1, 0.35f});
    v->setOsnap(Viewport::Origin);
    V3 at;
    QString lab;
    const bool got = v->snapPoint(v->screenOf({0.05, 0.05, 0}), at, lab);
    check(got && lab.startsWith("Origin") && len(at) < 1e-9, "snapping: the world centre (origin) snaps and says so");
    v->setOsnap(Viewport::End | Viewport::Mid | Viewport::Cen | Viewport::Quad | Viewport::GemPt | Viewport::Origin);
  }
  {  // switching workspaces never resizes the window or needs more than a 13" laptop screen (full screen kept)
    w.resize(1280, 760);
    QApplication::processEvents();
    const QSize was = w.size();
    QString bad;
    for (const QString& ws : {"Model", "Stones", "Production", "Four Views", "Render", "Model"}) {
      w.applyWorkspace(ws);
      QApplication::processEvents();
      if (w.size() != was || w.minimumSizeHint().width() > 1280 || w.minimumSizeHint().height() > 760)
        bad += QString(" %1: %2x%3 (min %4x%5)").arg(ws).arg(w.width()).arg(w.height()).arg(w.minimumSizeHint().width()).arg(w.minimumSizeHint().height());
    }
    std::printf("    workspaces at 1280x760:%s\n", bad.isEmpty() ? " window unchanged in every one" : qPrintable(bad));
    check(bad.isEmpty(), "workspace tabs never resize the window (Four Views / Production fit a laptop, full screen stays)");
    // dropdowns open below their box, like Blender's (not macOS's list laid over it)
    QComboBox* mode = nullptr;
    for (auto* c : w.findChildren<QComboBox*>("modeBox")) if (c->isVisible()) { mode = c; break; }
    if (mode) {
      mode->showPopup();
      QApplication::processEvents();
      QWidget* pop = mode->view() ? mode->view()->window() : nullptr;
      const int top = pop ? pop->geometry().top() : -1, under = mode->mapToGlobal(QPoint(0, mode->height())).y();
      mode->hidePopup();
      check(pop && top >= under - 2, "Object Mode / Edit Mode list drops below the box");
    }
  }
  {  // the Render workspace: the top bar stays, the studio replaces everything under it
    w.resize(1440, 900);
    w.applyWorkspace("Render");
    RenderStudio* st = w.studio();
    Viewport* sv = st->view();
    QElapsedTimer t;
    t.start();
    while (sv->livePasses() < 6 && t.elapsed() < 30000) QApplication::processEvents(QEventLoop::AllEvents, 50);
    check(st->isVisible() && !v->isVisible() && sv->livePasses() >= 6, "Render tab: the studio fills the window and renders live");
    bool docksHidden = true;
    for (auto* d : w.findChildren<QDockWidget*>()) docksHidden &= !d->isVisible();
    check(docksHidden, "Render tab: the modelling panels give way");
    check(std::fabs(st->lensMM() - 85) < 1, "the studio starts on an 85 mm lens");
    check(st->apply("metal:" + QString::fromStdString(facet::metals().front().first)) && st->apply("env:1b") && QSettings().value("render/studio").toInt() == 1,
          "clicking library items sets the metal and the environment");
    t.restart();
    while (sv->livePasses() < 6 && t.elapsed() < 30000) QApplication::processEvents(QEventLoop::AllEvents, 50);
    st->saveCamera("Selftest hero");
    st->setLensMM(135);
    check(std::fabs(st->lensMM() - 135) < 1, "the lens changes to 135 mm");
    check(st->recallCamera("Selftest hero") && std::fabs(st->lensMM() - 85) < 1, "a saved camera comes back with its lens");
    st->saveStudio("Selftest look");  // Black · Sparkle, 85 mm
    st->apply("env:0");
    st->setLensMM(50);
    check(st->applyStudio("Selftest look") && QSettings().value("render/studio").toInt() == 1 && std::fabs(st->lensMM() - 85) < 1,
          "a saved Studio brings back its environment and camera");
    {
      QJsonObject all = QJsonDocument::fromJson(QSettings().value("render/studios").toByteArray()).object();
      all.remove("Selftest look");
      QSettings().setValue("render/studios", QJsonDocument(all).toJson(QJsonDocument::Compact));
    }
    t.restart();
    while (sv->livePasses() < 12 && t.elapsed() < 30000) QApplication::processEvents(QEventLoop::AllEvents, 50);
    auto* sst = st->findChild<QLabel*>("studioStatus");
    std::printf("    studio status: %s\n", sst ? qPrintable(sst->text()) : "(none)");
    check(sst && sst->text().contains("pass"), "the studio's status line counts the live passes");
    w.grab().save(shotDir + "/render-studio.png");
    // leave everything as it was for the user
    QJsonArray keep;
    for (const auto& c : QJsonDocument::fromJson(QSettings().value("render/cameras").toByteArray()).array()) if (c.toObject()["name"].toString() != "Selftest hero") keep.append(c);
    QSettings().setValue("render/cameras", QJsonDocument(keep).toJson(QJsonDocument::Compact));
    for (const char* k : {"render/metal", "render/env", "render/studio", "render/exposure"}) QSettings().remove(k);
    w.applyWorkspace("Model");
    waitIdle(w);
    check(!st->isVisible() && v->isVisible() && sv->shading() != Viewport::Shading::Studio, "back to Model: the modelling view returns, the studio stops tracing");
  }
  d->select(QString::fromStdString(ring.id));
  w.editSelected();
  v->viewFrom({0.3f, -1, 0.35f});
  waitIdle(w);
  w.grab().save(shotDir + "/selftest.png");
  w.escape();
  std::printf("selftest: %d failure(s); metal %.3f g, %d stones, %s\n", fails, d->result().stats.metalGrams, d->result().stats.stones, d->result().stats.watertight ? "watertight" : "NOT watertight");
  return fails;
}


// ---- --audit: press every ribbon command on a real design, answer its prompts like a user, and report
// anything that does nothing, leaves errors or produces no geometry. Dialogs are driven too (files land in <dir>).
// Contact sheets for looking at many states by eye: 3 x 3 screenshots per page, each labelled.
static void writeSheets(const QString& dir, const std::vector<std::pair<QString, QImage>>& shots, const QString& prefix) {
  QDir().mkpath(dir);
  const int tw = 660, th = 430, cols = 3, rows = 3;
  for (size_t first = 0, page = 1; first < shots.size(); first += cols * rows, page++) {
    QImage sheet(cols * tw, rows * (th + 22), QImage::Format_RGB32);
    sheet.fill(QColor(12, 12, 14));
    QPainter p(&sheet);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QFont f = p.font();
    f.setPixelSize(14);
    f.setBold(true);
    p.setFont(f);
    for (size_t i = first; i < std::min(shots.size(), first + cols * rows); i++) {
      const int k = int(i - first), x = (k % cols) * tw, y = (k / cols) * (th + 22);
      p.setPen(shots[i].first.contains("✗") ? QColor(255, 90, 80) : QColor(240, 210, 130));
      p.drawText(QRect(x + 6, y + 2, tw - 12, 20), Qt::AlignLeft | Qt::AlignVCenter, shots[i].first);
      QImage full = shots[i].second;
      full.setDevicePixelRatio(1);  // a Retina grab is drawn at its pixel size, not half
      full.save(QString("%1/%2-%3.png").arg(dir, prefix).arg(i + 1, 3, 10, QChar('0')));
      const QImage im = full.scaled(tw - 4, th - 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      p.drawImage(x + 2, y + 22, im);
    }
    p.end();
    sheet.save(QString("%1/sheet-%2-%3.png").arg(dir, prefix).arg(page, 2, 10, QChar('0')));
  }
}

int runAudit(MainWindow& w, const QString& dir) {
  using namespace facet;
  QDir().mkpath(dir);
  Document* d = w.doc_;
  auto digest = [](MainWindow& w) {
  QStringList g;
  g << "nodes:" + QString::fromUtf8(QJsonDocument(Document::toJson(w.doc_->nodes())).toJson(QJsonDocument::Compact));
  g << "selection:" + w.doc_->selected();
  for (size_t i = 0; i < w.views_.size(); i++) g << QString("view%1:").arg(i) + w.views_[i]->stateKey() + (w.panes_[i]->isVisible() ? " shown" : " hidden");
  g << "prompt:" + w.promptLabel_->text() + (w.promptBar_->isVisible() ? "1" : "0");
  for (auto* dk : w.findChildren<QDockWidget*>()) g << "dock " + dk->objectName() + ":" + (dk->isVisible() ? "1" : "0");
  g << QString("windows:%1").arg(MainWindow::windows().size());
  g << QString("dwt:%1").arg(w.dwt_);
  g << "panel:" + w.propertiesTab();
  g << QString("tooltip:%1").arg(QToolTip::isVisible() ? QToolTip::text() : QString());
  { QStringList folds; for (auto* f : w.findChildren<QWidget*>("foldBody")) folds << (f->isVisible() ? "1" : "0"); g << "folds:" + folds.join(""); }
  { int shown = 0; for (int i = 0; i < w.history_->topLevelItemCount(); i++) shown += !w.history_->topLevelItem(i)->isHidden(); g << QString("historyShown:%1").arg(shown); }
  g << "workspace:" + w.workspace();
  if (!w.views_.empty()) g << QString("aids:%1%2").arg(w.views_[0]->smartTrack()).arg(w.views_[0]->projecting());
  if (auto* pp = w.findChild<ProjectsPanel*>()) g << QString("projects:%1 %2").arg(ProjectsPanel::folder()).arg(pp->count());
  g << QString("render:%1 %2").arg(w.renderWin_ && w.renderWin_->isVisible()).arg(w.renderWin_ ? w.renderWin_->passesDone() : -1);
  g << QString("gemWire:%1").arg(!w.views_.empty() && w.views_[0]->gemWire());
  if (auto* rb = w.findChild<Ribbon*>()) g << "ribbonTab:" + rb->currentTab() + (rb->folded() ? " folded" : "");
  {  // Blender's shell: folded panels, sidebar and its tab, toolbar tool and visibility, Outliner mode, shading per view
    QString ui;
    for (auto* f : w.findChildren<FoldPanel*>()) ui += f->isOpen() ? "o" : "c";
    for (auto* sb : w.findChildren<SideBar*>()) ui += QString(" side%1:%2").arg(sb->isVisible()).arg(sb->current());
    for (auto* t : w.findChildren<ToolStrip*>()) ui += QString(" tools%1:%2").arg(t->isVisible()).arg(t->active());
    if (auto* os = w.findChild<QStackedWidget*>("outlinerStack")) ui += QString(" outliner:%1").arg(os->currentIndex());
    for (auto* v : w.findChildren<Viewport*>()) ui += QString(" shade:%1").arg(int(v->shading()));
    if (auto* h = w.findChild<QPlainTextEdit*>("cmdHistory")) ui += QString(" info:%1").arg(h->document()->characterCount());
    for (auto* b : w.findChildren<QToolButton*>("timerBtn")) ui += QString(" timer:%1").arg(b->isChecked());
    g << "ui:" + ui;
    g << "job:" + QString::fromUtf8(QJsonDocument(w.document()->job()).toJson(QJsonDocument::Compact));
  }
  g << "workspace:" + w.workspace() + " of " + w.workspaceNames().join(",");
  if (auto* pp = w.productionPanel())
    g << QString("production:%1 rows %2").arg(pp->hasCurrentReport() ? pp->report()->fails() * 1000 + pp->report()->warnings() : -1).arg(pp->rowCount());
  QString lib;
  for (auto& [k, v] : w.library_->params()) lib += QString::fromStdString(k) + "=" + std::visit([](auto&& x) { if constexpr (std::is_same_v<std::decay_t<decltype(x)>, std::string>) return QString::fromStdString(x); else return QString::number(double(x)); }, v) + ";";
  g << "library:" + lib;
  QString lay = w.doc_->currentLayer() + "|";
  for (auto& l : w.doc_->layers()) lay += l.id + l.name + QString::number(l.visible) + QString::number(l.locked) + l.color.name() + ";";
  g << "layers:" + lay;
  return g;
};
  auto pump = [](int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) { QApplication::processEvents(QEventLoop::AllEvents, 20); QThread::msleep(5); } };
  bool hideDocks = true;
  auto scene = [&] {
    for (auto& x : MainWindow::windows()) if (x && x != &w) x->close();
    if (w.renderWin_) w.renderWin_->close();
    pump(50);
    w.cancelCommand();
    if (w.workspace() != "Model") w.applyWorkspace("Model", false);
    w.resetWorkspace();  // every command starts from the same layout: one view, default panels
    d->newFromTemplate("solitaire");
    QString circ = d->addNodeWith("circle", {{"d", 12.0}, {"plane", std::string("top")}}, false);
    d->addNodeWith("line", {}, false);
    d->addNodeWith("box", {{"z", 9.0}, {"sx", 4.0}, {"sy", 4.0}, {"sz", 3.0}}, false);  // overlaps the top of the band
    d->addNodeWith("gemsOnCurve", {{"curve", circ.toStdString()}}, false);
    waitIdle(w);
    for (auto& nn : d->nodes()) if (nn.type == "sweep1") d->select(QString::fromStdString(nn.id));  // the ring band
    if (hideDocks) for (auto* dk : w.findChildren<QDockWidget*>()) if (dk->objectName() != "properties" && dk->objectName() != "history") dk->hide();
    waitIdle(w);
  };
  // drive modal dialogs: save → a file named after the command, open → newest matching file, boxes → Discard/Yes/OK
  QString curId, pendingFile;
  QStringList boxes;
  // links and folders handed to the system (Finder / Explorer) are recorded instead of opened
  auto* urlSink = new UrlSink(&w);
  urlSink->fn = [&boxes](const QUrl& u) { boxes << "opened " + u.toString(); };
  for (const char* scheme : {"file", "http", "https", "mailto"}) QDesktopServices::setUrlHandler(scheme, urlSink, "open");
  QTimer modal;
  modal.setInterval(60);
  QObject::connect(&modal, &QTimer::timeout, [&] {
    static QWidget* seen = nullptr;
    QWidget* m = QApplication::activeModalWidget();
    if (m != seen) { seen = m; return; }
    seen = nullptr;
    static const QRegularExpression ext("\\*\\.(\\w+)");
    if (auto* fd = qobject_cast<QFileDialog*>(m); fd && fd->fileMode() == QFileDialog::Directory) {  // a folder picker: a fresh folder in the audit's
      const QString sub = dir + "/folder-" + curId + "-" + QString::number(QDateTime::currentMSecsSinceEpoch() % 100000);
      QDir().mkpath(sub);
      pendingFile = sub;
      fd->selectFile(sub);
      if (auto* name = fd->findChild<QLineEdit*>("fileNameEdit")) name->setText(sub);
      static_cast<QDialog*>(fd)->accept();
    } else if (auto* fd = qobject_cast<QFileDialog*>(m)) {
      fd->setOption(QFileDialog::DontConfirmOverwrite);  // a rerun into the same folder must not stop at "replace?"
      QStringList exts;
      for (auto it = ext.globalMatch(fd->selectedNameFilter()); it.hasNext();) exts << it.next().captured(1);
      if (fd->acceptMode() == QFileDialog::AcceptSave) pendingFile = dir + "/" + curId + "." + exts.value(0, "dat");
      else {
        pendingFile.clear();
        for (auto& fi : QDir(dir).entryInfoList(QDir::Files, QDir::Time)) if (exts.contains(fi.suffix())) { pendingFile = fi.absoluteFilePath(); break; }
      }
      if (pendingFile.isEmpty()) fd->reject();
      else if (auto* name = fd->findChild<QLineEdit*>("fileNameEdit")) { name->setText(pendingFile); static_cast<QDialog*>(fd)->accept(); }  // typed full path: no wait for the folder to load
      else { fd->selectFile(pendingFile); static_cast<QDialog*>(fd)->accept(); }
    } else if (auto* mb = qobject_cast<QMessageBox*>(m)) {
      boxes << mb->text().remove(QRegularExpression("<[^>]*>")).left(140).replace('\n', ' ');
      QAbstractButton* b = mb->button(QMessageBox::Discard);
      if (!b) b = mb->button(QMessageBox::Yes);
      if (!b) b = mb->button(QMessageBox::Ok);
      if (b) b->click(); else mb->accept();
    } else if (auto* in = qobject_cast<QInputDialog*>(m)) {
      in->setTextValue("Audit " + curId);  // a name, so the command has something to do
      in->accept();
    } else if (auto* dlg = qobject_cast<QDialog*>(m)) dlg->accept();
  });
  modal.start();
  QString measured;
  for (auto* v : w.views_) QObject::connect(v, &Viewport::measured, &w, [&](const QString& t) { measured = t; });

  scene();
  d->save(dir + "/scene.facet", nullptr);
  d->exportStl(dir + "/scene.stl", false, nullptr);
  int bad = 0, n = 0;
  const bool shotsOn = qEnvironmentVariableIsSet("FACET_AUDIT_SHOTS");  // a picture after every command, for review by eye
  std::vector<std::pair<QString, QImage>> shots;
  std::vector<Command> cmds = w.commands();
  if (!qEnvironmentVariable("FACET_AUDIT_PANELS_ONLY").isEmpty() || qEnvironmentVariableIsSet("FACET_AUDIT_TOUR_ONLY")) cmds.clear();
  if (!qEnvironmentVariable("FACET_AUDIT_ONLY").isEmpty()) {  // e.g. FACET_AUDIT_ONLY=line,circle
    const QStringList only = qEnvironmentVariable("FACET_AUDIT_ONLY").split(',');
    std::erase_if(cmds, [&](const Command& c) { return !only.contains(c.id); });
  }
  for (const Command& c : cmds) {
    QElapsedTimer reset;
    reset.start();
    scene();
    if (reset.elapsed() > 3000) std::fprintf(stderr, "audit: slow scene reset %lld ms (ready %d, synced %d)\n", reset.elapsed(), int(d->resultMatchesNodes()), int(w.view_->synced()));
    // put the window in a state where the command has something to do
    if (c.id == "redo") { d->acceptEdit(); d->undo(); }
    if (c.id == "ws_model" || c.id == "ws_reset") { w.runCommand("ws_stones"); pump(200); if (c.id == "ws_reset") { w.runCommand("ws_model"); pump(100); if (auto* a = w.areaHost()) a->split(a->areas().front(), Qt::Horizontal); pump(100); } }
    if (c.id == "revolve") d->select(d->addNodeWith("circle", {{"d", 3.0}, {"plane", std::string("front")}, {"cx", 6.0}}, false));  // bead profile beside the axis
    if (c.id == "v_material") for (auto* v : w.views_) v->setShading(Viewport::Shading::Clay);
    if (c.id == "v_one") w.runCommand("v_splitH");  // something for "1 View" to undo
    if (c.id == "v_persp") w.runCommand("v_top");     // the default view is already perspective
    if (c.id == "v_join" || c.id == "v_max") w.runCommand("v_splitV");
    if (c.id == "v_frame")
      for (auto* v : w.views_) {
        QWheelEvent we(QPointF(60, 60), v->mapToGlobal(QPointF(60, 60)), QPoint(), QPoint(0, 480), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(v, &we);
      }
    waitIdle(w);
    curId = c.id; pendingFile.clear(); boxes.clear(); measured.clear();
    const auto nodes0 = d->nodes();
    const size_t err0 = d->result().stats.errors.size();
    const QStringList before = digest(w);
    auto listing = [&] { QStringList l; for (auto& fi : QDir(dir).entryInfoList(QDir::Files)) l << fi.fileName() + "@" + QString::number(fi.lastModified().toMSecsSinceEpoch()) + "/" + QString::number(fi.size()); return l; };
    const QStringList files0 = listing();
    std::fprintf(stderr, "audit: %s\n", qPrintable(c.id));
    QElapsedTimer took;
    took.start();
    c.run();
    pump(150);
    // answer the command the way a user would
    std::set<std::string> used;
    for (int guard = 0; guard < 8; guard++) {
      pump(60);
      Viewport* v = w.view_;
      const auto tool = v->tool();
      if (w.pending_ && tool == Viewport::Tool::Pick) {
        const ParamDef pd = w.pending_->todo[w.pending_->idx];
        const int want = pd.kind == PKind::RefList ? 2 : 1;
        int got = 0;
        const auto nodes = d->nodes();
        for (auto it = nodes.rbegin(); it != nodes.rend() && got < want && w.pending_; ++it)
          if (w.fits(*it, pd) && !used.count(it->id) && std::none_of(w.pending_->params.begin(), w.pending_->params.end(), [&](auto& kv) { auto* s = std::get_if<std::string>(&kv.second); return s && *s == it->id; })) { used.insert(it->id); emit v->picked(QString::fromStdString(it->id)); got++; }
        if (!got) break;
        if (w.pending_ && pd.kind == PKind::RefList) w.finishCommand();
        continue;
      }
      V3 top{0, 0, -1e9};
      for (auto& p : d->result().parts) if (p.role == Part::Metal) for (size_t i = 0; i < p.mesh.pos.size(); i += 3) if (p.mesh.pos[i + 2] > top.z && std::fabs(p.mesh.pos[i]) < 2) top = {p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]};
      if (tool == Viewport::Tool::PlaceGems || tool == Viewport::Tool::PlaceProngs) {
        emit v->surfacePoint(top, {0, 0, 1});
        pump(60);
        emit v->surfacePoint(top + V3{0, 1.6, 0}, {0, 0, 1});
        pump(60);
        w.finishCommand();
        break;
      }
      if (tool == Viewport::Tool::Measure || tool == Viewport::Tool::Thickness) {
        waitIdle(w);
        click(v, v->screenOf(tool == Viewport::Tool::Measure ? V3{0, 0, 0} : top));
        if (tool == Viewport::Tool::Measure) click(v, v->screenOf({5, 0, 0}));
        pump(60);
        break;
      }
      static const std::map<Viewport::Tool, std::vector<V3>> shapes = {
          {Viewport::Tool::Circle, {{0, 0, 0}, {6, 0, 0}}}, {Viewport::Tool::Ellipse, {{0, 0, 0}, {5, 3, 0}}}, {Viewport::Tool::Rectangle, {{-4, -2, 0}, {4, 2, 0}}},
          {Viewport::Tool::Polygon, {{0, 0, 0}, {4, 0, 0}}}, {Viewport::Tool::Arc, {{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}}, {Viewport::Tool::Line, {{0, 0, 0}, {6, 2, 0}}},
          {Viewport::Tool::Curve, {{0, 0, 0}, {5, 0, 0}, {5, 5, 0}, {0, 6, 0}}}, {Viewport::Tool::Polyline, {{0, 0, 0}, {5, 0, 0}, {5, 5, 0}}}};
      if (auto it = shapes.find(tool); it != shapes.end()) { emit v->drawn(tool, it->second, "top"); pump(60); }
      break;
    }
    waitIdle(w);
    pump(100);
    // what happened?
    QString out;
    bool fail = false;
    std::vector<std::string> added;
    for (auto& nn : d->nodes()) if (std::none_of(nodes0.begin(), nodes0.end(), [&](const Node& o) { return o.id == nn.id; })) added.push_back(nn.id);
    const auto& st = d->result().stats;
    if (st.errors.size() > err0) { fail = true; for (size_t i = err0; i < st.errors.size(); i++) out += "ERROR " + QString::fromStdString(st.errors[i]) + "; "; }
    if (!added.empty() && d->resultMatchesNodes()) {
      for (auto& id : added) {
        const Node* nn = d->node(QString::fromStdString(id));
        bool geo = std::any_of(d->result().parts.begin(), d->result().parts.end(), [&](const Part& p) { return p.nodeId == id; });
        // inputs get auto-hidden when consumed; a node with no geometry of its own is a failure
        out += QString("+%1%2 ").arg(QString::fromStdString(nn->type), geo ? "" : " (NO GEOMETRY)");
        if (!geo) fail = true;
      }
    } else if (!pendingFile.isEmpty()) {
      QStringList fresh;
      for (auto& f : listing()) if (!files0.contains(f) && !f.endsWith("/0")) fresh << f.section('@', 0, 0);
      const bool opened = QFileInfo(pendingFile).exists() && !c.id.startsWith("save") && !c.id.startsWith("export") && c.id != "image" && !c.id.contains("report") && c.id != "gemcsv";
      out += !fresh.isEmpty() ? "wrote " + fresh.join(",") : opened ? "read " + QFileInfo(pendingFile).fileName() : "NO FILE WRITTEN";
      if (fresh.isEmpty() && !opened) fail = true;
    } else {
      const QStringList after = digest(w);
      QStringList changed;
      for (int i = 0; i < std::max(before.size(), after.size()); i++)
        if (before.value(i) != after.value(i)) changed << after.value(i, before.value(i)).section(':', 0, 0);
      if (changed.isEmpty() && boxes.isEmpty()) { out += "NOTHING HAPPENED"; fail = true; }
      else if (changed.isEmpty()) out += "reported";
      else out += "changed " + changed.join(",");
    }
    if (!measured.isEmpty()) out += " · measured " + measured.left(60);
    if (!boxes.isEmpty()) out += " · box: " + boxes.join(" | ");
    if (w.promptBar_->isVisible()) out += " · prompt: " + w.promptLabel_->text().remove(QRegularExpression("<[^>]*>")).left(90);
    std::printf("%s %-16s %-26s %5lld ms  %s\n", fail ? "✗" : "✓", qPrintable(c.id), qPrintable(c.label), took.elapsed(), qPrintable(out));
    if (shotsOn) {
      QImage im = w.grab().toImage();
      if (w.renderWin_ && w.renderWin_->isVisible()) im = w.renderWin_->grab().toImage();  // the window the command opened
      for (QWidget* tl : QApplication::topLevelWidgets())
        if (tl != &w && tl->isVisible() && tl->isWindow() && qobject_cast<QDialog*>(tl)) im = tl->grab().toImage();
      shots.push_back({QString("%1%2 · %3").arg(fail ? "✗ " : "").arg(c.id, c.label), im});
    }
    std::fflush(stdout);
    bad += fail;
    n++;
  }
  // pass 2: every other button in the window: panels, gem library, layers, status bar, prompt chips
  auto keyOf = [&](QAbstractButton* b) {
    QString k = QString(b->metaObject()->className()) + "|" + b->text() + "|" + b->toolTip().left(40);
    for (QObject* o = b->parent(); o && o != &w; o = o->parent()) if (!o->objectName().isEmpty()) { k += "|" + o->objectName(); break; }
    return k;
  };
  auto panelButtons = [&] {
    std::vector<std::pair<QString, QAbstractButton*>> out;
    std::map<QString, int> seenKeys;
    for (auto* b : w.findChildren<QAbstractButton*>()) {
      QWidget* dk = nullptr;  // buttons on a dock tab behind another tab count too (raised before the click)
      for (QWidget* o = b->parentWidget(); o && !dk; o = o->parentWidget()) if (qobject_cast<QDockWidget*>(o)) dk = o;
      bool skip = (dk && !dk->isVisible()) ||  // a panel the layout keeps closed (MatrixGold's left column: its tools have Blender homes now)
                  !b->isVisibleTo(dk ? dk : static_cast<QWidget*>(&w)) || !b->isEnabled() || b->objectName().startsWith("qt_") ||
                  QString(b->metaObject()->className()) == "QLineEditIconButton";  // Qt's own clear button inside a search box
      for (QObject* o = b; o && !skip; o = o->parent()) skip = o->objectName() == "ribbon";  // pass 1 covered the ribbon
      if (skip) continue;
      QString k = keyOf(b);
      out.push_back({k + "#" + QString::number(seenKeys[k]++), b});
    }
    return out;
  };
  hideDocks = false;
  scene();
  std::vector<QString> keys;
  for (auto& [k, b] : panelButtons()) keys.push_back(k);
  int bad2 = 0;
  if (qEnvironmentVariableIsSet("FACET_AUDIT_TOUR_ONLY")) keys.clear();
  for (auto& key : keys) {
    scene();
    QAbstractButton* b = nullptr;
    for (auto& [k, bb] : panelButtons()) if (k == key) b = bb;
    if (!b) { std::printf("? %s (not found after reset)\n", qPrintable(key)); continue; }
    curId = "btn"; pendingFile.clear(); boxes.clear(); measured.clear();
    for (QWidget* o = b->parentWidget(); o; o = o->parentWidget()) if (auto* dk = qobject_cast<QDockWidget*>(o)) { dk->show(); dk->raise(); }
    auto* tb = qobject_cast<QToolButton*>(b);
    auto* pb = qobject_cast<QPushButton*>(b);
    if (QMenu* menu = tb ? tb->menu() : pb ? pb->menu() : nullptr) {  // menu buttons: the menu must offer something
      int items = 0;
      for (auto* a : menu->actions()) items += !a->isSeparator() && a->isEnabled();
      std::printf("%s button %-60s menu with %d items\n", items ? "✓" : "✗", qPrintable(key.left(60)), items);
      bad2 += !items;
      if (!tb || tb->popupMode() == QToolButton::InstantPopup) continue;
    }
    if (b->text().startsWith("Select")) w.setToolAll(Viewport::Tool::Measure);  // Select must have something to end
    if (b->isCheckable() && b->isChecked() && b->group() && b->group()->exclusive()) {  // a tab already chosen: pick another first
      for (auto* sib : b->group()->buttons()) if (sib != b) { sib->click(); break; }
      pump(50);
    }
    if (b->isCheckable() && b->isChecked() && b->autoExclusive()) {  // a radio already chosen: pick a sibling first
      for (auto* sib : b->parentWidget()->findChildren<QAbstractButton*>()) if (sib != b && sib->autoExclusive()) { sib->click(); break; }
      pump(50);
    }
    if (b->text() == "Frame All")
      for (auto* v : w.views_) { QWheelEvent we(QPointF(60, 60), v->mapToGlobal(QPointF(60, 60)), QPoint(), QPoint(0, 480), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false); QApplication::sendEvent(v, &we); }
    pump(50);
    const QStringList before = digest(w);
    std::fprintf(stderr, "audit: button %s\n", qPrintable(key));
    b->click();
    pump(150);
    waitIdle(w);
    pump(100);
    const QStringList after = digest(w);
    QStringList changed;
    for (int i = 0; i < std::max(before.size(), after.size()); i++)
      if (before.value(i) != after.value(i)) changed << after.value(i, before.value(i)).section(':', 0, 0);
    const bool fail = changed.isEmpty() && boxes.isEmpty() && pendingFile.isEmpty();
    std::printf("%s button %-60s %s%s\n", fail ? "✗" : "✓", qPrintable(key.left(60)), fail ? "NOTHING HAPPENED" : qPrintable("changed " + changed.join(",")),
                boxes.isEmpty() ? "" : qPrintable(" · box: " + boxes.join(" | ").left(80)));
    std::fflush(stdout);
    bad2 += fail;
  }
  bad += bad2;
  modal.stop();
  if (shotsOn) {  // the tour: every place a person looks, for review by eye
    writeSheets(dir + "/sheets", shots, "commands");
    modal.stop();  // the tour closes its own dialogs after photographing them
    std::vector<std::pair<QString, QImage>> tour;
    auto snap = [&](const QString& what, QWidget* wd = nullptr) { pump(250); tour.push_back({what, (wd ? wd : static_cast<QWidget*>(&w))->grab().toImage()}); };
    scene();
    for (QSize sz : {QSize(1512, 945), QSize(1280, 760)}) {
      w.resize(sz);
      for (const QString& ws : {"Model", "Stones", "Production", "Four Views", "Render"}) {
        w.applyWorkspace(ws, false);
        snap(QString("workspace %1 at %2x%3").arg(ws).arg(sz.width()).arg(sz.height()));
      }
      w.applyWorkspace("Model", false);
    }
    w.resize(1512, 945);
    // the N sidebar's tabs and the Properties editor's pages
    SideBar* side = nullptr;
    if (!w.areas_->areas().empty()) side = qobject_cast<SideBar*>(w.areas_->areas().front()->sidebar());  // the shown view's N sidebar
    {
      int n = 0, vis = 0;
      for (auto* sb : w.findChildren<SideBar*>()) if (sb->objectName() == "sideBar") { n++; vis += sb->isVisible(); }
      std::printf("tour: %d N sidebars in the window (%d visible), %zu views, %zu areas\n", n, vis, w.views_.size(), w.areas_->areas().size());
    }
    std::printf("tour: sidebar %s\n", side ? "found" : "MISSING");
    if (side) side->show();
    if (side)
      for (const char* tab : {"Curve", "Surface", "Solid", "Rings", "Gems", "Settings", "Cutters", "Transform", "Mesh", "Measure"}) {
        side->setCurrent(tab);
        snap(QString("sidebar tab %1").arg(tab));
      }
    for (const char* page : {"object", "library", "info", "metalweights", "gemreport", "production"}) {
      w.showPanel(page);
      snap(QString("properties page %1").arg(page));
    }
    // every menu, opened
    QStringList seenMenus;
    for (auto* m : w.findChildren<QMenu*>()) {
      const QString t = m->title().isEmpty() ? m->objectName() : m->title();
      if (t.isEmpty() || seenMenus.contains(t) || m->actions().isEmpty()) continue;
      seenMenus << t;
      m->popup(w.mapToGlobal(QPoint(200, 120)));
      pump(150);
      tour.push_back({"menu " + t, m->grab().toImage()});
      m->hide();
    }
    // the Render workspace's Project tabs and Library tabs
    w.applyWorkspace("Render", false);
    if (auto* proj = w.studio()->findChild<SideBar*>("studioProject"))
      for (const char* tab : {"Scene", "Material", "Environment", "Lighting", "Camera", "Image"}) {
        proj->setCurrent(tab);
        snap(QString("render studio tab %1").arg(tab));
      }
    if (auto* lt = w.studio()->findChild<QTabBar*>("studioLibTabs"))
      for (int i = 1; i < lt->count(); i++) { lt->setCurrentIndex(i); snap("render studio library " + lt->tabText(i)); }
    w.applyWorkspace("Model", false);
    // dialogs: Preferences pages, the Render Output window, the splash
    for (const char* tab : {"General", "Display", "Navigation", "Prices", "Keys"}) {
      PreferencesDialog pd(&w, tab);
      pd.show();
      snap(QString("preferences %1").arg(tab), &pd);
    }
    if (RenderWindow* rw = w.openRender()) { snap("render output window", rw); rw->close(); }
    QTimer::singleShot(400, &w, [&] {
      if (QWidget* sp = QApplication::activePopupWidget() ? QApplication::activePopupWidget() : QApplication::activeModalWidget()) {
        tour.push_back({"splash", sp->grab().toImage()});
        sp->close();
      }
    });
    w.showWelcome();
    // the light appearance
    QSettings().setValue("prefs/appearance", "light");
    prefs::applyTheme();
    snap("light appearance: Model");
    w.showPanel("library");
    snap("light appearance: Gem Library");
    QSettings().setValue("prefs/appearance", "dark");
    prefs::applyTheme();
    writeSheets(dir + "/sheets", tour, "tour");
  }
  std::printf("audit: %d commands + %zu panel buttons, %d problem(s)\n", n, keys.size(), bad);
  return bad;
}

/** Installed-app check: save, reopen, export, re-import, PDF and PNG, and a design given on the command line.
    Exercises the deployed plugins (print support, image formats) on a machine without Qt. Exit code = failures. */
static int smoke(MainWindow& w, const QString& dir, const QStringList& files) {
  int fails = 0;
  auto check = [&](bool ok, const QString& what) { std::printf("%s %s\n", ok ? "✓" : "✗", qPrintable(what)); std::fflush(stdout); fails += !ok; };
  QDir().mkpath(dir);
  for (const QString& f : files) {  // what the Windows association and the macOS Finder hand over
    bool found = false;
    for (auto& x : MainWindow::windows())
      if (x && QFileInfo(x->document()->path()).absoluteFilePath() == QFileInfo(f).absoluteFilePath()) found = !x->document()->nodes().empty();
    check(found, "opened " + QFileInfo(f).fileName() + " from the command line");
  }
  Document* d = w.document();
  d->newFromTemplate("solitaire");
  check(waitIdle(w, 60000) && d->result().stats.watertight, "solitaire template builds a watertight solid");
  QString err;
  const QString facet = dir + "/smoke.facet", stl = dir + "/smoke.stl";
  check(d->save(facet, &err), "save " + facet + (err.isEmpty() ? QString() : " (" + err + ")"));
  Document again;
  check(again.open(facet, &err) && Document::toJson(again.nodes()) == Document::toJson(d->nodes()), "reopen gives the same design");
  check(d->exportStl(stl, true, &err), "export STL with stones");
  QFile in(stl);
  const std::string data = in.open(QIODevice::ReadOnly) ? Document::meshData(in.readAll(), false, &err) : std::string();
  check(!data.empty(), "the exported STL imports again");
  const QString tmf = dir + "/smoke.3mf";
  check(d->export3mf(tmf, true, &err), "export 3MF with stones");
  QFile in3(tmf);
  check(in3.open(QIODevice::ReadOnly) && !Document::meshData3mf(in3.readAll(), &err).empty(), "the exported 3MF imports again");
  {  // Rhino / MatrixGold: write with openNURBS, read back with openNURBS, and every triangle must survive
    const QString rh = dir + "/smoke.3dm";
    const bool wrote = d->export3dm(rh, true, &err);
    if (!wrote && err.contains("no .3dm support")) { std::printf("  - .3dm checks SKIPPED: this build has no openNURBS\n"); goto after3dm; }
    check(wrote, "export Rhino .3dm with stones" + (wrote ? QString() : " (" + err + ")"));
    QFile in4(rh);
    const std::string back = in4.open(QIODevice::ReadOnly) ? Document::meshData3dm(in4.readAll(), &err) : std::string();
    // every triangle that has an area: slivers whose corners round to one float point are dropped on export (Rhino drops them too)
    size_t want = 0, slivers = 0;
    auto count = [&](const facet::Mesh& m, size_t copies) {
      for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
        auto P = [&](int j) { const float* q = &m.pos[size_t(m.tri[t + j]) * 3]; return std::array<float, 3>{q[0], q[1], q[2]}; };
        const bool flat = P(0) == P(1) || P(1) == P(2) || P(0) == P(2);
        (flat ? slivers : want) += copies;
      }
    };
    count(d->result().metalUnion, 1);
    for (auto& p : d->result().parts) if (p.role == facet::Part::Gem) count(p.mesh, p.frames.size());
    const size_t got = back.empty() ? 0 : size_t(std::count(back.begin() + back.find('|') + 1, back.end(), ' ')) / 3;
    std::printf("    .3dm: %zu of %zu triangles read back (%zu zero-area slivers left out)\n", got, want, slivers);
    check(got == want && want > 0, "the .3dm reads back with every triangle that has an area (openNURBS)");
  }
after3dm:
  {
    QPdfWriter pdf(dir + "/smoke.pdf");
    QPainter p(&pdf);
    p.drawText(100, 100, "Facet smoke test");
  }
  check(QFileInfo(dir + "/smoke.pdf").size() > 500, "PDF written (print support deployed)");
  check(w.grab().save(dir + "/smoke.png") && QFileInfo(dir + "/smoke.png").size() > 1000, "PNG written (image formats deployed)");
  std::printf("smoke: %d failure(s)\n", fails);
  return fails;
}

/** Open a design from the Finder / Explorer or the command line: in the window that already has it, else an empty
    untouched window, else a new one. Problems are shown, not swallowed. */
int makeIcons(const QString& dir);  // IconMaker.cpp
static void openDesign(const QString& file) { MainWindow::openPath(file); }

/** macOS hands over a double-clicked .facet as an event, not a command-line argument. */
class FileOpenFilter : public QObject {
 public:
  using QObject::QObject;
  bool eventFilter(QObject* o, QEvent* e) override {
    if (e->type() == QEvent::FileOpen) { openDesign(static_cast<QFileOpenEvent*>(e)->file()); return true; }
    return QObject::eventFilter(o, e);
  }
};

// Automated runs fail on a signal connection Qt refused: it fails silently at run time (an autosave timer
// connected that way never fired).
static int gRefusedConnections = 0;
static QtMessageHandler gPrevHandler = nullptr;
static void countRefused(QtMsgType t, const QMessageLogContext& c, const QString& m) {
  if (m.contains("QObject::connect") || (c.category && QByteArray(c.category) == "qt.core.qobject.connect")) gRefusedConnections++;
  if (gPrevHandler) gPrevHandler(t, c, m);
  else std::fprintf(stderr, "%s\n", qPrintable(m));
}
static int withRefused(int failures) {
  if (gRefusedConnections) std::printf("✗ %d signal connection(s) refused by Qt (see the warnings above)\n", gRefusedConnections);
  return failures + gRefusedConnections;
}

int main(int argc, char** argv) {
  if (qEnvironmentVariableIsSet("FACET_TRACE_WARNING"))  // debug: stack of whoever triggers a matching Qt warning
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& m) {
      std::fprintf(stderr, "%s\n", qPrintable(m));
      if (!m.contains(qEnvironmentVariable("FACET_TRACE_WARNING"))) return;
#ifdef FACET_BACKTRACE
      void* fr[40];
      int n = backtrace(fr, 40);
      char** sy = backtrace_symbols(fr, n);
      for (int i = 2; i < n && i < 30; i++) std::fprintf(stderr, "    %s\n", sy[i]);
      std::free(sy);
#endif
    });
  {  // Settings ▸ Display ▸ Interface size: Qt reads the scale before the application exists
    const int pc = QSettings("Facet", "Facet").value("prefs/uiScale", 100).toInt();
    if (pc != 100 && pc >= 80 && pc <= 200 && !qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) qputenv("QT_SCALE_FACTOR", QByteArray::number(pc / 100.0));
  }
  QApplication app(argc, argv);
  QApplication::setApplicationName("Facet");
  QApplication::setOrganizationName("Facet");
  QApplication::setApplicationVersion(FACET_VERSION);
  app.setWindowIcon(QIcon(":/icons/facet-mark.svg"));
  QApplication::setStyle(QStyleFactory::create("Fusion"));
  prefs::setBaseStyle(kStyle);
  prefs::applyTheme();  // dark, light, or the system's (and follows it when it changes)
  QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, &app, [] { if (prefs::appearance() == "system") prefs::applyTheme(); });

  // Text builder: glyph outlines from the system font engine (core stays UI-free)
  facet::setTextOutlines([](const std::string& text, const std::string& family, double size, bool bold, double spacing) {
    QFont f(QString::fromStdString(family));
    f.setPixelSize(200);
    f.setBold(bold);
    QFontMetricsF fm(f);
    double k = size / std::max(1.0, fm.capHeight());  // letter height = capital height in mm
    f.setLetterSpacing(QFont::AbsoluteSpacing, spacing / k);
    QPainterPath path;
    path.addText(0, 0, f, QString::fromStdString(text));
    std::vector<std::vector<facet::V2>> out;
    for (const QPolygonF& poly : path.toSubpathPolygons()) {
      std::vector<facet::V2> o;
      for (const QPointF& q : poly) o.push_back({q.x() * k, -q.y() * k});
      if (o.size() > 2) out.push_back(std::move(o));
    }
    return out;
  });

  QCommandLineParser cli;
  QCommandLineOption selftestOpt("selftest", "Drive the UI with synthetic input, check results, save a screenshot into <dir>.", "dir");
  cli.addOption(selftestOpt);
  QCommandLineOption auditOpt("audit", "Press every command on a test design and report dead buttons, errors or empty results; files go to <dir>.", "dir");
  cli.addOption(auditOpt);
  QCommandLineOption tplOpt("template", "Start from a design template (screenshot checks).", "key");
  QCommandLineOption selOpt("select", "Select a node id after loading (screenshot checks).", "id");
  cli.addOption(tplOpt);
  cli.addOption(selOpt);
  QCommandLineOption wsOpt("workspace", "With --shot: switch to this workspace first (Model, Stones, Production, Four Views, Render).", "name");
  cli.addOption(wsOpt);
  QCommandLineOption shot("shot", "Render one frame of the default design to <png> and quit (for automated checks).", "png");
  cli.addOption(shot);
  QCommandLineOption renderOpt("render", "Render the design from the main view into <png> and quit (renderer checks).", "png");
  cli.addOption(renderOpt);
  QCommandLineOption samplesOpt("samples", "Render samples per pixel (with --render).", "n", "64");
  cli.addOption(samplesOpt);
  QCommandLineOption iconsOpt("icons", "Render the command icons with Facet's own builders and renderer into <dir>, then quit.", "dir");
  QCommandLineOption camOpt("camera", "Render camera as ex,ey,ez,tx,ty,tz in mm (with --render).", "eye,target");
  QCommandLineOption sizeOpt("size", "Render size WxH in pixels (with --render).", "WxH", "900x900");
  cli.addOption(sizeOpt);
  QCommandLineOption studioOpt("studio", "Render backdrop: white, black or warm (with --render).", "name", "white");
  cli.addOption(studioOpt);
  cli.addOption(camOpt);
  cli.addOption(iconsOpt);
  QCommandLineOption tabOpt("tab", "Open on this ribbon tab (screenshot checks).", "name");
  cli.addOption(tabOpt);
  QCommandLineOption smokeOpt("smoke", "Installed-app check: save, reopen, export, re-import, PDF, PNG into <dir>; exit code = failures.", "dir");
  cli.addOption(smokeOpt);
  QCommandLineOption perfOpt("perf", "Measure open, save, rebuild, UI stalls, frame times and memory against PERFORMANCE.md; writes <dir>/perf.json.", "dir");
  cli.addOption(perfOpt);
  QCommandLineOption quietOpt("quiet", "With the automated checks: windows fully transparent, click-through and behind everything, so nothing shows or gets in the way.");
  cli.addOption(quietOpt);
  cli.addPositionalArgument("file", "Design to open (.facet)");
  cli.process(app);
  // the checks still draw through the GPU (an off-screen platform has none), the windows just can't be seen
  struct Invisible : QObject {
    bool eventFilter(QObject* o, QEvent* e) override {
      // set again once macOS has made the real window (set at Show alone it was lost and the window showed)
      if (e->type() == QEvent::Show || e->type() == QEvent::WindowActivate || e->type() == QEvent::Expose)
        if (auto* wd = qobject_cast<QWidget*>(o); wd && wd->isWindow()) {
#ifdef Q_OS_MACOS
          quietMacWindow(reinterpret_cast<void*>(wd->winId()));  // transparent, click-through, behind everything
          QTimer::singleShot(0, wd, [wd] { quietMacWindow(reinterpret_cast<void*>(wd->winId())); });
#else
          if (wd->windowOpacity() > 0.03) wd->setWindowOpacity(0.0);
#endif
        }
      return false;
    }
  };
  if (cli.isSet(quietOpt)) {
    app.installEventFilter(new Invisible);
#ifdef Q_OS_MACOS
    quietMacBackground();
#endif
  }
  const bool automated = cli.isSet(selftestOpt) || cli.isSet(auditOpt) || cli.isSet(shot) || cli.isSet(smokeOpt) || cli.isSet(perfOpt) || cli.isSet(renderOpt);
  QTemporaryDir settingsDir;
  if (automated) {  // tests never read or change the user's preferences (process limits, saved styles)
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash must not swallow the results printed before it
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    gPrevHandler = qInstallMessageHandler(countRefused);
  }

  if (cli.isSet(iconsOpt)) return makeIcons(cli.value(iconsOpt));
  MainWindow w;
  app.installEventFilter(new FileOpenFilter(&app));
  for (const QString& f : cli.positionalArguments()) openDesign(f);
  if (cli.isSet(tplOpt)) w.document()->newFromTemplate(cli.value(tplOpt).toStdString());
  if (cli.isSet(selOpt)) w.document()->select(cli.value(selOpt));
  if (cli.isSet(tabOpt)) if (auto* rb = w.findChild<Ribbon*>()) rb->setCurrentTab(cli.value(tabOpt));
  w.show();
  // Facet stopped unexpectedly last time: what it autosaved is offered once, inside the splash (Blender's "Recover
  // Last Session"), never as a second window fighting it. Without the splash, the question comes alone.
  const QStringList orphans = automated ? QStringList() : Document::orphanedRecoveries(Document::defaultRecoveryDir());
  const bool splash = !automated && cli.positionalArguments().isEmpty() && !cli.isSet(tplOpt) && QSettings().value("prefs/showWelcome", true).toBool();
  w.setPendingRecovery(orphans);
  if (splash) QTimer::singleShot(400, &w, [&w] { w.showWelcome(); });
  else if (!orphans.isEmpty()) QTimer::singleShot(400, &w, [&w] { w.askRecovery(); });
  if (cli.isSet(selftestOpt)) return withRefused(selftest(w, cli.value(selftestOpt)));
  if (cli.isSet(perfOpt)) {
    w.resize(1440, 900);
    waitIdle(w);
    return withRefused(runPerf(w, cli.value(perfOpt)));
  }
  if (cli.isSet(smokeOpt)) {
    waitIdle(w);
    return withRefused(smoke(w, cli.value(smokeOpt), cli.positionalArguments()));
  }
  if (cli.isSet(auditOpt)) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    waitIdle(w);
    return withRefused(runAudit(w, cli.value(auditOpt)) ? 1 : 0);
  }

  if (cli.isSet(renderOpt)) {  // renderer check: frame, render N passes, save, report
    waitIdle(w);
    w.viewport()->frameAll();
    waitIdle(w);
    auto scene = facet::render::buildScene(w.document()->result());
    facet::render::Settings rs;
    const QStringList wh = cli.value(sizeOpt).split('x');
    rs.width = wh.size() == 2 ? std::clamp(wh[0].toInt(), 16, 4000) : 900;
    rs.height = wh.size() == 2 ? std::clamp(wh[1].toInt(), 16, 4000) : 900;
    const QVector3D e = w.viewport()->cameraEye(), t = w.viewport()->cameraTarget();
    rs.eye = {e.x(), e.y(), e.z()};
    rs.target = {t.x(), t.y(), t.z()};
    if (const QStringList c = cli.value(camOpt).split(','); c.size() == 6) {
      rs.eye = {c[0].toDouble(), c[1].toDouble(), c[2].toDouble()};
      rs.target = {c[3].toDouble(), c[4].toDouble(), c[5].toDouble()};
    }
    const QString studio = cli.value(studioOpt);
    rs.studio = studio == "black" ? facet::render::Studio::Black : studio == "warm" ? facet::render::Studio::Warm : facet::render::Studio::White;
    const int n = std::max(1, cli.value(samplesOpt).toInt());
    std::atomic<bool> cancel{false};
    std::vector<float> acc;
    QElapsedTimer tm;
    tm.start();
    for (int i = 0; i < n; i++) facet::render::tracePass(*scene, rs, i, acc, cancel);
    std::vector<uint8_t> rgb;
    facet::render::toneMap(acc, n, rs, rgb);
    QImage img(rgb.data(), rs.width, rs.height, rs.width * 3, QImage::Format_RGB888);
    const bool ok = img.save(cli.value(renderOpt));
    std::printf("render %s: %d spp, %zu triangles, %.1f s, %s\n", qPrintable(cli.value(renderOpt)), n, facet::render::triangleCount(*scene), tm.elapsed() / 1000.0, ok ? "saved" : "NOT saved");
    return ok ? 0 : 1;
  }
  if (cli.isSet(shot)) {
    const QString out = cli.value(shot);
    if (cli.isSet(sizeOpt)) {  // the window at this size (layout checks at 1280 x 800 and the like)
      const QStringList wh = cli.value(sizeOpt).split('x');
      if (wh.size() == 2) w.resize(wh[0].toInt(), wh[1].toInt());
    }
    if (cli.isSet(wsOpt)) {
      const QSize before = w.size();
      w.applyWorkspace(cli.value(wsOpt));
      QApplication::processEvents();
      std::printf("workspace %s: window %dx%d -> %dx%d, minimum %dx%d\n", qPrintable(cli.value(wsOpt)), before.width(), before.height(), w.width(), w.height(),
                  w.minimumSizeHint().width(), w.minimumSizeHint().height());
    }
    auto* timer = new QTimer(&w);
    QObject::connect(timer, &QTimer::timeout, &w, [&w, out, timer] {
      static int ticks = 0;
      if ((!w.viewport()->ready() || !w.document()->resultMatchesNodes()) && ++ticks < 400) return;
      timer->stop();
      w.viewport()->frameAll();
      // close-ups for reviews: FACET_SHOT_FOCUS="x,y,z,distance", FACET_SHOT_DIR="dx,dy,dz" (view direction), one big view
      if (const QStringList f = qEnvironmentVariable("FACET_SHOT_FOCUS").split(','); f.size() == 4) {
        w.maximizeView(1);
        if (const QStringList d = qEnvironmentVariable("FACET_SHOT_DIR").split(','); d.size() == 3)
          w.viewport()->viewFrom({d[0].toFloat(), d[1].toFloat(), d[2].toFloat()});
        w.viewport()->focusOn({f[0].toDouble(), f[1].toDouble(), f[2].toDouble()}, f[3].toFloat());
      }
      QTimer::singleShot(900, &w, [&w, out] {
        w.grab().save(out);
        const auto& s = w.document()->result().stats;
        std::printf("shot %s  metal %.3f g  stones %d  %.3f ct  %.0f ms  %s\n", qPrintable(out), s.metalGrams, s.stones, s.carats, s.ms, s.watertight ? "watertight" : "NOT watertight");
        QApplication::quit();
      });
    });
    timer->start(50);
  }
  return app.exec();
}
