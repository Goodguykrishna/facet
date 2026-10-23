#include "RenderWindow.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QVBoxLayout>
#include <cmath>

RenderWindow::RenderWindow(std::function<std::tuple<facet::V3, facet::V3, double>()> camera, std::function<const facet::Result*()> result, QWidget* parent)
    : QDialog(parent), camera_(std::move(camera)), result_(std::move(result)) {
  setWindowTitle("Render Studio");
  setObjectName("renderWindow");
  resize(1180, 820);
  auto* h = new QHBoxLayout(this);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(0);
  preview_ = new QLabel("Press Render");
  preview_->setObjectName("renderPreview");
  preview_->setAlignment(Qt::AlignCenter);
  preview_->setMinimumSize(320, 320);
  preview_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);  // the picture never asks for room: the window decides its size
  h->addWidget(preview_, 1);
  auto* side = new QWidget;
  side->setObjectName("renderSide");
  side->setFixedWidth(270);
  auto* v = new QVBoxLayout(side);
  v->setContentsMargins(16, 16, 16, 16);
  v->setSpacing(10);
  auto* title = new QLabel("Render Studio");
  title->setObjectName("panelTitle");
  v->addWidget(title);
  auto* form = new QFormLayout;
  form->setLabelAlignment(Qt::AlignRight);
  form->setVerticalSpacing(10);
  QSettings st;
  studio_ = new QComboBox;
  studio_->addItem("White studio", 0);
  studio_->addItem("Black studio", 1);
  studio_->addItem("Warm studio", 2);
  studio_->setCurrentIndex(st.value("render/studio", 0).toInt());
  form->addRow("Backdrop", studio_);
  size_ = new QComboBox;
  for (auto [label, w, hh] : std::vector<std::tuple<const char*, int, int>>{{"1080 × 1080 (Instagram)", 1080, 1080}, {"1600 × 1200", 1600, 1200},
                                                                            {"1920 × 1080 (HD)", 1920, 1080}, {"2000 × 2000 (web shop)", 2000, 2000},
                                                                            {"3000 × 3000 (print)", 3000, 3000}, {"800 × 800 (quick)", 800, 800}})
    size_->addItem(label, QSize(w, hh));
  size_->setCurrentIndex(st.value("render/size", 0).toInt());
  form->addRow("Size", size_);
  quality_ = new QComboBox;
  quality_->addItem("Draft  (64 passes)", 64);
  quality_->addItem("Good  (256 passes)", 256);
  quality_->addItem("Best  (1024 passes)", 1024);
  quality_->setCurrentIndex(st.value("render/quality", 1).toInt());
  form->addRow("Quality", quality_);
  exposure_ = new QSlider(Qt::Horizontal);
  exposure_->setRange(-20, 20);
  exposure_->setValue(st.value("render/exposure", 0).toInt());
  exposure_->setToolTip("Brightness in stops (applies live)");
  form->addRow("Exposure", exposure_);
  v->addLayout(form);
  renderBtn_ = new QPushButton("Render   F12");
  renderBtn_->setObjectName("bigBtn");
  stopBtn_ = new QPushButton("Stop");
  saveBtn_ = new QPushButton("Save PNG…");
  v->addWidget(renderBtn_);
  v->addWidget(stopBtn_);
  v->addWidget(saveBtn_);
  status_ = new QLabel("Renders the design from the current view's angle.");
  status_->setObjectName("hint");
  status_->setWordWrap(true);
  v->addWidget(status_);
  v->addStretch();
  h->addWidget(side);
  stopBtn_->setEnabled(false);
  saveBtn_->setEnabled(false);
  auto remember = [this] {
    QSettings s;
    s.setValue("render/studio", studio_->currentIndex());
    s.setValue("render/size", size_->currentIndex());
    s.setValue("render/quality", quality_->currentIndex());
    s.setValue("render/exposure", exposure_->value());
  };
  connect(studio_, &QComboBox::activated, this, remember);
  connect(size_, &QComboBox::activated, this, remember);
  connect(quality_, &QComboBox::activated, this, remember);
  connect(exposure_, &QSlider::valueChanged, this, remember);
  exposureTenths_ = exposure_->value();
  connect(exposure_, &QSlider::valueChanged, this, [this](int v) { exposureTenths_ = v; });
  connect(renderBtn_, &QPushButton::clicked, this, &RenderWindow::start);
  connect(stopBtn_, &QPushButton::clicked, this, &RenderWindow::stop);
  connect(saveBtn_, &QPushButton::clicked, this, [this] {
    if (image_.isNull()) return;
    const QString f = QFileDialog::getSaveFileName(this, "Save render", "render-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmm") + ".png", "PNG image (*.png)");
    if (f.isEmpty()) return;
    if (!image_.save(f)) QMessageBox::warning(this, "Facet", "Could not save " + f);
    else status_->setText("Saved " + f);
  });
}

