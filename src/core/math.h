// Facet core: vectors, frames, arc-length curves. World is Z-up, millimetres (Rhino/Matrix convention).
#pragma once
#include <cmath>
#include <optional>
#include <vector>

namespace facet {

constexpr double PI = 3.14159265358979323846;
constexpr double DEG = PI / 180.0;

struct V2 { double x = 0, y = 0; };
struct V3 {
  double x = 0, y = 0, z = 0;
  V3 operator+(const V3& b) const { return {x + b.x, y + b.y, z + b.z}; }
  V3 operator-(const V3& b) const { return {x - b.x, y - b.y, z - b.z}; }
  V3 operator*(double s) const { return {x * s, y * s, z * s}; }
  V3 operator-() const { return {-x, -y, -z}; }
};
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a) { double l = len(a); return l > 0 ? a * (1.0 / l) : a; }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double smooth(double t) { return t * t * (3 - 2 * t); }

/** Orthonormal frame. Local (x, y, z) → world o + x·X + y·Y + z·Z. */
struct Frame {
  V3 o{0, 0, 0}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
  V3 apply(V3 p) const { return o + x * p.x + y * p.y + z * p.z; }
  /** Rotate about local z. */
  Frame spin(double deg) const {
    double c = std::cos(deg * DEG), s = std::sin(deg * DEG);
    return {o, x * c + y * s, x * -s + y * c, z};
  }
  /** Column-major 4×4 for the GPU. */
  void toMat4(float m[16]) const {
    const V3 c[4] = {x, y, z, o};
    for (int i = 0; i < 4; i++) { m[i * 4] = float(c[i].x); m[i * 4 + 1] = float(c[i].y); m[i * 4 + 2] = float(c[i].z); m[i * 4 + 3] = i == 3 ? 1.f : 0.f; }
  }
};

/**
 * Dense polyline with arc-length parameter u ∈ [0, 1].
 * 512 samples on a 17 mm circle ≈ 0.0002 mm chord error; exact NURBS go through openNURBS for export.
 */
class Curve {
 public:
  std::vector<V3> pts;
  bool closed = false;
  std::optional<V3> normal;  // plane normal for planar curves
  std::vector<double> cum;
  double length = 0;

  Curve() = default;
  Curve(std::vector<V3> p, bool c, std::optional<V3> n = std::nullopt) : pts(std::move(p)), closed(c), normal(n) {
    cum.push_back(0);
    size_t n_ = closed ? pts.size() : pts.size() - 1;
    for (size_t i = 0; i < n_; i++) cum.push_back(cum[i] + facet::len(pts[(i + 1) % pts.size()] - pts[i]));
    length = cum.back();
  }
  V3 at(double u) const {
    auto [i, t] = seg(u);
    const V3& a = pts[i]; const V3& b = pts[(i + 1) % pts.size()];
    return a + (b - a) * t;
  }
  V3 tangent(double u) const {
    double e = 0.5 / double(pts.size());
    return norm(at(u + e) - at(u - e));
  }
  /** Planar frame: x = tangent, y = plane normal, z = outward (x × y). */
  Frame frame(double u) const {
    V3 t = tangent(u), b = normal.value_or(V3{0, 1, 0});
    return {at(u), t, b, norm(cross(t, b))};
  }
  /** Segment pairs for drawing as GL lines. */
  void lines(std::vector<float>& out) const {
    size_t n = closed ? pts.size() : pts.size() - 1;
    for (size_t i = 0; i < n; i++) {
      const V3 &a = pts[i], &b = pts[(i + 1) % pts.size()];
      out.insert(out.end(), {float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)});
    }
  }

 private:
  std::pair<size_t, double> seg(double u) const {
    u = closed ? u - std::floor(u) : std::fmin(1.0, std::fmax(0.0, u));
    double s = u * length;
    size_t lo = 0, hi = cum.size() - 1;
    while (hi - lo > 1) { size_t m = (lo + hi) / 2; (cum[m] <= s ? lo : hi) = m; }
    double d = cum[lo + 1] - cum[lo];
    return {lo, d > 0 ? (s - cum[lo]) / d : 0};
  }
};

/** Circle starting at `start` direction, travelling toward normal × start. */
inline Curve circle(V3 c, double r, V3 normal, V3 start, int seg = 512) {
  V3 t0 = cross(normal, start);
  std::vector<V3> p;
  p.reserve(seg);
  for (int i = 0; i < seg; i++) {
    double a = 2 * PI * i / seg;
    p.push_back(c + start * (r * std::cos(a)) + t0 * (r * std::sin(a)));
  }
  return Curve(std::move(p), true, normal);
}

/** Resample a closed 2D polygon to n points evenly by arc length, starting at its first vertex. */
inline std::vector<V2> resample(const std::vector<V2>& poly, int n) {
  std::vector<double> cum{0};
  for (size_t i = 0; i < poly.size(); i++) {
    const V2 &a = poly[i], &b = poly[(i + 1) % poly.size()];
    cum.push_back(cum[i] + std::hypot(b.x - a.x, b.y - a.y));
  }
  double L = cum.back();
  std::vector<V2> out;
  size_t j = 0;
  for (int k = 0; k < n; k++) {
    double s = L * k / n;
    while (cum[j + 1] < s) j++;
    double d = cum[j + 1] - cum[j], t = d > 0 ? (s - cum[j]) / d : 0;
    const V2 &a = poly[j], &b = poly[(j + 1) % poly.size()];
    out.push_back({lerp(a.x, b.x, t), lerp(a.y, b.y, t)});
  }
  return out;
}

}  // namespace facet
