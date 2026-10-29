// Render Studio window: renders the design from the active view with Facet's jewellery path tracer; the picture
// sharpens pass by pass, Stop keeps what is there, Save writes a PNG. Materials override the design's metal and
// stones for the picture only; Batch renders the four standard views, Turntable a 360° frame sequence.
#pragma once
#include <QDialog>
#include <QImage>
#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <tuple>

#include "render/Tracer.h"

class QLabel;
class QComboBox;
class QPushButton;
class QSlider;

class RenderWindow : public QDialog {
  Q_OBJECT
 public:
  /** camera() gives the active view's eye, target, aspect (w/h) and vertical field of view (degrees) when Render is
      pressed; result() the design to render. */
  RenderWindow(std::function<std::tuple<facet::V3, facet::V3, double, double>()> camera, std::function<const facet::Result*()> result, QWidget* parent = nullptr);
  ~RenderWindow() override;
  void start();
  void stop();
  /** Front, top, right and perspective views into folder/<name>-<view>.png; false if there is nothing to render. */
  bool batch(const QString& folder, const QString& name);
  /** `frames` pictures turning the piece once round its vertical axis into folder/<name>-turntable-000.png … */
  bool turntable(const QString& folder, const QString& name, int frames);
  bool running() const { return running_; }
  int passesDone() const { return done_; }
  int filesWritten() const { return written_; }
  QImage image() const { return image_; }
  /** For tests: pick a material override by its key ("" = as designed). */
  void setLook(const QString& metal, const QString& finish, const QString& stone);
  /** Take the Render workspace's choices (backdrop, materials, size, quality, brightness) from the settings. */
  void reloadSettings();
  void askBatch();      // pick a folder, render the four views
  void askTurntable();  // ask frames and a folder, render the turn

 signals:
  void finished();

 protected:
  void resizeEvent(QResizeEvent* e) override;
  void closeEvent(QCloseEvent* e) override;

 private:
  struct Job {
    facet::render::Settings s;
    QString file;   // empty: the interactive render (kept on screen, saved with Save PNG)
    QString label;  // "Front view", "frame 3 of 36"
  };
  facet::render::Settings settings() const;  // size, quality, backdrop, exposure from the panel; camera from the view
  facet::render::Look look() const;
  bool run(std::vector<Job> jobs);
  void showImage();
  std::function<std::tuple<facet::V3, facet::V3, double, double>()> camera_;
  std::function<const facet::Result*()> result_;
  QLabel* preview_;
  QLabel* status_;
  QComboBox *studio_, *size_, *quality_, *metal_, *finish_, *stone_;
  QSlider* exposure_;
  QPushButton *renderBtn_, *stopBtn_, *saveBtn_, *batchBtn_, *turnBtn_;
  std::thread worker_;
  std::atomic<bool> cancel_{false};
  std::atomic<int> exposureTenths_{0};
  bool running_ = false;
  int done_ = 0, written_ = 0;
  QImage image_;
};
