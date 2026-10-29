// Keyboards and habits: a Windows keyboard on a Mac (Ctrl does what ⌘ does), and the Matrix 9 / Rhino way of
// working (type a command anywhere, Enter or Space repeats the last one) next to Blender's single keys. Every typed
// Matrix 9 command also says where that tool lives in Facet, so the person learns the new layout while working.
#include <QAbstractButton>
#include <QAction>
#include <QDialog>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QTableWidget>
#include <QVBoxLayout>

#include "Document.h"
#include "MainWindow.h"
#include "Viewport.h"

namespace {

// Matrix 9 / Rhino command names (and their usual short forms) → Facet's command
const std::vector<std::pair<const char*, const char*>>& matrix9Names() {
  static const std::vector<std::pair<const char*, const char*>> m{
      // curves
      {"line", "line"}, {"lines", "polyline"}, {"polyline", "polyline"}, {"curve", "drawnCurve"}, {"interpcrv", "drawnCurve"},
      {"circle", "circle"}, {"arc", "arc"}, {"ellipse", "ellipse"}, {"rectangle", "rectangle"}, {"rect", "rectangle"},
      {"polygon", "polygon"}, {"offset", "offsetCurve"}, {"offsetcrv", "offsetCurve"}, {"fillet", "filletCorners"},
      {"filletcorners", "filletCorners"}, {"blendcrv", "blendCurves"}, {"blend", "blendCurves"}, {"crv2view", "curveFrom2Views"},
      {"project", "projectCurve"}, {"pull", "curveOnObject"}, {"crvseam", "changeSeam"}, {"rebuild", "rebuildCurve"},
      {"flip", "flipCurve"}, {"dir", "flipCurve"},
      // surfaces and solids
      {"extrudecrv", "extrude"}, {"extrude", "extrude"}, {"revolve", "revolve"}, {"loft", "loft"}, {"sweep1", "sweep1"},
      {"sweep2", "sweep2"}, {"pipe", "pipe"}, {"box", "box"}, {"sphere", "sphere"}, {"cylinder", "cylinder"}, {"cone", "cone"},
      {"torus", "torus"}, {"booleanunion", "union"}, {"union", "union"}, {"booleandifference", "difference"},
      {"difference", "difference"}, {"booleanintersection", "intersection"}, {"intersection", "intersection"},
      {"text", "text"}, {"textobject", "text"}, {"rope", "rope"}, {"milgrain", "milgrain"},
      // transform
      {"move", "transform"}, {"rotate", "transform"}, {"scale", "transform"}, {"copy", "duplicate"}, {"mirror", "mirror"},
      {"arraypolar", "polarArray"}, {"polararray", "polarArray"}, {"array", "linearArray"}, {"arraylinear", "linearArray"},
      {"arraycrv", "objectsOnCurve"}, {"bend", "bend"}, {"twist", "twist"}, {"taper", "taper"}, {"shear", "shear"},
      {"flow", "flowCurve"}, {"flowalongcrv", "flowCurve"}, {"flowalongsrf", "smartFlow"},
      // jewellery
      {"gem", "gem"}, {"gems", "library"}, {"gemsoncurve", "gemsOnCurve"}, {"gemoncurve", "gemsOnCurve"}, {"pave", "autoPave"},
      {"gemonsurface", "gemsOnSurface"}, {"gemsonsurface", "gemsOnSurface"}, {"halo", "halo"}, {"head", "head"},
      {"bezel", "bezel"}, {"prong", "prongPlacer"}, {"prongs", "prongPlacer"}, {"gallery", "galleryRail"}, {"bail", "bail"},
      {"ringrail", "ringRail"}, {"ringsize", "ringRail"}, {"shank", "shank"}, {"profile", "profilePlacer"},
      {"signet", "signet"}, {"eternity", "eternity"}, {"cutter", "gemCutter"}, {"gemcutter", "gemCutter"},
      // analyse, dimensions, mesh
      {"distance", "measure"}, {"dist", "measure"}, {"angle", "angle"}, {"length", "length"}, {"area", "areaVolume"},
      {"volume", "areaVolume"}, {"weight", "an_metal"}, {"metalweight", "an_metal"}, {"dim", "dimLinear"},
      {"dimradius", "dimRadius"}, {"dimdiameter", "dimDiameter"}, {"dimangle", "dimAngle"}, {"meshrepair", "meshRepair"},
      {"reducemesh", "meshReduce"}, {"smoothmesh", "meshSmooth"}, {"subd", "meshSmooth"},
      // views and files
      {"ze", "v_frame"}, {"zea", "v_frame"}, {"zoomextents", "v_frame"}, {"zoom", "v_frame"}, {"top", "v_top"},
      {"front", "v_front"}, {"right", "v_right"}, {"perspective", "v_persp"}, {"4view", "v_four"}, {"maxview", "v_max"},
      {"render", "render"}, {"save", "save"}, {"saveas", "saveas"}, {"open", "open"}, {"new", "new"}, {"import", "import"},
      {"export", "exportstl"}, {"undo", "undo"}, {"redo", "redo"},
  };
  return m;
}

QString key(QString t) { return t.remove(' ').remove('_').toLower(); }

}  // namespace

