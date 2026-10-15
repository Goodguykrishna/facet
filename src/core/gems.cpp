#include "gems.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>

#include "data.h"

namespace facet {
using manifold::Manifold;

std::string GemSpec::key() const {
  char b[160];
  std::snprintf(b, sizeof b, "%s|%s|%.3f|%.3f|%.2f|%s", cut.c_str(), shape.c_str(), L, W, depth, stone.c_str());
  return b;
}

// ---------- outlines ----------

static std::vector<V2> cutRect(double c) {
  return {{1, -1 + c}, {1, 1 - c}, {1 - c, 1}, {-1 + c, 1}, {-1, 1 - c}, {-1, -1 + c}, {-1 + c, -1}, {1 - c, -1}};
}
static std::vector<V2> fitBox(std::vector<V2> p) {
  double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
  for (auto& q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
  for (auto& q : p) q = {(q.x - (x0 + x1) / 2) / ((x1 - x0) / 2), (q.y - (y0 + y1) / 2) / ((y1 - y0) / 2)};
  return p;
}

std::vector<V2> gemOutline(const std::string& shape, double L, double Wd, int n) {
  const double a = Wd / 2, b = L / 2;
  std::vector<V2> p;
  if (shape == "marquise") {  // two circular arcs meeting in points at ±Y
    double R = (a * a + b * b) / (2 * a), th = std::asin(std::min(1.0, b / R));
    int m = n / 2;
    for (int i = 0; i < m; i++) { double t = -th + 2 * th * i / m; p.push_back({a - R + R * std::cos(t), R * std::sin(t)}); }
    for (int i = 0; i < m; i++) { double t = -th + 2 * th * i / m; p.push_back({-(a - R + R * std::cos(t)), -R * std::sin(t)}); }
    return p;
  }
  if (shape == "pear") {  // round end (r = W/2) at −Y, point at +Y, cosine flank (convex + tangent)
    double yc = -b + std::min(a, b);
    auto half = [&](double y) { return y <= yc ? std::sqrt(std::max(0.0, a * a - (y - yc) * (y - yc))) : a * std::cos(PI / 2 * (y - yc) / (b - yc)); };
    int m = n / 2;
    for (int i = 0; i <= m; i++) { double y = -b + 2 * b * i / m; p.push_back({half(y), y}); }
    for (int i = m - 1; i > 0; i--) { double y = -b + 2 * b * i / m; p.push_back({-half(y), y}); }
    return p;
  }
  // unit-box shapes, scaled to (a, b)
  if (shape == "princess") p = cutRect(0.06);
  else if (shape == "radiant") p = cutRect(0.24);
  else if (shape == "emerald") p = cutRect(0.36);
  else if (shape == "asscher" || shape == "octagon") p = cutRect(0.586);
  else if (shape == "baguette") p = cutRect(0.0001);
  else if (shape == "hexagon") p = {{1, -0.5}, {1, 0.5}, {0, 1}, {-1, 0.5}, {-1, -0.5}, {0, -1}};
  else if (shape == "triangle") p = {{1, -1}, {0, 1}, {-1, -1}};
  else if (shape == "kite") p = {{0, -1}, {1, 0.35}, {0, 1}, {-1, 0.35}};
  else if (shape == "shield") p = {{0, -1}, {1, -0.15}, {1, 0.65}, {0.65, 1}, {-0.65, 1}, {-1, 0.65}, {-1, -0.15}};
  else if (shape == "bullet") p = {{1, -1}, {1, 0.35}, {0, 1}, {-1, 0.35}, {-1, -1}};
  else if (shape == "coffin") p = {{0.5, -1}, {1, 0.5}, {0.55, 1}, {-0.55, 1}, {-1, 0.5}, {-0.5, -1}};
  else if (shape == "lozenge") p = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
  else if (shape == "trapezoid") p = {{1, -1}, {0.6, 1}, {-0.6, 1}, {-1, -1}};
  else if (shape == "cushion") {
    for (int i = 0; i < n; i++) { double t = 2 * PI * i / n, c = std::cos(t), s = std::sin(t); p.push_back({std::copysign(std::sqrt(std::fabs(c)), c), std::copysign(std::sqrt(std::fabs(s)), s)}); }
  } else if (shape == "heart") {
    for (int i = 0; i < n; i++) {
      double t = 2 * PI * i / n - PI / 2, s = std::sin(t);
      p.push_back({16 * s * s * s, 13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t)});
    }
    p = fitBox(p);
  } else if (shape == "trillion") {
    V2 v[3];
    for (int k = 0; k < 3; k++) { double ang = (90 + 120 * k) * DEG; v[k] = {std::cos(ang), std::sin(ang)}; }
    for (int k = 0; k < 3; k++)
      for (int i = 0; i < 16; i++) {
        double t = i / 16.0, bulge = 0.16 * std::sin(PI * t);
        double x = v[k].x + (v[(k + 1) % 3].x - v[k].x) * t, y = v[k].y + (v[(k + 1) % 3].y - v[k].y) * t, r = std::hypot(x, y);
        p.push_back({x / r * (r + bulge), y / r * (r + bulge)});
      }
    p = fitBox(p);
  } else if (shape == "halfmoon") {
    for (int i = 0; i <= n / 2; i++) { double t = PI * i / (n / 2); p.push_back({std::cos(t), -1 + 2 * std::sin(t)}); }
  } else {  // round, oval
    for (int i = 0; i < n; i++) { double t = 2 * PI * i / n; p.push_back({std::cos(t), std::sin(t)}); }
  }
  for (auto& q : p) q = {q.x * a, q.y * b};
  return p;
}

/** Distance from origin to the outline along direction phi (outline star-shaped about origin). */
static double rayRadius(const std::vector<V2>& o, double phi) {
  double dx = std::cos(phi), dy = std::sin(phi), best = 0;
  for (size_t i = 0; i < o.size(); i++) {
    V2 a = o[i], b = o[(i + 1) % o.size()];
    double ex = b.x - a.x, ey = b.y - a.y, den = dx * ey - dy * ex;
    if (std::fabs(den) < 1e-12) continue;
    double t = (a.x * ey - a.y * ex) / den, s = (a.x * dy - a.y * dx) / den;
    if (t > 0 && s >= -1e-9 && s <= 1 + 1e-9) best = std::max(best, t);
  }
  return best;
}

// ---------- round brilliant from facet planes (unit girdle radius) ----------
// Ideal-cut angles: crown 34.5°, pavilion 40.75°, star 22°, upper girdle 40.5°, lower girdle 41.8°,
// table ≈ 56%, girdle 3% of diameter. Built the way a cutter defines it: intersect half-spaces.
struct Brilliant { Mesh mesh; double top, bottom, g; };
static const Brilliant& unitBrilliant() {
  static const Brilliant b = [] {
    const double g = 0.06, rc = 0.575, crown = 34.5, pav = 40.75;
    const double top = g / 2 + (1 - rc) * std::tan(crown * DEG), apo = rc * std::cos(22.5 * DEG);
    Manifold m = Manifold::Cylinder(4, 1.0005, 1.0005, 128, true);
    auto cut = [&](V3 n, V3 through) { m = m.TrimByPlane(mv(-n), -dot(n, through)); };  // keep n·x ≤ n·through
    auto facet = [&](double az, double ang, bool up, V3 through) {
      double s = std::sin(ang * DEG), c = std::cos(ang * DEG);
      cut({s * std::cos(az * DEG), s * std::sin(az * DEG), up ? c : -c}, through);
    };
    auto rim = [](double az, double z) { return V3{std::cos(az * DEG), std::sin(az * DEG), z}; };
    cut({0, 0, 1}, {0, 0, top});
    for (int k = 0; k < 8; k++) {
      double az = k * 45;
      facet(az, crown, true, rim(az, g / 2));                                                               // bezel
      facet(az + 22.5, 22, true, {apo * std::cos((az + 22.5) * DEG), apo * std::sin((az + 22.5) * DEG), top});  // star
      facet(az, pav, false, rim(az, -g / 2));                                                               // pavilion main
    }
    for (int k = 0; k < 16; k++) {
      double az = k * 22.5 + 11.25;
      facet(az, 40.5, true, rim(az, g / 2));    // upper girdle
      facet(az, 41.8, false, rim(az, -g / 2));  // lower girdle
    }
    return Brilliant{fromManifold(m), top, -g / 2 - std::tan(pav * DEG), g};
  }();
  return b;
}

static std::mutex cacheMu;

const GemTemplate& gemTemplate(const GemSpec& s) {
  static std::map<std::string, GemTemplate> cache;
  std::lock_guard<std::mutex> lock(cacheMu);
  auto key = s.key();
  if (auto it = cache.find(key); it != cache.end()) return it->second;

  GemTemplate t;
  t.outline = gemOutline(s.shape, s.L, s.W);
  const double D = s.depth / 100 * s.W;
  auto ring = [&](double kx, double ky, double z) {
    std::vector<V3> r;
    for (auto& q : t.outline) r.push_back({q.x * kx, q.y * ky, z});
    return r;
  };
  if (s.cut == "pearl") {
    t.mesh = fromManifold(Manifold::Sphere(s.W / 2, 64));
    t.crown = t.pav = s.W / 2;
  } else if (s.cut == "cabochon") {
    std::vector<V3> pts;
    for (int k = 0; k <= 10; k++) {
      double a = PI / 2 * k / 10, sc = std::cos(a), z = k == 10 ? D : std::max(1e-3, D * std::sin(a));
      auto r = ring(sc, sc, z);
      pts.insert(pts.end(), r.begin(), r.end());
    }
    auto base = ring(1, 1, 0);
    pts.insert(pts.end(), base.begin(), base.end());
    t.mesh = fromManifold(hull(pts));
    t.crown = D;
  } else if (s.cut == "rose") {
    // flat base, 2 rows of triangular facets meeting at a point (antique rose cut)
    std::vector<V3> pts;
    auto at = [&](int n, double k, double z, double rot) {
      for (int i = 0; i < n; i++) {
        double a = 2 * PI * (i + rot) / n, r = rayRadius(t.outline, a);
        pts.push_back({std::cos(a) * r * k, std::sin(a) * r * k, z});
      }
    };
    at(24, 1, 0, 0);
    at(24, 1, D * 0.08, 0);
    at(12, 0.62, D * 0.62, 0.5);
    pts.push_back({0, 0, D});
    t.mesh = fromManifold(hull(pts));
    t.crown = D;
  } else if (gemShape(s.shape).step) {
    t.girdle = 0.02 * s.W;
    t.crown = (D - t.girdle) * 0.3;
    t.pav = D - t.girdle - t.crown;
    const double gz = t.girdle / 2;
    const bool longY = s.L >= s.W;
    std::vector<V3> pts;
    for (auto r : {ring(0.72, 0.72, gz + t.crown), ring(0.84, 0.84, gz + t.crown * 0.66), ring(0.93, 0.93, gz + t.crown * 0.33), ring(1, 1, gz),
                   ring(1, 1, -gz), ring(0.82, 0.82, -gz - t.pav * 0.34), ring(0.58, 0.58, -gz - t.pav * 0.68),
                   ring(longY ? 0.04 : 0.3, longY ? 0.3 : 0.04, -gz - t.pav)})
      pts.insert(pts.end(), r.begin(), r.end());
    t.mesh = fromManifold(hull(pts));
  } else {
    const Brilliant& b = unitBrilliant();
    const double zs = D / (b.top - b.bottom);
    t.mesh = b.mesh;
    for (size_t i = 0; i < t.mesh.pos.size(); i += 3) {
      double x = b.mesh.pos[i], y = b.mesh.pos[i + 1];
      double r = std::hypot(x, y) < 1e-9 ? 0 : rayRadius(t.outline, std::atan2(y, x));
      t.mesh.pos[i] = float(x * r); t.mesh.pos[i + 1] = float(y * r); t.mesh.pos[i + 2] = float(b.mesh.pos[i + 2] * zs);
    }
    t.girdle = b.g * zs;
    t.crown = (b.top - b.g / 2) * zs;
    t.pav = (-b.bottom - b.g / 2) * zs;
  }
  t.volume = volume(t.mesh);
  t.carat = t.volume / 1000 * stone(s.stone).density / 0.2;
  return cache.emplace(key, std::move(t)).first->second;
}

const Mesh& gemCutter(const GemSpec& s, CutStyle style, double up, double hole, double clear) {
  static std::map<std::string, Mesh> cache;
  char k[64];
  std::snprintf(k, sizeof k, "|%d|%.3f|%.3f|%.3f", int(style), up, hole, clear);
  const std::string key = s.key() + k;
  {
    std::lock_guard<std::mutex> lock(cacheMu);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
  }
  const GemTemplate& t = gemTemplate(s);
  auto ring = [&](double kk, double z) {
    std::vector<V3> r;
    for (auto& q : t.outline) r.push_back({q.x * kk * clear, q.y * kk * clear, z});
    return r;
  };
  const double gz = t.girdle / 2;
  std::vector<V3> pts;
  if (style == CutStyle::Open) {
    for (auto r : {ring(1, up), ring(1, -gz)}) pts.insert(pts.end(), r.begin(), r.end());
  } else {
    for (size_t i = 0; i < t.mesh.pos.size(); i += 3) {
      float z = t.mesh.pos[i + 2];
      pts.push_back({t.mesh.pos[i] * clear, t.mesh.pos[i + 1] * clear, z > 0 ? z * 1.03 : z});
    }
  }
  auto cone = ring(0.32, -gz - t.pav * 0.92);
  pts.insert(pts.end(), cone.begin(), cone.end());
  Manifold body = hull(pts);
  if (hole > 0 && t.pav > 0) {
    auto a = ring(0.42, -gz - t.pav * 0.5), b = ring(0.42, -gz - t.pav - hole);
    a.insert(a.end(), b.begin(), b.end());
    body = body + hull(a);
  }
  Mesh m = fromManifold(body);
  std::lock_guard<std::mutex> lock(cacheMu);
  return cache.emplace(key, std::move(m)).first->second;
}

}  // namespace facet
