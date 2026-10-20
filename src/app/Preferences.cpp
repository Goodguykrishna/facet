#include "Preferences.h"

#include <QCheckBox>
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
static QSettings& st() { static QSettings s; return s; }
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
QString money(double v) {
  if (v <= 0) return {};
  return currency() + " " + QLocale(QLocale::English).toString(v, 'f', v >= 100 ? 0 : 2);
}
}  // namespace prefs

PreferencesDialog::PreferencesDialog(QWidget* parent) : QDialog(parent) {
  setWindowTitle("Settings");
  setObjectName("prefsDialog");
  resize(560, 620);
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
  // Display
  QFormLayout* d = page("Display");
  auto* wire = new QCheckBox("Show stones as wireframe (see-through), like MatrixGold");
  wire->setChecked(s.value("display/gemWire", true).toBool());
  d->addRow("Gems", wire);
  auto* folded = new QCheckBox("Start with the command row folded (more room for the view)");
  folded->setChecked(prefs::startFolded());
  d->addRow("Command row", folded);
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
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  v->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, this, [=, this] {
    QSettings s;
    s.setValue("prefs/autosaveMinutes", autosave->value());
    s.setValue("prefs/defaultRegion", region->currentData());
    s.setValue("prefs/defaultMetal", metal->currentData());
    s.setValue("display/gemWire", wire->isChecked());
    s.setValue("prefs/startFolded", folded->isChecked());
    s.setValue("prefs/currency", cur->text().trimmed().isEmpty() ? QString("₹") : cur->text().trimmed());
    for (auto& [k, b] : metalPrices) s.setValue("prefs/price/metal/" + QString::fromStdString(k), b->value());
    for (auto& [k, b] : stonePrices) s.setValue("prefs/price/stone/" + QString::fromStdString(k), b->value());
    s.sync();
    emit applied();
    accept();
  });
}
