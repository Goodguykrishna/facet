#include "GemLibrary.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include "Icons.h"
#include "ScrubField.h"
#include "core/data.h"
#include "core/gems.h"

using namespace facet;
static QString qs(const std::string& s) { return QString::fromStdString(s); }

static QListWidget* iconGrid(int icon, int cell) {
  auto* l = new QListWidget;
  l->setViewMode(QListView::IconMode);
  l->setIconSize(QSize(icon, icon));
  l->setGridSize(QSize(cell, cell + 18));
  l->setResizeMode(QListView::Adjust);
  l->setMovement(QListView::Static);
  l->setWordWrap(true);
  l->setObjectName("gemLib");
  l->setSelectionMode(QAbstractItemView::SingleSelection);
  return l;
}

GemLibrary::GemLibrary(QWidget* parent) : QWidget(parent) {
  p_ = {{"cut", std::string("brilliant")}, {"shape", std::string("round")}, {"L", 6.5}, {"W", 6.5}, {"depth", 61.5}, {"stone", std::string("diamond")},
        {"detail", false}, {"table", 0.0}, {"crown", 0.0}, {"girdle", 0.0}, {"rows", 0.0}, {"culet", 0.0}};
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(8, 8, 8, 8);
  v->setSpacing(6);

  // what you have chosen and what to do with it come first: no scrolling down to find the buttons
  title_ = new QLabel;
  title_->setObjectName("gemTitle");
  title_->setWordWrap(true);
  v->addWidget(title_);
  auto* btns = new QGridLayout;
  btns->setSpacing(4);
  auto* create = new QPushButton("Add at Centre");
  create->setObjectName("bigBtn");
  auto* place = new QPushButton("Place on Metal…");
  auto* onCurve = new QPushButton("Along a Curve…");
  auto* apply = new QPushButton("Apply to Selected");
  create->setToolTip("A new stone at the centre (double-click a shape does the same): move it with the gumball");
  place->setToolTip("Click on any metal to drop stones there (Enter when done)");
  onCurve->setToolTip("Pick a curve: stones of this kind all along it");
  apply->setToolTip("Change the selected stone to this shape, cut and size");
  btns->addWidget(create, 0, 0, 1, 2);
  btns->addWidget(place, 1, 0);
  btns->addWidget(onCurve, 1, 1);
  btns->addWidget(apply, 2, 0, 1, 2);
  v->addLayout(btns);

  auto* h2 = new QLabel("SHAPE   (double-click to add)");
  h2->setObjectName("section");
  v->addWidget(h2);
  shapes_ = iconGrid(40, 56);
  shapes_->setFixedHeight(74 * 2 + 6);
  v->addWidget(shapes_);

  auto* form = new QFormLayout;
  form->setLabelAlignment(Qt::AlignRight);
  chart_ = new QComboBox;
  form->addRow("Size chart", chart_);
  L_ = new ScrubField(0.3, 40, 0.01, "mm");
  W_ = new ScrubField(0.3, 40, 0.01, "mm");
  depth_ = new ScrubField(15, 120, 0.5, "%");
  form->addRow("Length (Y)", L_);
  widthLabel_ = new QLabel("Width (X)");
  form->addRow(widthLabel_, W_);
  form->addRow("Depth % (Z)", depth_);
  stone_ = new QComboBox;
  for (auto& [k, s] : stones()) stone_->addItem(qs(s.label), qs(k));
  form->addRow("Stone", stone_);
  v->addLayout(form);

  auto* h1 = new QLabel("CUT STYLE");
  h1->setObjectName("section");
  v->addWidget(h1);
  styles_ = iconGrid(36, 54);
  styles_->setFixedHeight(72 * 2 + 6);
  v->addWidget(styles_);

  detail_ = new QCheckBox("Detailed proportions");
  v->addWidget(detail_);
  detailBox_ = new QWidget;
  auto* df = new QFormLayout(detailBox_);
  df->setContentsMargins(0, 0, 0, 0);
  df->setLabelAlignment(Qt::AlignRight);
  table_ = new ScrubField(0, 95, 0.5, "%");
  crown_ = new ScrubField(0, 60, 0.5, "%");
  girdle_ = new ScrubField(0, 15, 0.1, "%");
  rows_ = new ScrubField(0, 32, 1, "");
  culet_ = new ScrubField(0, 20, 0.5, "%");
  df->addRow("Table %", table_);
  df->addRow("Crown height %", crown_);
  df->addRow("Girdle %", girdle_);
  df->addRow("Facet rows / fold", rows_);
  df->addRow("Culet %", culet_);
  v->addWidget(detailBox_);
  v->addStretch();

  connect(create, &QPushButton::clicked, this, &GemLibrary::createAtOrigin);
  connect(place, &QPushButton::clicked, this, &GemLibrary::placeOnMetal);
  connect(onCurve, &QPushButton::clicked, this, &GemLibrary::placeOnCurve);
  connect(apply, &QPushButton::clicked, this, &GemLibrary::applyToSelected);
  connect(styles_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
    std::string c = it->data(Qt::UserRole).toString().toStdString();
    p_["cut"] = c;
    const CutStyle_& cs = cutStyle(c);
    p_["depth"] = c == "brilliant" || c == "step" ? gemShape(std::get<std::string>(p_["shape"])).depth : cs.depth;
    refresh();
  });
  connect(shapes_, &QListWidget::itemDoubleClicked, this, [this] { emit createAtOrigin(); });  // the click above chose it
  connect(shapes_, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
    std::string sh = it->data(Qt::UserRole).toString().toStdString();
    p_["shape"] = sh;
    const GemShape& gs = gemShape(sh);
    auto [L, W] = gs.presets[gs.presets.size() / 2];
    p_["L"] = L;
    p_["W"] = W;
    std::string c = std::get<std::string>(p_["cut"]);
    if (c == "brilliant" || c == "step") { p_["cut"] = gs.step ? std::string("step") : std::string("brilliant"); p_["depth"] = gs.depth; }
    fillStyles();
    refresh();
  });
  connect(chart_, &QComboBox::activated, this, [this](int i) {
    if (i <= 0) return;
    auto lw = chart_->itemData(i).toList();
    p_["L"] = lw[0].toDouble();
    p_["W"] = lw[1].toDouble();
    refresh();
  });
  auto bindNum = [this](ScrubField* f, const char* key) {
    connect(f, &ScrubField::changed, this, [this, key](double v, bool) { if (!updating_) { p_[key] = v; refresh(); } });
  };
  bindNum(L_, "L");
  bindNum(W_, "W");
  bindNum(depth_, "depth");
  bindNum(table_, "table");
  bindNum(crown_, "crown");
  bindNum(girdle_, "girdle");
  bindNum(rows_, "rows");
  bindNum(culet_, "culet");
  connect(stone_, &QComboBox::activated, this, [this](int) { p_["stone"] = stone_->currentData().toString().toStdString(); refresh(); });
  connect(detail_, &QCheckBox::toggled, this, [this](bool on) { p_["detail"] = on; refresh(); });
  fillShapes();
  refresh();
}

