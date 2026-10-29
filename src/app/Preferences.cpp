#include "Preferences.h"

#include <QAction>
#include <QFileDialog>
#include <QStandardPaths>
#include <QApplication>
#include <QPalette>
#include <QRegularExpression>
#include <QStyleHints>
#include <QCheckBox>
#include <QKeySequenceEdit>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QHBoxLayout>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include "core/data.h"

namespace prefs {
static QSettings st() { return QSettings(); }  // never cached: the self-test points settings at a scratch file after start-up
int autosaveMinutes() { return std::clamp(st().value("prefs/autosaveMinutes", 1).toInt(), 1, 60); }
QString defaultRegion() { return st().value("prefs/defaultRegion", "us").toString(); }
QString defaultMetal() { return st().value("prefs/defaultMetal", "au18y").toString(); }
bool startFolded() { return st().value("prefs/startFolded", false).toBool(); }
QString currency() { return st().value("prefs/currency", "₹").toString(); }
double metalPricePerGram(const std::string& k) { return st().value("prefs/price/metal/" + QString::fromStdString(k), 0.0).toDouble(); }
double stonePricePerCarat(const std::string& k) { return st().value("prefs/price/stone/" + QString::fromStdString(k), 0.0).toDouble(); }
bool hasPrices() {
  for (auto& [k, m] : facet::metals()) if (metalPricePerGram(k) > 0) return true;
  for (auto& [k, s] : facet::stones()) if (stonePricePerCarat(k) > 0) return true;
  return false;
}
QString appearance() {
  if (qEnvironmentVariableIsSet("FACET_APPEARANCE")) return qEnvironmentVariable("FACET_APPEARANCE");  // screenshot checks of each look
  return st().value("prefs/appearance", "system").toString();
}
static QString& baseStyle() { static QString s; return s; }
void setBaseStyle(const QString& css) { baseStyle() = css; }
static bool& appliedLight() { static bool b = false; return b; }
bool lightTheme() { return appliedLight(); }  // the look on screen (icons follow it, not a fresh read of the setting)
static bool wantLight() {
  const QString a = appearance();
  if (a == "light") return true;
  if (a == "dark") return false;
  return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light;
}
static QColor lightOf(const QColor& c) {
  // greys: lightness flipped (dark panels → light panels, light text → dark text); accents (blue, gold) stay;
  // dark tinted backgrounds become pale tints of the same hue
  float h, sat, l, a;
  c.getHslF(&h, &sat, &l, &a);
  if (sat < 0.18f) return QColor::fromHslF(h, sat, std::clamp(0.985f - l * 0.93f, 0.08f, 0.98f), a);
  if (l < 0.3f) return QColor::fromHslF(h, std::min(sat, 0.45f), 0.88f, a);
  if (l > 0.7f) return QColor::fromHslF(h, sat, 0.38f, a);  // pale accents (light gold text) darken to stay readable
  return c;
}
void applyTheme() {
  const bool light = wantLight();
  appliedLight() = light;
  QPalette pal;
  auto col = [&](int r, int g, int b) { QColor c(r, g, b); return light ? lightOf(c) : c; };
  pal.setColor(QPalette::Window, col(43, 43, 43));
  pal.setColor(QPalette::WindowText, col(226, 226, 226));
  pal.setColor(QPalette::Base, col(38, 38, 38));
  pal.setColor(QPalette::AlternateBase, col(48, 48, 48));
  pal.setColor(QPalette::Text, col(226, 226, 226));
  pal.setColor(QPalette::Button, col(48, 48, 54));
  pal.setColor(QPalette::ButtonText, col(226, 226, 226));
  pal.setColor(QPalette::ToolTipBase, col(30, 30, 33));
  pal.setColor(QPalette::ToolTipText, col(226, 226, 226));
  pal.setColor(QPalette::PlaceholderText, col(130, 130, 136));
  pal.setColor(QPalette::Highlight, QColor(201, 162, 74));
  pal.setColor(QPalette::HighlightedText, QColor(20, 20, 20));
  qApp->setPalette(pal);
  QString css = baseStyle();
  if (light) {
    static const QRegularExpression hex("#([0-9a-fA-F]{6})\\b");
    QString out;
    qsizetype last = 0;
    for (auto it = hex.globalMatch(css); it.hasNext();) {
      auto m = it.next();
      out += css.mid(last, m.capturedStart() - last) + lightOf(QColor("#" + m.captured(1))).name();
      last = m.capturedEnd();
    }
    css = out + css.mid(last);
  }
  qApp->setStyleSheet(css);
}
QString actionName(const QAction* a) {
  QString t = a->text();
  t.remove('&');
  return t.section("   ", 0, 0).trimmed();  // "Edit Selected   F5" → "Edit Selected"
}
static QList<QAction*> editableActions(QWidget* window) {
  QList<QAction*> out;
  QStringList seen;
  for (QAction* a : window->findChildren<QAction*>()) {
    const QString n = actionName(a);
    if (n.isEmpty() || a->isSeparator() || a->menu() || a->property("windowEntry").toBool() || seen.contains(n)) continue;
    if (!qobject_cast<QMenu*>(a->parent()) && a->shortcut().isEmpty() && a->associatedObjects().isEmpty()) continue;
    seen << n;
    out << a;
  }
  std::sort(out.begin(), out.end(), [](QAction* x, QAction* y) { return actionName(x).localeAwareCompare(actionName(y)) < 0; });
  return out;
}
void applyKeys(QWidget* window) {
  QSettings s;
  for (QAction* a : window->findChildren<QAction*>()) {
    const QString n = actionName(a);
    if (n.isEmpty()) continue;
    if (!a->property("defaultKey").isValid()) a->setProperty("defaultKey", a->shortcut().toString(QKeySequence::PortableText));
    const QString k = s.contains("keys/" + n) ? s.value("keys/" + n).toString() : a->property("defaultKey").toString();
    a->setShortcut(QKeySequence::fromString(k, QKeySequence::PortableText));
  }
}
QString money(double v) {
  if (v <= 0) return {};
  return currency() + " " + QLocale(QLocale::English).toString(v, 'f', v >= 100 ? 0 : 2);
}
}  // namespace prefs

