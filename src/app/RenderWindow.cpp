#include "RenderWindow.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QVBoxLayout>
#include <cmath>

#include "LiveRender.h"
#include "core/data.h"

using facet::V3;

RenderWindow::RenderWindow(std::function<std::tuple<facet::V3, facet::V3, double, double>()> camera, std::function<const facet::Result*()> result, QWidget* parent)
    : QDialog(parent), camera_(std::move(camera)), result_(std::move(result)) {
  setWindowTitle("Render Output");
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
  side->setFixedWidth(290);
  auto* v = new QVBoxLayout(side);
  v->setContentsMargins(16, 16, 16, 16);
  v->setSpacing(10);
  auto* title = new QLabel("Render Output");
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
  // materials: the picture can show the piece in another alloy or stone without changing the design
  metal_ = new QComboBox;
  metal_->setObjectName("renderMetal");
  metal_->addItem("As designed", QString());
  for (auto& [k, m] : facet::metals()) if (k != "wax") metal_->addItem(QString::fromStdString(m.label), QString::fromStdString(k));
  metal_->setCurrentIndex(std::max(0, metal_->findData(st.value("render/metal", QString()))));
  form->addRow("Metal", metal_);
  finish_ = new QComboBox;
  finish_->setObjectName("renderFinish");
  finish_->addItem("Polished", 0.035);
  finish_->addItem("Satin", 0.2);
  finish_->addItem("Brushed", 0.36);
  finish_->setCurrentIndex(st.value("render/finish", 0).toInt());
  form->addRow("Finish", finish_);
  stone_ = new QComboBox;
  stone_->setObjectName("renderStone");
  stone_->addItem("As designed", QString());
  for (auto& [k, s] : facet::stones()) stone_->addItem(QString::fromStdString(s.label), QString::fromStdString(k));
  stone_->setCurrentIndex(std::max(0, stone_->findData(st.value("render/stone", QString()))));
  form->addRow("Stones", stone_);
  size_ = new QComboBox;
  size_->setObjectName("renderSize");
  for (auto [label, w, hh] : std::vector<std::tuple<const char*, int, int>>{{"1080 × 1080 (Instagram)", 1080, 1080}, {"1600 × 1200", 1600, 1200},
                                                                            {"1920 × 1080 (HD)", 1920, 1080}, {"2000 × 2000 (web shop)", 2000, 2000},
                                                                            {"3000 × 3000 (print)", 3000, 3000}, {"800 × 800 (quick)", 800, 800}})
    size_->addItem(label, QSize(w, hh));
  size_->setCurrentIndex(st.value("render/size", 0).toInt());
  form->addRow("Size", size_);
  quality_ = new QComboBox;
  quality_->setObjectName("renderQuality");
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
  batchBtn_ = new QPushButton("Batch: 4 views…");
  batchBtn_->setToolTip("Front, top, right and perspective, one PNG each, at this size and quality");
  turnBtn_ = new QPushButton("Turntable…");
  turnBtn_->setToolTip("A full turn as a numbered PNG sequence (drop it in any video editor)");
  v->addWidget(renderBtn_);
  v->addWidget(stopBtn_);
  v->addWidget(saveBtn_);
  auto* more = new QHBoxLayout;
  more->addWidget(batchBtn_);
  more->addWidget(turnBtn_);
  v->addLayout(more);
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
    s.setValue("render/metal", metal_->currentData());
    s.setValue("render/finish", finish_->currentIndex());
    s.setValue("render/stone", stone_->currentData());
  };
  for (QComboBox* c : {studio_, size_, quality_, metal_, finish_, stone_}) connect(c, &QComboBox::activated, this, remember);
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
  connect(batchBtn_, &QPushButton::clicked, this, &RenderWindow::askBatch);
  connect(turnBtn_, &QPushButton::clicked, this, &RenderWindow::askTurntable);
}

static QString pickFolder(QWidget* parent) {
  const QString dir = QFileDialog::getExistingDirectory(parent, "Folder for the pictures", QSettings().value("render/folder", QDir::homePath() + "/Pictures").toString());
  if (!dir.isEmpty()) QSettings().setValue("render/folder", dir);
  return dir;
}

void RenderWindow::askBatch() {
  const QString dir = pickFolder(this);
  if (!dir.isEmpty()) batch(dir, "render-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmm"));
}

void RenderWindow::askTurntable() {
  bool ok = false;
  const int frames = QInputDialog::getInt(this, "Turntable", "Frames for one full turn (36 = every 10°; at 30 fps, 120 = 4 seconds):", 36, 8, 720, 12, &ok);
  if (!ok) return;
  const QString dir = pickFolder(this);
  if (!dir.isEmpty()) turntable(dir, "render-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmm"), frames);
}

RenderWindow::~RenderWindow() { stop(); }

void RenderWindow::setLook(const QString& metal, const QString& finish, const QString& stone) {
  metal_->setCurrentIndex(std::max(0, metal_->findData(metal)));
  finish_->setCurrentIndex(std::max(0, finish_->findText(finish)));
  stone_->setCurrentIndex(std::max(0, stone_->findData(stone)));
}

