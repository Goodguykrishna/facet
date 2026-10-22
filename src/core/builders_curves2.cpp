// The rest of MatrixGold's Curve category: Fillet Corners, Blend Curves, Curve from 2 Views, Project, Change Seam,
// Rebuild and Flip. Each is a step: change the input curve and the result follows.
#include <cmath>

#include "builder_util.h"
#include "bvh.h"

namespace facet {
using namespace bu;
namespace {
std::shared_ptr<const Output> curveIn(Ctx& c, const Node& n, const char* key, std::string& err) { return c.input(n.str(key), Kind::Curve, err); }
// the curve's real corners: where its direction turns by more than `deg` (dense straight runs are not corners)
std::vector<V3> corners(const Curve& cv, double deg) {
  std::vector<V3> out;
  const size_t n = cv.pts.size();
  for (size_t i = 0; i < n; i++) {
    if (!cv.closed && (i == 0 || i + 1 == n)) { out.push_back(cv.pts[i]); continue; }
    const V3 a = cv.pts[(i + n - 1) % n], b = cv.pts[i], c = cv.pts[(i + 1) % n];
    if (len(b - a) < 1e-9 || len(c - b) < 1e-9) continue;
    if (std::acos(std::clamp(dot(norm(b - a), norm(c - b)), -1.0, 1.0)) > deg * DEG) out.push_back(b);
  }
  return out;
}
}  // namespace

BuilderDef filletCorners() {
  BuilderDef b{"filletCorners", "Fillet Corners", "Curves", "Pick a curve with sharp corners (polyline, rectangle, polygon): every corner rounded to a radius"};
  b.params = {ref("curve", "Curve", Kind::Curve), num("radius", "Radius", 0.05, 50, 0.05, "mm"), num("sharp", "Corner if it turns more than", 5, 120, 1, "°")};
  b.defaults = {{"curve", std::string()}, {"radius", 1.0}, {"sharp", 20.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = curveIn(c, n, "curve", err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    const auto P = corners(cv, n.num("sharp"));
    if (P.size() < 2) return fail("this curve has no sharp corners to round");
    const double R = n.num("radius");
    std::vector<V3> out;
    const size_t m = P.size();
    for (size_t i = 0; i < m; i++) {
      if (!cv.closed && (i == 0 || i + 1 == m)) { out.push_back(P[i]); continue; }
      const V3 a = P[(i + m - 1) % m], b2 = P[i], c2 = P[(i + 1) % m];
      const V3 u = norm(a - b2), v = norm(c2 - b2);
      const double half = std::acos(std::clamp(dot(u, v), -1.0, 1.0)) / 2;
      if (half < 1e-3 || half > PI / 2 - 1e-3) { out.push_back(b2); continue; }
      // the tangent points: as far back along each side as the radius needs, never past half a side
      const double t = std::min({R / std::tan(half), len(a - b2) / 2, len(c2 - b2) / 2});
      const double r = t * std::tan(half);
      const V3 s = b2 + u * t, e = b2 + v * t, bis = norm(u + v), ctr = b2 + bis * (r / std::sin(half));
      const V3 s0 = norm(s - ctr), e0 = norm(e - ctr);
      const double sweep = std::acos(std::clamp(dot(s0, e0), -1.0, 1.0));
      const V3 ax = norm(cross(s0, e0));
      const V3 perp = cross(ax, s0);
      for (int k = 0; k <= 12; k++) { const double th = sweep * k / 12; out.push_back(ctr + (s0 * std::cos(th) + perp * std::sin(th)) * r); }
    }
    return curveOutput(out, cv.closed, cv.normal.value_or(V3{0, 0, 1}));
  };
  return b;
}

BuilderDef blendCurves() {
  BuilderDef b{"blendCurves", "Blend Curves", "Curves", "Pick two curves: a smooth curve joining their ends, following both directions"};
  b.params = {ref("a", "First curve", Kind::Curve), ref("b", "Second curve", Kind::Curve), flag("aStart", "From the first curve's start"), flag("bEnd", "To the second curve's end"),
              num("bulgeA", "Bulge at the first", 0.05, 3, 0.05), num("bulgeB", "Bulge at the second", 0.05, 3, 0.05)};
  b.defaults = {{"a", std::string()}, {"b", std::string()}, {"aStart", false}, {"bEnd", false}, {"bulgeA", 1.0}, {"bulgeB", 1.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto A = curveIn(c, n, "a", err), B = curveIn(c, n, "b", err);
    if (!A || !B) return fail("pick two curves (" + err + ")");
    const bool as = n.flag("aStart"), be = n.flag("bEnd");
    const V3 p0 = A->curve->at(as ? 0 : 1), p3 = B->curve->at(be ? 1 : 0);
    const V3 t0 = A->curve->tangent(as ? 0.001 : 0.999) * (as ? -1.0 : 1.0), t3 = B->curve->tangent(be ? 0.999 : 0.001) * (be ? -1.0 : 1.0);
    const double d = len(p3 - p0) / 3;
    const V3 p1 = p0 + t0 * (d * n.num("bulgeA")), p2 = p3 - t3 * (d * n.num("bulgeB"));  // Bézier: leaves along the first, arrives along the second
    std::vector<V3> pts;
    for (int i = 0; i <= 64; i++) {
      const double t = i / 64.0, u = 1 - t;
      pts.push_back(p0 * (u * u * u) + p1 * (3 * u * u * t) + p2 * (3 * u * t * t) + p3 * (t * t * t));
    }
    return curveOutput(pts, false, V3{0, 0, 1});
  };
  return b;
}

BuilderDef curveFrom2Views() {
  BuilderDef b{"curveFrom2Views", "Curve from 2 Views", "Curves", "Pick a curve drawn in Top and one drawn in Front: the 3D curve that looks like both"};
  b.params = {ref("top", "Top-view curve", Kind::Curve), ref("front", "Front-view curve", Kind::Curve)};
  b.defaults = {{"top", std::string()}, {"front", std::string()}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto T = curveIn(c, n, "top", err), F = curveIn(c, n, "front", err);
    if (!T || !F) return fail("pick the Top and the Front curve (" + err + ")");
    // height at a given x, read off the front curve (its first crossing of that x)
    const auto& fp = F->curve->pts;
    auto zAt = [&](double x, bool& ok) {
      for (size_t i = 0; i + 1 < fp.size(); i++) {
        const double x0 = fp[i].x, x1 = fp[i + 1].x;
        if ((x - x0) * (x - x1) <= 0 && std::fabs(x1 - x0) > 1e-9) { ok = true; const double t = (x - x0) / (x1 - x0); return fp[i].z + (fp[i + 1].z - fp[i].z) * t; }
      }
      ok = false;
      return 0.0;
    };
    std::vector<V3> pts;
    for (auto& p : T->curve->pts) {
      bool ok;
      const double z = zAt(p.x, ok);
      if (ok) pts.push_back({p.x, p.y, z});
    }
    if (pts.size() < 2) return fail("the two curves don't overlap left to right: draw them over the same width");
    return curveOutput(pts, T->curve->closed && pts.size() == T->curve->pts.size(), V3{0, 0, 1});
  };
  return b;
}

BuilderDef projectCurve() {
  BuilderDef b{"projectCurve", "Project", "Curves", "Pick a curve and the metal: the curve dropped onto the metal's surface (straight down the view's axis)"};
  b.params = {ref("curve", "Curve", Kind::Curve), ref("target", "Metal", Kind::Solid), pick("axis", "Direction", {{"z", "Down (Top view)"}, {"y", "Back (Front view)"}, {"x", "Across (Right view)"}}),
              num("lift", "Lift off the surface", -2, 5, 0.01, "mm")};
  b.defaults = {{"curve", std::string()}, {"target", std::string()}, {"axis", std::string("z")}, {"lift", 0.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto cv = curveIn(c, n, "curve", err);
    auto tg = c.input(n.str("target"), Kind::Solid, err);
    if (!cv || !tg) return fail("pick a curve and the metal (" + err + ")");
    const Bvh bvh(tg->solid);
    const std::string ax = n.str("axis");
    const V3 dir = ax == "x" ? V3{-1, 0, 0} : ax == "y" ? V3{0, 1, 0} : V3{0, 0, -1};
    std::vector<V3> pts;
    for (auto& p : cv->curve->pts) {
      const V3 from = p - dir * 1000;
      const auto h = bvh.hits(from, dir, 0);
      if (!h.empty()) pts.push_back(from + dir * (h.front() - n.num("lift")));
    }
    if (pts.size() < 2) return fail("the curve doesn't lie over the metal in this direction");
    return curveOutput(pts, cv->curve->closed && pts.size() == cv->curve->pts.size(), -dir);
  };
  return b;
}

BuilderDef changeSeam() {
  BuilderDef b{"changeSeam", "Change Seam", "Curves", "Pick a closed curve: move where it starts (sweeps and lofts begin at the seam)"};
  b.params = {ref("curve", "Closed curve", Kind::Curve, false, true), num("at", "Seam position", 0, 1, 0.005)};
  b.defaults = {{"curve", std::string()}, {"at", 0.25}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = curveIn(c, n, "curve", err);
    if (!in || !in->curve->closed) return fail("pick a closed curve (" + err + ")");
    const auto& p = in->curve->pts;
    const size_t k = size_t(std::lround(n.num("at") * p.size())) % p.size();
    std::vector<V3> out(p.begin() + long(k), p.end());
    out.insert(out.end(), p.begin(), p.begin() + long(k));
    return curveOutput(out, true, in->curve->normal.value_or(V3{0, 0, 1}));
  };
  return b;
}

BuilderDef rebuildCurve() {
  BuilderDef b{"rebuildCurve", "Rebuild", "Curves", "Pick a curve: evenly spaced points, smoothed (cleans up hand-drawn or imported curves)"};
  b.params = {ref("curve", "Curve", Kind::Curve), num("count", "Points", 4, 400, 1), num("smooth", "Smoothing passes", 0, 50, 1)};
  b.defaults = {{"curve", std::string()}, {"count", 48.0}, {"smooth", 3.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = curveIn(c, n, "curve", err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    const int N = int(n.num("count"));
    std::vector<V3> pts;
    for (int i = 0; i < (cv.closed ? N : N + 1); i++) pts.push_back(cv.at(double(i) / N));
    for (int pass = 0; pass < int(n.num("smooth")); pass++) {  // ends stay put on an open curve
      std::vector<V3> q = pts;
      for (size_t i = 0; i < pts.size(); i++) {
        if (!cv.closed && (i == 0 || i + 1 == pts.size())) continue;
        const V3 a = pts[(i + pts.size() - 1) % pts.size()], b2 = pts[(i + 1) % pts.size()];
        q[i] = pts[i] * 0.5 + (a + b2) * 0.25;
      }
      pts = q;
    }
    return curveOutput(pts, cv.closed, cv.normal.value_or(V3{0, 0, 1}));
  };
  return b;
}

BuilderDef flipCurve() {
  BuilderDef b{"flipCurve", "Flip", "Curves", "Pick a curve: reverse its direction (which end is the start)"};
  b.params = {ref("curve", "Curve", Kind::Curve)};
  b.defaults = {{"curve", std::string()}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = curveIn(c, n, "curve", err);
    if (!in) return fail("pick a curve (" + err + ")");
    std::vector<V3> p(in->curve->pts.rbegin(), in->curve->pts.rend());
    return curveOutput(p, in->curve->closed, in->curve->normal ? -*in->curve->normal : V3{0, 0, -1});
  };
  return b;
}

}  // namespace facet
