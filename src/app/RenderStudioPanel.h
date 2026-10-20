#pragma once

#include <QWidget>

#include "render/RenderSettings.h"

class Document;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

class RenderStudioPanel : public QWidget {
  Q_OBJECT
 public:
  explicit RenderStudioPanel(Document* document, QWidget* parent = nullptr);

  const RenderSettings& settings() const { return settings_; }
  void setSettings(const RenderSettings& settings);

 signals:
  void settingsChanged(const RenderSettings& settings);
  void previewRequested();

 private:
  void readFromControls();
  void writeToControls();

  Document* document_;
  RenderSettings settings_;
  QComboBox* preset_ = nullptr;
  QComboBox* resolution_ = nullptr;
  QSpinBox* samples_ = nullptr;
  QDoubleSpinBox* exposure_ = nullptr;
  QCheckBox* denoise_ = nullptr;
};