facet::render::Look RenderWindow::look() const {
  const double rough = QSettings().value("render/roughness", -1).toDouble();  // the Render workspace's slider wins over the finish preset
  return {metal_->currentData().toString().toStdString(), stone_->currentData().toString().toStdString(), float(rough >= 0 ? rough : finish_->currentData().toDouble())};
}

void RenderWindow::reloadSettings() {
  QSettings st;
  studio_->setCurrentIndex(st.value("render/studio", 0).toInt());
  metal_->setCurrentIndex(std::max(0, metal_->findData(st.value("render/metal", QString()))));
  finish_->setCurrentIndex(st.value("render/finish", 0).toInt());
  stone_->setCurrentIndex(std::max(0, stone_->findData(st.value("render/stone", QString()))));
  quality_->setCurrentIndex(std::max(0, quality_->findData(st.value("render/samples", quality_->currentData()))));
  exposure_->setValue(st.value("render/exposure", 0).toInt());
  const QSize sz(st.value("render/width", 1080).toInt(), st.value("render/height", 1080).toInt());
  int at = size_->findData(sz);
  if (at < 0) { size_->addItem(QString("%1 × %2").arg(sz.width()).arg(sz.height()), sz); at = size_->count() - 1; }
  size_->setCurrentIndex(at);
}

facet::render::Settings RenderWindow::settings() const {
  facet::render::Settings s;
  const QSize sz = size_->currentData().toSize();
  s.width = sz.width();
  s.height = sz.height();
  s.samples = quality_->currentData().toInt();
  s.studio = studio_->currentData().toInt() == 1 ? facet::render::Studio::Black : studio_->currentData().toInt() == 2 ? facet::render::Studio::Warm : facet::render::Studio::White;
  auto [eye, target, viewAspect, fov] = camera_();
  s.fovY = fov;
  s.exposure = exposureTenths_ / 10.0;
  s.maxDepth = QSettings().value("render/bounces", 24).toInt();
  s.eye = eye;
  s.target = target;
  // keep everything the view shows: a narrower picture than the view widens the lens instead of cropping the sides
  const double aspect = double(s.width) / s.height;
  if (viewAspect > aspect) s.fovY = 2 * std::atan(std::tan(s.fovY * 3.14159265358979 / 360) * viewAspect / aspect) * 180 / 3.14159265358979;
  return s;
}

void RenderWindow::start() {
  run({Job{settings(), QString(), QString()}});
}

// the camera distance and centre that frame the whole piece, for views the user didn't set up
static bool framing(const facet::Result& r, V3& centre, double& dist, double fovY) {
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  auto grow = [&](V3 p) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; };
  for (size_t i = 0; i + 2 < r.metalUnion.pos.size(); i += 3) grow({r.metalUnion.pos[i], r.metalUnion.pos[i + 1], r.metalUnion.pos[i + 2]});
  for (auto& p : r.parts)
    if (p.role == facet::Part::Gem)
      for (auto& f : p.frames) for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) grow(f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}));
  if (lo.x > hi.x) return false;
  centre = (lo + hi) * 0.5;
  dist = std::max(1.0, facet::len(hi - lo) / 2) / std::sin(fovY * 3.14159265358979 / 360) * 1.08;
  return true;
}

bool RenderWindow::batch(const QString& folder, const QString& name) {
  const facet::Result* r = result_();
  facet::render::Settings base = settings();
  V3 c;
  double d = 0;
  if (!r || !framing(*r, c, d, base.fovY)) { status_->setText("Nothing to render yet: add some metal or stones."); return false; }
  std::vector<Job> jobs;
  const double rad = 3.14159265358979 / 180;
  // the Viewport's own directions: front from −Y, right from +X, top from +Z (a hair off so "up" stays defined), perspective 60° round, 22° up
  const std::vector<std::pair<QString, V3>> views{{"perspective", V3{std::cos(22 * rad) * std::cos(-60 * rad), std::cos(22 * rad) * std::sin(-60 * rad), std::sin(22 * rad)}},
                                                  {"front", V3{0, -1, 0}}, {"right", V3{1, 0, 0}}, {"top", facet::norm(V3{0, -0.002, 1})}};
  for (auto& [label, dir] : views) {
    Job j{base, QDir(folder).filePath(name + "-" + label + ".png"), label.at(0).toUpper() + label.mid(1) + " view"};
    j.s.target = c;
    j.s.eye = c + dir * d;
    jobs.push_back(j);
  }
  return run(jobs);
}

