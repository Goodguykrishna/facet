// Production Check panel: the limits for the way the piece will be made, and what the last check found.
#pragma once
#include <QWidget>
#include <optional>
#include <vector>

#include "core/analysis.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

class ProductionPanel : public QWidget {
  Q_OBJECT
 public:
  explicit ProductionPanel(QWidget* parent = nullptr);
  /** The limits as set here (kept between sessions). */
  facet::ProductionRules rules() const;
  void setRules(const facet::ProductionRules& r);
  /** Show a finished check. */
  void setReport(const facet::ProductionReport& rep, const facet::ProductionRules& used);
  /** The design changed after the check: keep the list but say it is out of date. */
  void markStale();
  bool hasCurrentReport() const { return report_.has_value() && !stale_; }
  const std::optional<facet::ProductionReport>& report() const { return report_; }
  int rowCount() const;

 signals:
  void checkRequested();
  void rulesChanged();
  /** Places to mark in the viewports (all findings, or the ones of the chosen check). */
  void showPlaces(const std::vector<facet::V3>& fails, const std::vector<facet::V3>& warnings);
  void focusPlace(const facet::V3& at);

 private:
  void fromPreset(int index);
  void edited();
  void save() const;
  void markAll();
  void onItem(QTreeWidgetItem* item);

  QComboBox* process_;
  QDoubleSpinBox *wall_, *prong_, *bead_, *thinArea_, *stoneGap_, *lift_, *shrink_;
  QLabel *summary_, *notChecked_;
  QTreeWidget* list_;
  std::optional<facet::ProductionReport> report_;
  bool stale_ = false, loading_ = false;
};
