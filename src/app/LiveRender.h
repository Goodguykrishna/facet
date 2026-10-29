// The 3D view's Rendered shading (Blender's): Facet's path tracer running behind the view, the picture refining
// pass by pass. Starting again throws the old picture away (the camera or the design changed).
#pragma once
#include <QImage>
#include <QObject>
#include <atomic>
#include <memory>
#include <thread>

#include "render/Tracer.h"

/** Edge-keeping noise removal (KeyShot's / Blender's denoiser, simplified): each pixel averages its neighbours that
    look like it, so speckle in stones and soft shadows goes while facet edges stay. `strength` 0…1 (fewer passes:
    more noise: more strength). */
void denoise(QImage& img, double strength);

class LiveRender : public QObject {
  Q_OBJECT
 public:
  explicit LiveRender(QObject* parent = nullptr) : QObject(parent) {}
  ~LiveRender() override { stop(); }
  /** Render `scene` with `s` until `s.samples` passes or stop(); each pass arrives as frame() on the UI thread. */
  void start(std::shared_ptr<const facet::render::Scene> scene, const facet::render::Settings& s);
  void stop();
  bool running() const { return worker_.joinable(); }

 signals:
  void frame(const QImage& img, int pass);

 private:
  std::thread worker_;
  std::atomic<bool> cancel_{false};
  std::atomic<int> generation_{0};  // a frame from an older start is dropped
};
