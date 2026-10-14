#include <QApplication>
#include <QCommandLineParser>
#include <QStyleFactory>
#include <QTimer>

#include "Document.h"
#include "MainWindow.h"
#include "Viewport.h"

// Blender-like dark theme.
static const char* kStyle = R"(
QWidget { font-size: 12px; }
QMainWindow, QDockWidget, QScrollArea, QScrollArea > QWidget > QWidget { background: #2b2b2b; color: #e2e2e2; }
QDockWidget::title { background: #3a3a3a; padding: 5px 8px; font-weight: 600; }
QMenuBar { background: #3a3a3a; }
QMenuBar::item:selected { background: #4a4a4a; }
QMenu { background: #252525; border: 1px solid #111; padding: 4px; }
QMenu::item { padding: 5px 22px; border-radius: 4px; }
QMenu::item:selected { background: #4772b3; }
QToolBar#ribbon { background: #303030; border: 0; border-bottom: 1px solid #161616; spacing: 0; }
QToolBar { background: transparent; border: 0; spacing: 2px; }
QToolButton { color: #e2e2e2; padding: 4px 8px; border-radius: 5px; min-width: 64px; }
QToolButton:hover { background: #4a4a4a; }
QTabBar#ribbonTabs::tab { background: transparent; color: #a8a8a8; padding: 4px 14px; border: 0; border-bottom: 2px solid transparent; }
QTabBar#ribbonTabs::tab:selected { color: #fff; border-bottom: 2px solid #4772b3; }
QTabBar::tab { background: #303030; color: #bbb; padding: 5px 12px; border: 1px solid #1d1d1d; }
QTabBar::tab:selected { background: #3a3a3a; color: #fff; }
QWidget#vpHeader { background: #303030; border-bottom: 1px solid #161616; }
QWidget#seg QPushButton { background: #3d3d3d; color: #cfcfcf; border: 1px solid #1a1a1a; padding: 4px 11px; }
QWidget#seg QPushButton:hover { background: #4a4a4a; }
QWidget#seg QPushButton:checked { background: #4772b3; color: #fff; }
QTreeWidget, QListWidget, QTextBrowser { background: #262626; color: #e2e2e2; border: 0; outline: 0; }
QTreeWidget::item { padding: 4px 2px; }
QTreeWidget::item:selected, QListWidget::item:selected { background: #33476b; color: #fff; }
QComboBox { background: #2f2f2f; color: #e2e2e2; border: 1px solid #1a1a1a; border-radius: 4px; padding: 3px 8px; min-height: 16px; }
QComboBox QAbstractItemView { background: #252525; selection-background-color: #4772b3; }
QCheckBox::indicator { width: 15px; height: 15px; }
QLabel#propTitle { font-size: 14px; font-weight: 600; color: #fff; padding-top: 2px; }
QLabel#hint { color: #9a9a9a; }
QStatusBar { background: #3a3a3a; color: #cfcfcf; }
QStatusBar QLabel { padding: 0 6px; }
QPushButton { background: #545454; color: #eee; border: 1px solid #222; border-radius: 4px; padding: 4px 10px; }
QScrollBar:vertical { background: #262626; width: 10px; }
QScrollBar::handle:vertical { background: #4a4a4a; border-radius: 4px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
)";

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QApplication::setApplicationName("Facet");
  QApplication::setOrganizationName("Facet");
  QApplication::setApplicationVersion("0.2.0");
  QApplication::setStyle(QStyleFactory::create("Fusion"));
  QPalette pal;
  pal.setColor(QPalette::Window, QColor(43, 43, 43));
  pal.setColor(QPalette::WindowText, QColor(226, 226, 226));
  pal.setColor(QPalette::Base, QColor(38, 38, 38));
  pal.setColor(QPalette::Text, QColor(226, 226, 226));
  pal.setColor(QPalette::Button, QColor(61, 61, 61));
  pal.setColor(QPalette::ButtonText, QColor(226, 226, 226));
  pal.setColor(QPalette::Highlight, QColor(71, 114, 179));
  pal.setColor(QPalette::HighlightedText, Qt::white);
  app.setPalette(pal);
  app.setStyleSheet(kStyle);

  QCommandLineParser cli;
  QCommandLineOption shot("shot", "Render one frame of the default design to <png> and quit (for automated checks).", "png");
  cli.addOption(shot);
  cli.addPositionalArgument("file", "Design to open (.facet)");
  cli.process(app);

  MainWindow w;
  if (!cli.positionalArguments().isEmpty()) {
    QString err;
    w.document()->open(cli.positionalArguments().first(), &err);
  }
  w.show();

  if (cli.isSet(shot)) {
    const QString out = cli.value(shot);
    auto* timer = new QTimer(&w);
    QObject::connect(timer, &QTimer::timeout, &w, [&w, out, timer] {
      static int ticks = 0;
      if (!w.viewport()->ready() && ++ticks < 200) return;
      timer->stop();
      QTimer::singleShot(600, &w, [&w, out] {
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