bool RenderWindow::turntable(const QString& folder, const QString& name, int frames) {
  const facet::Result* r = result_();
  facet::render::Settings base = settings();
  V3 c;
  double d = 0;
  if (!r || frames < 1 || !framing(*r, c, d, base.fovY)) { status_->setText("Nothing to render yet: add some metal or stones."); return false; }
  // the view's height above the piece is kept; the camera goes once round the vertical axis
  const V3 from = facet::norm(base.eye - base.target);
  const double elev = std::asin(std::clamp(from.z, -0.95, 0.95)), az0 = std::atan2(from.y, from.x);
  std::vector<Job> jobs;
  for (int i = 0; i < frames; i++) {
    const double az = az0 + 2 * 3.14159265358979 * i / frames;
    Job j{base, QDir(folder).filePath(QString("%1-turntable-%2.png").arg(name).arg(i, 3, 10, QChar('0'))), QString("Frame %1 of %2").arg(i + 1).arg(frames)};
    j.s.target = c;
    j.s.eye = c + V3{std::cos(elev) * std::cos(az), std::cos(elev) * std::sin(az), std::sin(elev)} * d;
    jobs.push_back(j);
  }
  return run(jobs);
}

bool RenderWindow::run(std::vector<Job> jobs) {
  stop();
  const facet::Result* r = result_();
  if (!r || jobs.empty()) return false;
  auto scene = facet::render::buildScene(*r, false, look());
  if (facet::render::triangleCount(*scene) == 0) { status_->setText("Nothing to render yet: add some metal or stones."); return false; }
  cancel_ = false;
  running_ = true;
  done_ = 0;
  written_ = 0;
  for (QPushButton* b : {renderBtn_, batchBtn_, turnBtn_}) b->setEnabled(false);
  stopBtn_->setEnabled(true);
  status_->setText(QString("Rendering %1 triangles…").arg(facet::render::triangleCount(*scene)));
  const bool clean = QSettings().value("render/denoise", true).toBool();
  worker_ = std::thread([this, scene, jobs, clean] {
    QElapsedTimer t;
    t.start();
    for (size_t k = 0; k < jobs.size() && !cancel_; k++) {
      const Job& job = jobs[k];
      std::vector<float> acc;
      std::vector<uint8_t> rgb;
      QImage img;
      for (int pass = 0; pass < job.s.samples && !cancel_; pass++) {
        if (!facet::render::tracePass(*scene, job.s, pass, acc, cancel_)) break;
        // a batch shows its picture every few passes only: drawing the preview is not free
        if (!job.file.isEmpty() && pass + 1 < job.s.samples && pass % 16 != 15) continue;
        facet::render::Settings tm = job.s;
        tm.exposure = exposureTenths_ / 10.0;  // read live: the slider changes brightness while it renders
        facet::render::toneMap(acc, pass + 1, tm, rgb);
        img = QImage(rgb.data(), job.s.width, job.s.height, job.s.width * 3, QImage::Format_RGB888).copy();
        if (clean) denoise(img, std::clamp(1.0 - std::log2(pass + 1.0) / 10, 0.15, 1.0));
        const qint64 ms = t.elapsed();
        QMetaObject::invokeMethod(this, [this, img, pass, job, ms, k, n = jobs.size()] {
          image_ = img;
          done_ = pass + 1;
          showImage();
          saveBtn_->setEnabled(job.file.isEmpty());
          if (!running_) return;  // stopped: this pass arrived late, keep the "Stopped" line
          const QString where = n > 1 ? QString("%1 (%2 of %3) · ").arg(job.label).arg(k + 1).arg(n) : QString();
          const double left = done_ ? ms / 1000.0 / done_ * (job.s.samples - done_) : 0;
          status_->setText(where + QString("Pass %1 of %2 · %3 s%4").arg(done_).arg(job.s.samples).arg(ms / 1000.0, 0, 'f', 1)
                                     .arg(n == 1 && done_ < job.s.samples ? QString(" · about %1 s left").arg(left, 0, 'f', 0) : QString()));
        }, Qt::QueuedConnection);
      }
      if (!job.file.isEmpty() && !cancel_ && !img.isNull()) {
        const bool ok = img.save(job.file);
        QMetaObject::invokeMethod(this, [this, ok, f = job.file] {
          if (ok) written_++;
          else status_->setText("Could not write " + f);
        }, Qt::QueuedConnection);
      }
    }
    QMetaObject::invokeMethod(this, [this, n = jobs.size(), folder = QFileInfo(jobs.front().file).absolutePath(), batch = !jobs.front().file.isEmpty()] {
      if (running_ && batch) status_->setText(QString("%1 of %2 pictures written to %3").arg(written_).arg(n).arg(folder));
      running_ = false;
      for (QPushButton* b : {renderBtn_, batchBtn_, turnBtn_}) b->setEnabled(true);
      stopBtn_->setEnabled(false);
      emit finished();
    }, Qt::QueuedConnection);
  });
  return true;
}

void RenderWindow::stop() {
  cancel_ = true;
  if (worker_.joinable()) worker_.join();
  if (running_ && done_) status_->setText(QString("Stopped at pass %1. Save keeps this picture; Render starts again.").arg(done_));
  running_ = false;
  for (QPushButton* b : {renderBtn_, batchBtn_, turnBtn_}) if (b) b->setEnabled(true);
  if (stopBtn_) stopBtn_->setEnabled(false);
}

void RenderWindow::showImage() {
  if (image_.isNull()) return;
  // drawn at the screen's pixel density and marked so: an unmarked Retina pixmap counts double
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
