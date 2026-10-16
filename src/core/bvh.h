// Ray casts against a triangle mesh (bounding-volume tree): wall thickness, seat depth.
#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <vector>

#include "solid.h"

namespace facet {

/** Bounding-volume tree over a mesh's triangles, for ray casts. */
class Bvh {
 public:
  explicit Bvh(const Mesh& mesh) : m_(mesh) {
    const size_t n = m_.tris();
    order_.resize(n);
    std::iota(order_.begin(), order_.end(), 0);
    cent_.resize(n * 3);
    for (size_t t = 0; t < n; t++)
      for (int k = 0; k < 3; k++) cent_[t * 3 + k] = (P(t, 0)[k] + P(t, 1)[k] + P(t, 2)[k]) / 3;
    nodes_.reserve(n / 2 + 1);
    if (n) build(0, uint32_t(n));
  }
  /** Distance to the nearest triangle along o + t·d with t > tmin; infinity if none. hitTri: that triangle. */
  double ray(V3 o, V3 d, double tmin, uint32_t* hitTri = nullptr) const {
    double best = std::numeric_limits<double>::infinity();
    if (nodes_.empty()) return best;
    const double dir[3] = {d.x, d.y, d.z}, inv[3] = {1 / d.x, 1 / d.y, 1 / d.z}, org[3] = {o.x, o.y, o.z};
    uint32_t stack[128];
    int sp = 0;
    stack[sp++] = 0;
    while (sp) {
      const Node& nd = nodes_[stack[--sp]];
      double t0 = tmin, t1 = best;
      bool hit = true;
      for (int k = 0; k < 3 && hit; k++) {
        if (dir[k] == 0) { hit = org[k] >= nd.lo[k] && org[k] <= nd.hi[k]; continue; }  // parallel: 0·∞ would be NaN (and -0 flips ∞)
        double a = (nd.lo[k] - org[k]) * inv[k], b = (nd.hi[k] - org[k]) * inv[k];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        hit = t0 <= t1;
      }
      if (!hit) continue;
      if (nd.count) {
        for (uint32_t i = nd.start; i < nd.start + nd.count; i++) {
          const double t = rayTri(o, d, order_[i]);
          if (t > tmin && t < best) { best = t; if (hitTri) *hitTri = order_[i]; }
        }
      } else if (sp + 2 <= 128) {
        stack[sp++] = nd.right;
        stack[sp++] = uint32_t(&nd - nodes_.data()) + 1;
      }
    }
    return best;
  }

  /** Every crossing along o + t·d with t > tmin, nearest first (an odd count means o is inside a closed mesh). */
  std::vector<double> hits(V3 o, V3 d, double tmin) const {
    std::vector<double> out;
    if (nodes_.empty()) return out;
    const double dir[3] = {d.x, d.y, d.z}, inv[3] = {1 / d.x, 1 / d.y, 1 / d.z}, org[3] = {o.x, o.y, o.z};
    uint32_t stack[128];
    int sp = 0;
    stack[sp++] = 0;
    while (sp) {
      const Node& nd = nodes_[stack[--sp]];
      double t0 = tmin, t1 = std::numeric_limits<double>::infinity();
      bool hit = true;
      for (int k = 0; k < 3 && hit; k++) {
        if (dir[k] == 0) { hit = org[k] >= nd.lo[k] && org[k] <= nd.hi[k]; continue; }  // parallel: 0·∞ would be NaN (and -0 flips ∞)
        double a = (nd.lo[k] - org[k]) * inv[k], b = (nd.hi[k] - org[k]) * inv[k];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        hit = t0 <= t1;
      }
      if (!hit) continue;
      if (nd.count) {
        for (uint32_t i = nd.start; i < nd.start + nd.count; i++)
          if (const double t = rayTri(o, d, order_[i]); t > tmin) out.push_back(t);
      } else if (sp + 2 <= 128) {
        stack[sp++] = nd.right;
        stack[sp++] = uint32_t(&nd - nodes_.data()) + 1;
      }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end(), [](double a, double b) { return b - a < 1e-7; }), out.end());  // a shared edge is one crossing
    return out;
  }

 private:
  struct Node { double lo[3], hi[3]; uint32_t start = 0, count = 0, right = 0; };
  const Mesh& m_;
  std::vector<uint32_t> order_;
  std::vector<double> cent_;
  std::vector<Node> nodes_;
  const float* P(size_t t, int k) const { return &m_.pos[m_.tri[t * 3 + k] * 3]; }
  uint32_t build(uint32_t start, uint32_t end) {
    const uint32_t idx = uint32_t(nodes_.size());
    nodes_.push_back({});
    Node nd;
    double clo[3], chi[3];
    for (int k = 0; k < 3; k++) nd.lo[k] = clo[k] = 1e300, nd.hi[k] = chi[k] = -1e300;
    for (uint32_t i = start; i < end; i++) {
      const uint32_t t = order_[i];
      for (int v = 0; v < 3; v++)
        for (int k = 0; k < 3; k++) nd.lo[k] = std::min(nd.lo[k], double(P(t, v)[k])), nd.hi[k] = std::max(nd.hi[k], double(P(t, v)[k]));
      for (int k = 0; k < 3; k++) clo[k] = std::min(clo[k], cent_[t * 3 + k]), chi[k] = std::max(chi[k], cent_[t * 3 + k]);
    }
    if (end - start <= 4) {
      nd.start = start;
      nd.count = end - start;
      nodes_[idx] = nd;
      return idx;
    }
    const int axis = chi[0] - clo[0] >= chi[1] - clo[1] && chi[0] - clo[0] >= chi[2] - clo[2] ? 0 : chi[1] - clo[1] >= chi[2] - clo[2] ? 1 : 2;
    const uint32_t mid = (start + end) / 2;
    std::nth_element(order_.begin() + start, order_.begin() + mid, order_.begin() + end,
                     [&](uint32_t a, uint32_t b) { return cent_[a * 3 + axis] < cent_[b * 3 + axis]; });
    build(start, mid);  // left child is idx + 1
    nd.right = build(mid, end);
    nodes_[idx] = nd;
    return idx;
  }
  double rayTri(V3 o, V3 d, uint32_t t) const {  // Möller–Trumbore
    const V3 a{P(t, 0)[0], P(t, 0)[1], P(t, 0)[2]}, b{P(t, 1)[0], P(t, 1)[1], P(t, 1)[2]}, c{P(t, 2)[0], P(t, 2)[1], P(t, 2)[2]};
    const V3 e1 = b - a, e2 = c - a, p = cross(d, e2);
    const double det = dot(e1, p);
    if (std::fabs(det) < 1e-14) return -1;
    const double inv = 1 / det;
    const V3 s = o - a;
    // a ray exactly along an edge shared by two triangles must hit at least one of them: accept a hair outside
    // (the duplicate it can cause is merged by hits())
    constexpr double tol = 1e-9;
    const double u = dot(s, p) * inv;
    if (u < -tol || u > 1 + tol) return -1;
    const V3 q = cross(s, e1);
    const double v = dot(d, q) * inv;
    if (v < -tol || u + v > 1 + tol) return -1;
    return dot(e2, q) * inv;
  }
};

}  // namespace facet