RenderWindow::~RenderWindow() { stop(); }

void RenderWindow::start() {
  stop();
  const facet::Result* r = result_();
  if (!r) return;
  auto scene = facet::render::buildScene(*r);
  if (facet::render::triangleCount(*scene) == 0) { status_->setText("Nothing to render yet: add some metal or stones."); return; }
  facet::render::Settings s;
  const QSize sz = size_->currentData().toSize();
  s.width = sz.width();
  s.height = sz.height();
  s.samples = quality_->currentData().toInt();
  s.studio = studio_->currentData().toInt() == 1 ? facet::render::Studio::Black : studio_->currentData().toInt() == 2 ? facet::render::Studio::Warm : facet::render::Studio::White;
  auto [eye, target, viewAspect] = camera_();
  s.eye = eye;
  s.target = target;
  // keep everything the view shows: a narrower picture than the view widens the lens instead of cropping the sides
  const double aspect = double(s.width) / s.height;
  if (viewAspect > aspect) s.fovY = 2 * std::atan(std::tan(s.fovY * 3.14159265358979 / 360) * viewAspect / aspect) * 180 / 3.14159265358979;
  cancel_ = false;
  running_ = true;
  done_ = 0;
  renderBtn_->setEnabled(false);
  stopBtn_->setEnabled(true);
  status_->setText(QString("Rendering %1 triangles…").arg(facet::render::triangleCount(*scene)));
  worker_ = std::thread([this, scene, s] {
    std::vector<float> acc;
    std::vector<uint8_t> rgb;
    QElapsedTimer t;
    t.start();
    for (int pass = 0; pass < s.samples && !cancel_; pass++) {
      if (!facet::render::tracePass(*scene, s, pass, acc, cancel_)) break;
      facet::render::Settings tm = s;
      tm.exposure = exposureTenths_ / 10.0;  // read live: the slider changes brightness while it renders
      facet::render::toneMap(acc, pass + 1, tm, rgb);
      QImage img = QImage(rgb.data(), s.width, s.height, s.width * 3, QImage::Format_RGB888).copy();
      const qint64 ms = t.elapsed();
      QMetaObject::invokeMethod(this, [this, img, pass, s, ms] {
        image_ = img;
        done_ = pass + 1;
        showImage();
        saveBtn_->setEnabled(true);
        if (!running_) return;  // stopped: this pass arrived late, keep the "Stopped" line
        const double left = done_ ? ms / 1000.0 / done_ * (s.samples - done_) : 0;
        status_->setText(QString("Pass %1 of %2 · %3 s%4").arg(done_).arg(s.samples).arg(ms / 1000.0, 0, 'f', 1)
                             .arg(done_ < s.samples ? QString(" · about %1 s left").arg(left, 0, 'f', 0) : QString(" · done")));
      }, Qt::QueuedConnection);
    }
    QMetaObject::invokeMethod(this, [this] {
      running_ = false;
      renderBtn_->setEnabled(true);
      stopBtn_->setEnabled(false);
      emit finished();
    }, Qt::QueuedConnection);
  });
}

void RenderWindow::stop() {
  cancel_ = true;
  if (worker_.joinable()) worker_.join();
  if (running_ && done_) status_->setText(QString("Stopped at pass %1. Save keeps this picture; Render starts again.").arg(done_));
  running_ = false;
  if (renderBtn_) renderBtn_->setEnabled(true);
  if (stopBtn_) stopBtn_->setEnabled(false);
}

void RenderWindow::showImage() {
  if (image_.isNull()) return;
  // drawn at the screen's pixel density and marked so: an unmarked Retina pixmap counts double and grew the window each pass
  const qreal dpr = devicePixelRatioF();
  QPixmap pm = QPixmap::fromImage(image_).scaled(preview_->size() * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  pm.setDevicePixelRatio(dpr);
  preview_->setPixmap(pm);
}

void RenderWindow::resizeEvent(QResizeEvent* e) {
  QDialog::resizeEvent(e);
  showImage();
}

void RenderWindow::closeEvent(QCloseEvent* e) {
  stop();
  QDialog::closeEvent(e);
}