bool MainWindow::matrix9Keys() const { return QSettings().value("prefs/keyboard", "blender").toString() == "matrix9"; }

QString MainWindow::whereIs(const QString& id) const {
  // where a command lives in Facet: the sidebar tab, the Add menu, the top menus
  for (const Command& c : cmds_)
    if (c.id == id) {
      static const std::map<QString, QString> side{{"Curve", "Curve"}, {"Surface", "Surface"}, {"Solid", "Solid"}, {"Tools", "Rings"},
                                                   {"Gems", "Gems"}, {"Settings", "Settings"}, {"Cutters", "Cutters"}, {"Transform", "Transform"},
                                                   {"Mesh", "Mesh"}, {"Analyze", "Measure"}, {"Dimension", "Measure"}};
      QStringList at;
      if (auto it = side.find(c.tab); it != side.end()) at << "sidebar ▸ " + it->second + " tab (N)";
      if (c.tab != "File" && c.tab != "View" && c.tab != "Analyze" && c.tab != "Render" && c.tab != "Dimension")
        at << "Add ▸ " + QString(c.tab == "Tools" ? "Rings & Tools" : c.tab) + " (Shift+A)";
      if (c.tab == "File") at << "File menu";
      if (c.tab == "View") at << "the 3D view's View menu";
      if (c.tab == "Render") at << "Render menu (F12)";
      return at.join("  ·  ");
    }
  return {};
}

bool MainWindow::runMatrix9(const QString& typed) {
  const QString k = key(typed);
  if (k.isEmpty()) return false;
  // a few Matrix 9 words that are actions rather than commands
  const std::map<QString, std::function<void()>> actions{
      {"delete", [this] { doc_->removeNodes(doc_->selection()); }},
      {"hide", [this] { doc_->setVisible(doc_->selection(), false); }},
      {"show", [this] { for (auto& n : doc_->nodes()) if (!n.visible) doc_->setVisible(QString::fromStdString(n.id), true); }},
      {"selall", [this] { QStringList all; for (auto& n : doc_->nodes()) all << QString::fromStdString(n.id); doc_->setSelection(all); }},
      {"selnone", [this] { doc_->select({}); }},
      {"grid", [this] { for (auto* v : views_) v->setGrid(!v->gridOn()); }},
      {"ortho", [this] { if (orthoBtn_) orthoBtn_->toggle(); }},
      {"osnap", [this] { if (osnapBtn_) osnapBtn_->toggle(); }},
  };
  if (auto it = actions.find(k); it != actions.end()) {
    it->second();
    cmdHistory_->appendPlainText(QString("Matrix 9 '%1' done").arg(typed));
    return true;
  }
  for (auto& [name, id] : matrix9Names())
    if (k == name) {
      const QString cid = id;
      QString label = cid;
      for (const Command& c : cmds_) if (c.id == cid) label = c.label;
      runCommand(cid);
      lastCmd_ = cid;
      // teach while working: the same tool, and where it sits in Facet's layout
      const QString where = whereIs(cid);
      const QString lesson = QString("Matrix 9 '%1' = Facet %2%3").arg(typed, label, where.isEmpty() ? QString() : "   ·   also at: " + where);
      cmdHistory_->appendPlainText(lesson);
      statusBar()->showMessage(lesson, 8000);
      return true;
    }
  return false;
}

