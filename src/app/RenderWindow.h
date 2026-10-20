// Render Studio window: renders the design from the active view with Facet's jewellery path tracer; the picture
// sharpens pass by pass, Stop keeps what is there, Save writes a PNG.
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
  /** camera() gives the active view's eye, target and aspect (w/h) when Render is pressed; result() the design to render. */
  RenderWindow(std::function<std::tuple<facet::V3, facet::V3, double>()> camera, std::function<const facet::Result*()> result, QWidget* parent = nullptr);
  ~RenderWindow() override;
  void start();
  void stop();
  bool running() const { return running_; }
  int passesDone() const { return done_; }
  QImage image() const { return image_; }

 signals:
  void finished();

 protected:
  void resizeEvent(QResizeEvent* e) override;
  void closeEvent(QCloseEvent* e) override;

 private:
  void showImage();
  std::function<std::tuple<facet::V3, facet::V3, double>()> camera_;
  std::function<const facet::Result*()> result_;
  QLabel* preview_;
  QLabel* status_;
  QComboBox *studio_, *size_, *quality_;
  QSlider* exposure_;
  QPushButton *renderBtn_, *stopBtn_, *saveBtn_;
  std::thread worker_;
  std::atomic<bool> cancel_{false};
  std::atomic<int> exposureTenths_{0};
  bool running_ = false;
  int done_ = 0;
  QImage image_;
};