// designers pick the outline first, then the cut: shapes show their natural cut, cuts are drawn in the chosen shape
void GemLibrary::fillShapes() {
  shapes_->clear();
  for (auto& [k, gs] : gemShapes()) {
    auto* it = new QListWidgetItem(gemThumb(k, gs.step ? "step" : "brilliant"), qs(gs.label), shapes_);
    it->setData(Qt::UserRole, qs(k));
  }
  fillStyles();
}
void GemLibrary::fillStyles() {
  const std::string shape = std::get<std::string>(p_["shape"]);
  int i = 0;
  for (auto& c : cutStyles()) {  // redraw icons in place; the items themselves stay
    QListWidgetItem* it = i < styles_->count() ? styles_->item(i) : new QListWidgetItem(qs(c.label), styles_);
    it->setIcon(gemThumb(c.key == "briolette" ? "pear" : shape, c.key));
    it->setData(Qt::UserRole, qs(c.key));
    it->setToolTip(qs(c.label));
    i++;
  }
}

std::map<std::string, Value> GemLibrary::params() const { return p_; }
void GemLibrary::load(const std::map<std::string, Value>& p) {
  for (auto& [k, v] : p) if (p_.count(k)) p_[k] = v;
  fillShapes();
  refresh();
}

void GemLibrary::refresh() {
  updating_ = true;
  const std::string cut = std::get<std::string>(p_["cut"]), shape = std::get<std::string>(p_["shape"]);
  for (int i = 0; i < styles_->count(); i++) styles_->item(i)->setSelected(styles_->item(i)->data(Qt::UserRole).toString().toStdString() == cut);
  for (int i = 0; i < shapes_->count(); i++) shapes_->item(i)->setSelected(shapes_->item(i)->data(Qt::UserRole).toString().toStdString() == shape);
  const GemShape& gs = gemShape(shape);
  const bool square = gs.ratio == 1 && shape != "heart" && shape != "trillion" && shape != "triangle";
  GemSpec s;
  s.cut = resolveCut(cut, shape);
  s.shape = shape;
  s.L = std::get<double>(p_["L"]);
  s.W = square || cut == "pearl" ? s.L : std::get<double>(p_["W"]);
  s.depth = std::get<double>(p_["depth"]);
  s.stone = std::get<std::string>(p_["stone"]);
  const bool det = std::get<bool>(p_["detail"]);
  if (det) { s.table = std::get<double>(p_["table"]); s.crown = std::get<double>(p_["crown"]); s.girdle = std::get<double>(p_["girdle"]); s.rows = std::get<double>(p_["rows"]); s.culet = std::get<double>(p_["culet"]); }
  const GemTemplate& t = gemTemplate(s);
  QString angles;
  if (t.crownAngle > 0) angles += QString("crown %1°").arg(t.crownAngle, 0, 'f', 1);
  if (t.pavilionAngle > 0) angles += QString("%1pavilion %2°").arg(angles.isEmpty() ? "" : " · ").arg(t.pavilionAngle, 0, 'f', 1);
  title_->setText(QString("<b>%1</b> · %2<br>%3 × %4 × %5 mm · <b>%6 ct</b>%7")
                      .arg(qs(gs.label).toUpper(), qs(cutStyle(s.cut).label))
                      .arg(s.L, 0, 'f', 2).arg(s.W, 0, 'f', 2).arg(t.crown + t.pav + t.girdle, 0, 'f', 2).arg(t.carat, 0, 'f', 3)
                      .arg(angles.isEmpty() ? QString() : "<br>" + angles));
  QList<QPair<QString, QVariant>> chart{{"Pick a standard size…", QVariant()}};
  for (auto [L, W] : gs.presets) {
    GemSpec q = s;
    q.L = L; q.W = square ? L : W;
    double ct = gemTemplate(q).carat;
    chart.append({L == W || square ? QString("%1 mm  ·  %2 ct").arg(L, 0, 'f', 2).arg(ct, 0, 'f', 3) : QString("%1 × %2 mm  ·  %3 ct").arg(L, 0, 'f', 2).arg(W, 0, 'f', 2).arg(ct, 0, 'f', 3), QVariantList{L, W}});
  }
  syncCombo(chart_, chart);
  L_->setValue(s.L);
  W_->setValue(std::get<double>(p_["W"]));
  W_->setVisible(!square && cut != "pearl");
  widthLabel_->setVisible(!square && cut != "pearl");
  depth_->setValue(s.depth);
  stone_->setCurrentIndex(std::max(0, stone_->findData(qs(s.stone))));
  detail_->setChecked(det);
  detailBox_->setVisible(det);
  const CutStyle_& cs = cutStyle(s.cut);
  auto showDefault = [](ScrubField* f, double v, double def) { f->setValue(v > 0 ? v : def); };
  showDefault(table_, std::get<double>(p_["table"]), cs.table);
  showDefault(crown_, std::get<double>(p_["crown"]), cs.crown);
  showDefault(girdle_, std::get<double>(p_["girdle"]), cs.girdle);
  showDefault(rows_, std::get<double>(p_["rows"]), cs.rows);
  showDefault(culet_, std::get<double>(p_["culet"]), cs.culet);
  updating_ = false;
}