PreferencesDialog::PreferencesDialog(QWidget* parent, const QString& openTab) : QDialog(parent) {
  setWindowTitle("Settings");
  setObjectName("prefsDialog");
  resize(820, 640);  // room for the long option texts (a checkbox does not wrap)
  QSettings s;
  auto* v = new QVBoxLayout(this);
  auto* tabs = new QTabWidget;
  v->addWidget(tabs);
  auto page = [tabs](const QString& title) {
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* w = new QWidget;
    auto* f = new QFormLayout(w);
    f->setLabelAlignment(Qt::AlignRight);
    f->setContentsMargins(18, 16, 18, 16);
    f->setVerticalSpacing(10);
    scroll->setWidget(w);
    tabs->addTab(scroll, title);
    return f;
  };
  // General
  QFormLayout* g = page("General");
  auto* autosave = new QSpinBox;
  autosave->setRange(1, 60);
  autosave->setSuffix(" min");
  autosave->setValue(prefs::autosaveMinutes());
  autosave->setToolTip("How often unsaved work is copied to the recovery file (offered again after a crash)");
  g->addRow("Autosave every", autosave);
  auto* region = new QComboBox;
  for (auto& [k, sz] : facet::sizeSystems()) region->addItem(QString::fromStdString(sz.label), QString::fromStdString(k));
  region->setCurrentIndex(std::max(0, region->findData(prefs::defaultRegion())));
  g->addRow("Finger sizes for new rings", region);
  auto* metal = new QComboBox;
  for (auto& [k, m] : facet::metals()) metal->addItem(QString::fromStdString(m.label), QString::fromStdString(k));
  metal->setCurrentIndex(std::max(0, metal->findData(prefs::defaultMetal())));
  g->addRow("Metal for new parts", metal);
  auto* projRow = new QWidget;
  auto* ph = new QHBoxLayout(projRow);
  ph->setContentsMargins(0, 0, 0, 0);
  auto* projPath = new QLineEdit(s.value("prefs/projectsFolder", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/Facet").toString());
  auto* projPick = new QPushButton("…");
  projPick->setFixedWidth(32);
  connect(projPick, &QPushButton::clicked, this, [this, projPath] { const QString d = QFileDialog::getExistingDirectory(this, "Projects folder", projPath->text()); if (!d.isEmpty()) projPath->setText(d); });
  ph->addWidget(projPath, 1);
  ph->addWidget(projPick);
  g->addRow("Projects folder", projRow);
  // Display
  QFormLayout* d = page("Display");
  auto* wire = new QCheckBox("Always show stones as wireframe (otherwise they follow the 3D view's shading)");
  wire->setChecked(s.value("display/gemsWireOverlay", false).toBool());
  d->addRow("Gems", wire);
  auto* look = new QComboBox;
  look->addItem("Same as the system", "system");
  look->addItem("Dark", "dark");
  look->addItem("Light", "light");
  look->setCurrentIndex(std::max(0, look->findData(prefs::appearance())));
  d->addRow("Appearance", look);
  auto* uiScale = new QComboBox;
  for (int pc : {90, 100, 110, 125, 150}) uiScale->addItem(QString("%1 %").arg(pc), pc);
  uiScale->setCurrentIndex(std::max(0, uiScale->findData(s.value("prefs/uiScale", 100).toInt())));
  uiScale->setToolTip("Size of all text, buttons and panels. Takes effect the next time Facet starts.");
  d->addRow("Interface size (restart)", uiScale);
  auto* folded = new QCheckBox("Start with the command row folded (more room for the view)");
  folded->setChecked(prefs::startFolded());
  d->addRow("Command row", folded);
  // Navigation (Blender's Preferences ▸ Navigation)
  QFormLayout* nv = page("Navigation");
  auto* orbitSpeed = new QComboBox;
  for (auto [label, v] : std::vector<std::pair<const char*, double>>{{"Slow", 0.5}, {"Calm", 0.75}, {"Normal", 1.0}, {"Fast", 1.5}})
    orbitSpeed->addItem(label, v);
  orbitSpeed->setCurrentIndex(std::max(0, orbitSpeed->findData(s.value("nav/orbitSpeed", 0.75).toDouble())));
  nv->addRow("Orbit speed", orbitSpeed);
  auto* autoPersp = new QCheckBox("Orbiting a Top / Front / Right view turns it into a perspective view (Blender's Auto Perspective)");
  autoPersp->setChecked(s.value("nav/autoPerspective", true).toBool());
  nv->addRow("Auto perspective", autoPersp);
  auto* momentum = new QCheckBox("Keep sliding after the fingers leave the trackpad");
  momentum->setChecked(s.value("nav/momentum", false).toBool());
  momentum->setToolTip("Off: the view stops exactly where you let go");
  nv->addRow("Trackpad momentum", momentum);
  auto* invertX = new QCheckBox("Invert left / right");
  invertX->setChecked(s.value("nav/invertX", false).toBool());
  auto* invertY = new QCheckBox("Invert up / down");
  invertY->setChecked(s.value("nav/invertY", false).toBool());
  nv->addRow("Orbit direction", invertX);
  nv->addRow("", invertY);
  auto* zoomCursor = new QCheckBox("Zoom towards the mouse position (otherwise towards the centre of the view)");
  zoomCursor->setChecked(s.value("nav/zoomToMouse", true).toBool());
  nv->addRow("Zoom", zoomCursor);
  // Prices
  QFormLayout* p = page("Prices");
  auto* note = new QLabel("Facet multiplies the exact metal weights and carats by these prices to show an <b>estimated value</b> "
                          "in the status bar, Metal Weights and Gem Report. Enter today's prices from your supplier; leave 0 to hide.");
  note->setWordWrap(true);
  note->setObjectName("hint");
  p->addRow(note);
  auto* cur = new QLineEdit(prefs::currency());
  cur->setMaxLength(4);
  cur->setFixedWidth(60);
  p->addRow("Currency symbol", cur);
  std::vector<std::pair<std::string, QDoubleSpinBox*>> metalPrices, stonePrices;
  auto money = [](double val, const QString& suffix) {
    auto* b = new QDoubleSpinBox;
    b->setRange(0, 1e9);
    b->setDecimals(2);
    b->setSuffix(suffix);
    b->setValue(val);
    return b;
  };
  auto* mh = new QLabel("METAL  (price per gram)");
  mh->setObjectName("section");
  p->addRow(mh);
  for (auto& [k, m] : facet::metals()) {
    if (k == "wax" || k == "cutter") continue;
    auto* b = money(prefs::metalPricePerGram(k), " / g");
    metalPrices.push_back({k, b});
    p->addRow(QString::fromStdString(m.label), b);
  }
  auto* sh = new QLabel("STONES  (price per carat)");
  sh->setObjectName("section");
  p->addRow(sh);
  for (auto& [k, st] : facet::stones()) {
    auto* b = money(prefs::stonePricePerCarat(k), " / ct");
    stonePrices.push_back({k, b});
    p->addRow(QString::fromStdString(st.label), b);
  }
  // Keys: every menu command's shortcut; a clash with another command is shown in red and not saved
  std::vector<std::pair<QString, QKeySequenceEdit*>> keyEdits;
  if (parent) {
    QFormLayout* k = page("Keys");
    auto* kn = new QLabel("Click a box and press the new keys. Backspace in an empty box clears it. Blender's single keys "
                          "(G, R, S, Tab, H, Shift+A, Z…) work in the views and are fixed.");
    kn->setWordWrap(true);
    kn->setObjectName("hint");
    // the way of working: Blender's single keys, or Matrix 9 / Rhino (type a command anywhere, Enter repeats)
    auto* style = new QComboBox;
    style->addItem("Blender (single keys: G move, R rotate, S scale, N sidebar…)", "blender");
    style->addItem("Matrix 9 / Rhino (type a command anywhere, Enter or Space repeats it)", "matrix9");
    style->setCurrentIndex(std::max(0, style->findData(s.value("prefs/keyboard", "blender"))));
    k->addRow("Keyboard style", style);
    auto* win = new QCheckBox("Windows keyboard: Ctrl works like ⌘ (Ctrl+Z, Ctrl+S, Ctrl+C, Ctrl+Y redo)");
    win->setChecked(s.value("prefs/windowsKeys", true).toBool());
    k->addRow("Keyboard", win);
    connect(style, &QComboBox::activated, this, [style] { QSettings().setValue("prefs/keyboard", style->currentData()); });
    connect(win, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("prefs/windowsKeys", on); });
    k->addRow(kn);
    for (QAction* act : prefs::editableActions(parent->window())) {
      const QString n = prefs::actionName(act);
      auto* row = new QWidget;
      auto* h = new QHBoxLayout(row);
      h->setContentsMargins(0, 0, 0, 0);
      auto* e = new QKeySequenceEdit(act->shortcut());
      e->setProperty("def", act->property("defaultKey"));
      e->setMaximumSequenceLength(1);
      e->setClearButtonEnabled(true);
      auto* reset = new QToolButton;
      reset->setText("↺");
      reset->setToolTip("Back to " + (act->property("defaultKey").toString().isEmpty() ? QString("none") : QKeySequence::fromString(act->property("defaultKey").toString(), QKeySequence::PortableText).toString(QKeySequence::NativeText)));
      connect(reset, &QToolButton::clicked, e, [e, act] { e->setKeySequence(QKeySequence::fromString(act->property("defaultKey").toString(), QKeySequence::PortableText)); });
      h->addWidget(e, 1);
      h->addWidget(reset);
      auto* lab = new QLabel(n);
      lab->setWordWrap(true);
      k->addRow(lab, row);
      keyEdits.push_back({n, e});
    }
    auto mark = [keyEdits] {  // clashes in red
      std::map<QString, int> count;
      for (auto& [n, e] : keyEdits) if (!e->keySequence().isEmpty()) count[e->keySequence().toString()]++;
      for (auto& [n, e] : keyEdits) e->setStyleSheet(!e->keySequence().isEmpty() && count[e->keySequence().toString()] > 1 ? "color:#ff7a6a" : "");
    };
    for (auto& [n, e] : keyEdits) connect(e, &QKeySequenceEdit::keySequenceChanged, this, mark);
    mark();
  }
  for (int i = 0; i < tabs->count(); i++) if (tabs->tabText(i) == openTab) tabs->setCurrentIndex(i);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  v->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
    QSettings s;
    s.setValue("prefs/autosaveMinutes", autosave->value());
    s.setValue("prefs/defaultRegion", region->currentData());
    s.setValue("prefs/defaultMetal", metal->currentData());
    if (!projPath->text().trimmed().isEmpty()) s.setValue("prefs/projectsFolder", projPath->text().trimmed());
    s.setValue("display/gemsWireOverlay", wire->isChecked());
    s.setValue("prefs/startFolded", folded->isChecked());
    s.setValue("nav/orbitSpeed", orbitSpeed->currentData());
    s.setValue("nav/autoPerspective", autoPersp->isChecked());
    s.setValue("nav/momentum", momentum->isChecked());
    s.setValue("nav/invertX", invertX->isChecked());
    s.setValue("nav/invertY", invertY->isChecked());
    s.setValue("nav/zoomToMouse", zoomCursor->isChecked());
    s.setValue("prefs/appearance", look->currentData());
    s.setValue("prefs/uiScale", uiScale->currentData());
    s.setValue("prefs/currency", cur->text().trimmed().isEmpty() ? QString("₹") : cur->text().trimmed());
    for (auto& [k, b] : metalPrices) s.setValue("prefs/price/metal/" + QString::fromStdString(k), b->value());
    for (auto& [k, b] : stonePrices) s.setValue("prefs/price/stone/" + QString::fromStdString(k), b->value());
    std::map<QString, int> count;
    for (auto& [n, e] : keyEdits) if (!e->keySequence().isEmpty()) count[e->keySequence().toString()]++;
    for (auto& [n, e] : keyEdits)
      if (e->keySequence().isEmpty() || count[e->keySequence().toString()] == 1) {
        const QString k = e->keySequence().toString(QKeySequence::PortableText);
        if (k == e->property("def").toString()) s.remove("keys/" + n); else s.setValue("keys/" + n, k);  // only real changes are kept
      }
    s.sync();
    prefs::applyTheme();
    emit applied();
    accept();
  });
}
