#include "LiveRender.h"

#include <QMetaObject>
#include <QSettings>
#include <cmath>
#include <vector>

void denoise(QImage& img, double strength) {
  if (strength <= 0.01 || img.isNull()) return;
  img = img.convertToFormat(QImage::Format_RGB888);
  const int w = img.width(), h = img.height(), r = 2;
  const QImage src = img.copy();
  const double sc = 255.0 * (0.06 + 0.22 * strength);  // colour distance that still counts as "the same surface"
  const double inv = 1.0 / (2 * sc * sc);
  double wsp[2 * r + 1][2 * r + 1];
  for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) wsp[dy + r][dx + r] = std::exp(-(dx * dx + dy * dy) / 4.5);
  for (int y = 0; y < h; y++) {
    const uchar* rows[2 * r + 1];
    for (int k = -r; k <= r; k++) rows[k + r] = src.constScanLine(std::clamp(y + k, 0, h - 1));
    uchar* out = img.scanLine(y);
    for (int x = 0; x < w; x++) {
      const uchar* c = rows[r] + x * 3;
      double acc[3] = {0, 0, 0}, wt = 0;
      for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
          const uchar* q = rows[dy + r] + std::clamp(x + dx, 0, w - 1) * 3;
          const double d0 = q[0] - c[0], d1 = q[1] - c[1], d2 = q[2] - c[2];
          const double k = wsp[dy + r][dx + r] * std::exp(-(d0 * d0 + d1 * d1 + d2 * d2) * inv);
          acc[0] += q[0] * k; acc[1] += q[1] * k; acc[2] += q[2] * k; wt += k;
        }
      for (int i = 0; i < 3; i++) out[x * 3 + i] = uchar(std::clamp(acc[i] / wt, 0.0, 255.0));
    }
  }
}

void LiveRender::start(std::shared_ptr<const facet::render::Scene> scene, const facet::render::Settings& s) {
  stop();
  cancel_ = false;
  const int gen = ++generation_;
  const bool clean = QSettings().value("render/denoise", true).toBool();
  worker_ = std::thread([this, scene, s, gen, clean] {
    std::vector<float> acc;
    std::vector<uint8_t> rgb;
    for (int pass = 0; pass < s.samples && !cancel_; pass++) {
      if (!facet::render::tracePass(*scene, s, pass, acc, cancel_)) break;
      // early passes every time (the picture appears at once), then every few (drawing it is not free)
      if (pass > 8 && pass % 4 != 3 && pass + 1 < s.samples) continue;
      facet::render::toneMap(acc, pass + 1, s, rgb);
      QImage img = QImage(rgb.data(), s.width, s.height, s.width * 3, QImage::Format_RGB888).copy();
      if (clean) denoise(img, std::clamp(1.2 - std::log2(pass + 1.0) / 8, 0.0, 1.0));  // strong at first, fading as passes add up
      QMetaObject::invokeMethod(this, [this, img, pass, gen] { if (gen == generation_) emit frame(img, pass + 1); }, Qt::QueuedConnection);
    }
  });
}

void LiveRender::stop() {
  cancel_ = true;
  if (worker_.joinable()) worker_.join();
  ++generation_;
}
