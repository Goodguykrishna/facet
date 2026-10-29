#include "ProductionPanel.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cmath>

using namespace facet;

static QString qs(const std::string& s) { return QString::fromStdString(s); }

namespace {
constexpr int kPlace = Qt::UserRole, kCheck = Qt::UserRole + 1;
bool same(double a, double b) { return std::fabs(a - b) < 1e-9; }
bool sameLimits(const ProductionRules& a, const ProductionRules& b) {
  return same(a.minWall, b.minWall) && same(a.minProng, b.minProng) && same(a.minBead, b.minBead) && same(a.minThinArea, b.minThinArea) &&
         same(a.minStoneGap, b.minStoneGap) && same(a.maxStoneLift, b.maxStoneLift);
}
}  // namespace

ProductionPanel::ProductionPanel(QWidget* parent) : QWidget(parent) {
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(6, 6, 6, 6);
  auto* form = new QFormLayout;
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  form->setRowWrapPolicy(QFormLayout::WrapLongRows);  // a narrow panel puts the box under its label instead of cutting it off
  process_ = new QComboBox;
  for (auto& p : productionPresets()) process_->addItem(qs(p.process));
  process_->addItem("Custom");
  process_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  process_->setMinimumContentsLength(10);
  process_->setToolTip("How the piece will be made. Each process starts from common bench limits; change any of them to match your caster or printer.");
  form->addRow("Process", process_);
  auto spin = [&](const QString& label, double lo, double hi, double step, int decimals, const QString& suffix, const QString& tip) {
    auto* s = new QDoubleSpinBox;
    s->setRange(lo, hi);
    s->setSingleStep(step);
    s->setDecimals(decimals);
    s->setSuffix(suffix);
    s->setToolTip(tip);
    s->setAccelerated(true);
    form->addRow(label, s);
    connect(s, &QDoubleSpinBox::valueChanged, this, &ProductionPanel::edited);
    return s;
  };
  wall_ = spin("Minimum wall", 0.1, 5, 0.05, 2, " mm", "Walls thinner than this over a real area fail.");
  thinArea_ = spin("Thin wall from", 0.01, 10, 0.05, 2, " mm²",
                   "A thin patch at least this large is a thin wall (fails). Smaller thin places are edges and tips: prong notches, seat rims, bezel lips (warning).");
  prong_ = spin("Minimum prong Ø", 0.2, 5, 0.05, 2, " mm", "Prong diameter in heads, prong placers, halos and prongs on surface.");
  bead_ = spin("Minimum bead Ø", 0.1, 3, 0.05, 2, " mm", "Pavé bead diameter.");
  stoneGap_ = spin("Space between stones", 0, 2, 0.02, 2, " mm", "Neighbouring stones closer than this are tight to set and polish (warning).");
  lift_ = spin("Stone off the metal", 0, 2, 0.05, 2, " mm", "A stone further than this from all metal is not held (fails).");
  shrink_ = spin("Casting shrinkage", 0, 5, 0.1, 1, " %",
                 "STL for Printing is scaled up by this much so the cast comes out at size. Leave at 0 if your caster compensates.");
  v->addLayout(form);
  auto* caveat = new QLabel("Starting points from common bench practice, not certified values: confirm them with your caster or printer.");
  caveat->setWordWrap(true);
  caveat->setObjectName("hint");
  v->addWidget(caveat);
  auto* run = new QPushButton("Check Design");
  run->setToolTip("Walls, prongs, beads and stones of the design as it is now, against these limits");
  connect(run, &QPushButton::clicked, this, &ProductionPanel::checkRequested);
  v->addWidget(run);
  summary_ = new QLabel("Not checked yet.");
  summary_->setWordWrap(true);
  summary_->setTextFormat(Qt::RichText);
  v->addWidget(summary_);
  list_ = new QTreeWidget;
  list_->setColumnCount(2);
  list_->setHeaderLabels({"Check", "Result"});
  list_->header()->setStretchLastSection(true);
  list_->setRootIsDecorated(true);
  list_->setWordWrap(true);
  list_->setUniformRowHeights(false);
  list_->setToolTip("Click a finding to mark its places in the views; click a place to go to it");
  connect(list_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it) { onItem(it); });
  v->addWidget(list_, 1);
  notChecked_ = new QLabel;
  notChecked_->setWordWrap(true);
  notChecked_->setTextFormat(Qt::RichText);
  v->addWidget(notChecked_);

  connect(process_, &QComboBox::activated, this, &ProductionPanel::fromPreset);
  // last limits used, else the first preset
  QSettings st;
  ProductionRules r = productionPresets().front();
  st.beginGroup("production");
  r.process = st.value("process", qs(r.process)).toString().toStdString();
  r.minWall = st.value("minWall", r.minWall).toDouble();
  r.minThinArea = st.value("minThinArea", r.minThinArea).toDouble();
  r.minProng = st.value("minProng", r.minProng).toDouble();
  r.minBead = st.value("minBead", r.minBead).toDouble();
  r.minStoneGap = st.value("minStoneGap", r.minStoneGap).toDouble();
  r.maxStoneLift = st.value("maxStoneLift", r.maxStoneLift).toDouble();
  r.shrinkage = st.value("shrinkage", r.shrinkage).toDouble();
  st.endGroup();
  setRules(r);
}

ProductionRules ProductionPanel::rules() const {
  ProductionRules r;
  r.process = process_->currentText().toStdString();
  r.minWall = wall_->value();
  r.minThinArea = thinArea_->value();
  r.minProng = prong_->value();
  r.minBead = bead_->value();
  r.minStoneGap = stoneGap_->value();
  r.maxStoneLift = lift_->value();
  r.shrinkage = shrink_->value();
  return r;
}

