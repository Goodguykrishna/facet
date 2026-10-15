// Gem library: pick a cut style and a shape visually, set exact sizes and proportions, then create / place / apply.
#pragma once
#include <QWidget>
#include <map>
#include <string>

#include "core/graph.h"

class QListWidget;
class QLabel;
class QComboBox;
class QCheckBox;
class QWidget;
class ScrubField;

class GemLibrary : public QWidget {
  Q_OBJECT
 public:
  explicit GemLibrary(QWidget* parent = nullptr);
  /** Gem params in the shape every gem builder understands (cut, shape, L, W, depth, stone, detail…). */
  std::map<std::string, facet::Value> params() const;
  void load(const std::map<std::string, facet::Value>& p);

 signals:
  void createAtOrigin();
  void placeOnMetal();
  void placeOnCurve();
  void applyToSelected();

 private:
  void refresh();
  void fillShapes();
  void fillStyles();
  std::map<std::string, facet::Value> p_;
  QListWidget *styles_, *shapes_;
  QLabel* title_;
  QComboBox *chart_, *stone_;
  ScrubField *L_, *W_, *depth_, *table_, *crown_, *girdle_, *rows_, *culet_;
  QCheckBox* detail_;
  QWidget* detailBox_;
  QLabel* widthLabel_;
  bool updating_ = false;
};