void MainWindow::applyKeyboard() {
  // Matrix 9 / Rhino habits: letters type commands, so Blender's single keys step aside (F-keys, Tab, Delete stay)
  const bool m9 = matrix9Keys();
  for (QShortcut* sc : findChildren<QShortcut*>()) {
    const QKeySequence s = sc->key();
    if (s.count() != 1) continue;
    const QKeyCombination kc = s[0];
    const int k = kc.key();
    const bool plain = (kc.keyboardModifiers() & ~Qt::KeypadModifier) == Qt::NoModifier &&
                       ((k >= Qt::Key_A && k <= Qt::Key_Z) || (k >= Qt::Key_0 && k <= Qt::Key_9) || k == Qt::Key_QuoteLeft);
    if (plain) sc->setEnabled(!m9);
  }
  for (QAction* a : findChildren<QAction*>()) {
    if (!a->property("plainKey").isValid() && a->shortcut().count() == 1) {
      const QKeyCombination kc = a->shortcut()[0];
      if (kc.keyboardModifiers() == Qt::NoModifier && kc.key() >= Qt::Key_A && kc.key() <= Qt::Key_Z) a->setProperty("plainKey", a->shortcut());
    }
    if (a->property("plainKey").isValid()) a->setShortcut(m9 ? QKeySequence() : a->property("plainKey").value<QKeySequence>());
  }
#ifdef Q_OS_MACOS
  // a Windows keyboard on a Mac: its Ctrl key arrives as macOS Control (Qt's Meta), so every ⌘ shortcut also answers
  // to Ctrl (Ctrl+Z, Ctrl+S, Ctrl+C…); Ctrl+Y redoes, as on Windows
  if (QSettings().value("prefs/windowsKeys", true).toBool()) {
    auto withCtrl = [](const QList<QKeySequence>& in) {
      QList<QKeySequence> out = in;
      for (const QKeySequence& s : in) {
        if (s.count() != 1 || !(s[0].keyboardModifiers() & Qt::ControlModifier)) continue;
        const QKeySequence alt(QKeyCombination((s[0].keyboardModifiers() & ~Qt::ControlModifier) | Qt::MetaModifier, s[0].key()));
        if (!out.contains(alt)) out << alt;
      }
      return out;
    };
    for (QAction* a : findChildren<QAction*>()) {
      QList<QKeySequence> ks = withCtrl(a->shortcuts());
      if (a->shortcuts().contains(QKeySequence(QKeySequence::Redo))) for (auto y : {QKeySequence(Qt::META | Qt::Key_Y), QKeySequence(Qt::CTRL | Qt::Key_Y)}) if (!ks.contains(y)) ks << y;
      if (ks != a->shortcuts()) a->setShortcuts(ks);
    }
    for (QShortcut* sc : findChildren<QShortcut*>()) {
      const QList<QKeySequence> ks = withCtrl(sc->keys());
      if (ks != sc->keys()) sc->setKeys(ks);
    }
  }
#endif
}

bool MainWindow::matrix9Key(QKeyEvent* e) {
  // Matrix 9: type a command anywhere; Enter or Space with nothing running repeats the last one
  if (!matrix9Keys() || (e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier))) return false;
  const bool idle = doc_->editing().isEmpty() && !pending_ && drawType_.empty() && placingNode_.isEmpty() && (!view_ || view_->tool() == Viewport::Tool::Select);
  if ((e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && idle && !lastCmd_.isEmpty()) {
    for (const Command& c : cmds_)
      if (c.id == lastCmd_) {
        cmdHistory_->appendPlainText("Repeat: " + c.label);
        runCommand(lastCmd_);
        return true;
      }
  }
  const QString t = e->text();
  if (t.size() == 1 && t[0].isLetter()) {
    openCommandLine();
    cmdLine_->insert(t);
    return true;
  }
  return false;
}

void MainWindow::showMatrix9Guide() {
  // Help ▸ Coming from Matrix 9: every Matrix 9 / Rhino command name, the Facet tool it runs and where that lives
  QDialog d(this);
  d.setWindowTitle("Coming from Matrix 9");
  d.resize(820, 640);
  auto* v = new QVBoxLayout(&d);
  auto* intro = new QLabel(
      "<b>Work the Matrix 9 way:</b> Settings ▸ Keys ▸ Keyboard style ▸ <i>Matrix 9 / Rhino</i>. Then type a command name "
      "anywhere (circle, move, booleanunion, ze…), Enter or Space repeats the last command, and numbers go straight in "
      "(Circle: 0,0 Enter, then 8.65 Enter, or d17.3 for a diameter). Ctrl works as on Windows (Ctrl+Z, Ctrl+S, Ctrl+Y). "
      "Each command you type also tells you where it is in Facet, so the layout becomes familiar as you go.");
  intro->setWordWrap(true);
  v->addWidget(intro);
  auto* find = new QLineEdit;
  find->setPlaceholderText("Find a Matrix 9 command (e.g. offset, arraypolar, pave)");
  find->setClearButtonEnabled(true);
  v->addWidget(find);
  auto* table = new QTableWidget(0, 3);
  table->setHorizontalHeaderLabels({"Type (Matrix 9 / Rhino)", "Facet tool", "Where it is in Facet"});
  table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
  table->verticalHeader()->hide();
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  for (auto& [name, id] : matrix9Names()) {
    QString label = id;
    QIcon icon;
    for (const Command& c : cmds_) if (c.id == id) { label = c.label; icon = c.icon; }
    const int r = table->rowCount();
    table->insertRow(r);
    table->setItem(r, 0, new QTableWidgetItem(name));
    table->setItem(r, 1, new QTableWidgetItem(icon, label));
    table->setItem(r, 2, new QTableWidgetItem(whereIs(id)));
  }
  table->resizeColumnsToContents();
  v->addWidget(table, 1);
  connect(find, &QLineEdit::textChanged, table, [table](const QString& q) {
    for (int r = 0; r < table->rowCount(); r++)
      table->setRowHidden(r, !q.isEmpty() && !table->item(r, 0)->text().contains(q, Qt::CaseInsensitive) && !table->item(r, 1)->text().contains(q, Qt::CaseInsensitive));
  });
  connect(table, &QTableWidget::cellDoubleClicked, &d, [this, &d, table](int r) {  // double-click: run it now
    const QString name = table->item(r, 0)->text();
    d.accept();
    runMatrix9(name);
  });
  d.exec();
}