void ProductionPanel::setRules(const ProductionRules& r) {
  loading_ = true;
  const int i = process_->findText(qs(r.process));
  process_->setCurrentIndex(i >= 0 ? i : process_->count() - 1);
  wall_->setValue(r.minWall);
  thinArea_->setValue(r.minThinArea);
  prong_->setValue(r.minProng);
  bead_->setValue(r.minBead);
  stoneGap_->setValue(r.minStoneGap);
  lift_->setValue(r.maxStoneLift);
  shrink_->setValue(r.shrinkage);
  loading_ = false;
  edited();
}

void ProductionPanel::fromPreset(int index) {
  const auto presets = productionPresets();
  if (index < 0 || index >= int(presets.size())) return;  // Custom: keep the values
  ProductionRules r = presets[size_t(index)];
  r.shrinkage = shrink_->value();  // shrinkage belongs to the caster, not the alloy
  setRules(r);
}

void ProductionPanel::edited() {
  if (loading_) return;
  // name the preset these limits match, or Custom
  const auto presets = productionPresets();
  const ProductionRules now = rules();
  int match = -1;
  for (int i = 0; i < int(presets.size()); i++)
    if (sameLimits(presets[size_t(i)], now)) { match = i; break; }
  if (match < 0) {
    const int cur = process_->currentIndex();
    if (cur >= 0 && cur < int(presets.size())) process_->setCurrentIndex(process_->count() - 1);
  } else process_->setCurrentIndex(match);
  save();
  if (report_) markStale();
  emit rulesChanged();
}

void ProductionPanel::save() const {
  const ProductionRules r = rules();
  QSettings st;
  st.beginGroup("production");
  st.setValue("process", qs(r.process));
  st.setValue("minWall", r.minWall);
  st.setValue("minThinArea", r.minThinArea);
  st.setValue("minProng", r.minProng);
  st.setValue("minBead", r.minBead);
  st.setValue("minStoneGap", r.minStoneGap);
  st.setValue("maxStoneLift", r.maxStoneLift);
  st.setValue("shrinkage", r.shrinkage);
  st.endGroup();
}

int ProductionPanel::rowCount() const { return list_->topLevelItemCount(); }

void ProductionPanel::setReport(const ProductionReport& rep, const ProductionRules& used) {
  report_ = rep;
  stale_ = false;
  list_->clear();
  static const char* glyph[3] = {"✓", "⚠", "✗"};
  static const QColor col[3] = {QColor(90, 180, 100), QColor(220, 160, 40), QColor(225, 80, 65)};
  for (size_t c = 0; c < rep.checks.size(); c++) {
    const Check& ch = rep.checks[c];
    auto* it = new QTreeWidgetItem(list_, {QString("%1  %2").arg(glyph[ch.level], qs(ch.name)), qs(ch.detail)});
    it->setForeground(0, col[ch.level]);
    it->setToolTip(1, qs(ch.detail));
    it->setData(0, kCheck, int(c));
    for (size_t k = 0; k < ch.where.size() && k < 50; k++) {
      const V3& p = ch.where[k];
      auto* sub = new QTreeWidgetItem(it, {QString("Place %1").arg(k + 1), QString("at %1, %2, %3 mm").arg(p.x, 0, 'f', 2).arg(p.y, 0, 'f', 2).arg(p.z, 0, 'f', 2)});
      sub->setData(0, kPlace, QVariantList{p.x, p.y, p.z});
    }
  }
  list_->resizeColumnToContents(0);
  const int f = rep.fails(), w = rep.warnings(), ok = int(rep.checks.size()) - f - w;
  summary_->setText(QString("<b>%1</b>: %2%3%4")
                        .arg(qs(used.process).toHtmlEscaped())
                        .arg(f ? QString("<span style='color:#e15041'>%1 failed</span> · ").arg(f) : QString())
                        .arg(w ? QString("<span style='color:#dca028'>%1 to review</span> · ").arg(w) : QString())
                        .arg(QString("%1 passed").arg(ok)) +
                    (f == 0 && w == 0 ? "<br>Everything Facet can check passed. That is not a guarantee the piece will cast or print: see below." : QString()));
  QString nc = "<b>Not checked by Facet</b> (check at the bench):<ul style='margin-left:-20px'>";
  for (auto& n : rep.notChecked) nc += "<li>" + qs(n).toHtmlEscaped() + "</li>";
  notChecked_->setText(nc + "</ul>");
  markAll();
}

void ProductionPanel::markStale() {
  if (!report_ || stale_) return;
  stale_ = true;
  summary_->setText(summary_->text() + "<br><span style='color:#dca028'>The design or the limits changed since this check: check again.</span>");
  emit showPlaces({}, {});
}

void ProductionPanel::markAll() {
  std::vector<V3> fails, warns;
  if (report_ && !stale_)
    for (auto& c : report_->checks) (c.level == Check::Fail ? fails : warns).insert((c.level == Check::Fail ? fails : warns).end(), c.where.begin(), c.where.end());
  emit showPlaces(fails, warns);
}

void ProductionPanel::onItem(QTreeWidgetItem* item) {
  if (!report_ || stale_) return;
  const QVariantList p = item->data(0, kPlace).toList();
  if (p.size() == 3) { emit focusPlace(V3{p[0].toDouble(), p[1].toDouble(), p[2].toDouble()}); return; }
  const int c = item->data(0, kCheck).toInt();
  if (c < 0 || c >= int(report_->checks.size())) return;
  const Check& ch = report_->checks[size_t(c)];
  if (ch.where.empty()) { markAll(); return; }
  if (ch.level == Check::Fail) emit showPlaces(ch.where, {});
  else emit showPlaces({}, ch.where);
}
