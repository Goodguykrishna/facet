#include "RenderStudioPanel.h"

#include "Document.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {
struct Resolution {
  const char* label;
  int width;
  int height;
};
constexpr Resolution kResolutions[] = {{"1920 × 1080 · HD", 1920, 1080}, {"2560 × 1440 · 2K", 2560, 1440},
                                       {"3840 × 2160 · 4K", 3840, 2160}, {"1080 × 1080 · Square", 1080, 1080}};
}  // namespace

RenderStudioPanel::RenderStudioPanel(Document* document, QWidget* parent) : QWidget(parent), document_(document) {
  setObjectName("renderStudioPanel");
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(10, 10, 10, 10);
  root->setSpacing(10);

  auto* intro = new QLabel("Presentation settings are saved with this design.");
  intro->setWordWrap(true);
  intro->setObjectName("renderIntro");
  root->addWidget(intro);

  auto* preview = new QLabel("Preview mode · uses the live Metal viewport. Production ray-tracing will use the same settings.");
  preview->setWordWrap(true);
  preview->setObjectName("renderPreviewNote");
  root->addWidget(preview);

  auto* studio = new QGroupBox("Studio");
  auto* form = new QFormLayout(studio);
  form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
  form->setContentsMargins(8, 8, 8, 8);
  preset_ = new QComboBox;
  preset_->addItems({"White Studio", "Black Studio", "Soft Gradient", "Warm Jewelry", "Cool Catalog"});
  form->addRow("Preset", preset_);
  resolution_ = new QComboBox;
  for (const auto& r : kResolutions) resolution_->addItem(r.label, QSize(r.width, r.height));
  form->addRow("Output", resolution_);
  samples_ = new QSpinBox;
  samples_->setRange(1, 4096);
  samples_->setSingleStep(16);
  samples_->setSuffix(" samples");
  form->addRow("Quality", samples_);
  exposure_ = new QDoubleSpinBox;
  exposure_->setRange(-16.0, 16.0);
  exposure_->setDecimals(2);
  exposure_->setSingleStep(0.25);
  exposure_->setSuffix(" EV");
  form->addRow("Exposure", exposure_);
  auto* denoise = new QCheckBox("Denoise final image");
  denoise_ = denoise;
  form->addRow("", denoise);
  root->addWidget(studio);

  auto* previewButton = new QPushButton("Preview Render…");
  previewButton->setIcon(QIcon::fromTheme("document-save"));
  previewButton->setToolTip("Save a preview using the active Metal viewport and these output dimensions");
  connect(previewButton, &QPushButton::clicked, this, &RenderStudioPanel::previewRequested);
  root->addWidget(previewButton);
  root->addStretch();

  const auto changed = [this] {
    readFromControls();
    document_->setRenderSettings(settings_);
    emit settingsChanged(settings_);
  };
  connect(preset_, &QComboBox::currentTextChanged, this, changed);
  connect(resolution_, &QComboBox::currentIndexChanged, this, changed);
  connect(samples_, &QSpinBox::valueChanged, this, changed);
  connect(exposure_, &QDoubleSpinBox::valueChanged, this, changed);
  connect(denoise, &QCheckBox::toggled, this, changed);
  setSettings(document_->renderSettings());
}

void RenderStudioPanel::setSettings(const RenderSettings& settings) {
  settings_ = RenderSettings::fromJson(settings.toJson());
  writeToControls();
}

void RenderStudioPanel::readFromControls() {
  settings_.preset = preset_->currentText();
  const QSize size = resolution_->currentData().toSize();
  if (size.isValid()) {
    settings_.width = size.width();
    settings_.height = size.height();
  }
  settings_.samples = samples_->value();
  settings_.exposure = exposure_->value();
  settings_.denoise = denoise_->isChecked();
}

void RenderStudioPanel::writeToControls() {
  const QSignalBlocker blockPreset(preset_);
  const QSignalBlocker blockResolution(resolution_);
  const QSignalBlocker blockSamples(samples_);
  const QSignalBlocker blockExposure(exposure_);
  const QSignalBlocker blockDenoise(denoise_);
  const int presetIndex = preset_->findText(settings_.preset);
  preset_->setCurrentIndex(presetIndex >= 0 ? presetIndex : 0);
  int resolutionIndex = -1;
  for (int i = 0; i < resolution_->count(); i++) {
    if (resolution_->itemData(i).toSize() == QSize(settings_.width, settings_.height)) { resolutionIndex = i; break; }
  }
  resolution_->setCurrentIndex(resolutionIndex >= 0 ? resolutionIndex : 0);
  samples_->setValue(settings_.samples);
  exposure_->setValue(settings_.exposure);
  denoise_->setChecked(settings_.denoise);
}
