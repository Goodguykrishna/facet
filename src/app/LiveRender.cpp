#include "LiveRender.h"

#include <QMetaObject>

void LiveRender::start(std::shared_ptr<const facet::render::Scene> scene, const facet::render::Settings& s) {
  stop();
  cancel_ = false;
  const int gen = ++generation_;
  worker_ = std::thread([this, scene, s, gen] {
    std::vector<float> acc;
    std::vector<uint8_t> rgb;
    for (int pass = 0; pass < s.samples && !cancel_; pass++) {
      if (!facet::render::tracePass(*scene, s, pass, acc, cancel_)) break;
      // early passes every time (the picture appears at once), then every few (drawing it is not free)
      if (pass > 8 && pass % 4 != 3 && pass + 1 < s.samples) continue;
      facet::render::toneMap(acc, pass + 1, s, rgb);
      QImage img = QImage(rgb.data(), s.width, s.height, s.width * 3, QImage::Format_RGB888).copy();
      QMetaObject::invokeMethod(this, [this, img, pass, gen] { if (gen == generation_) emit frame(img, pass + 1); }, Qt::QueuedConnection);
    }
  });
}

void LiveRender::stop() {
  cancel_ = true;
  if (worker_.joinable()) worker_.join();
  ++generation_;
}
