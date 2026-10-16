// Curves (Matrix "Curves"): the starting point for pendants, necklaces, earrings, bangles: anything not a ring.
#include <sstream>

#include "builder_util.h"

namespace facet {
using namespace bu;

namespace {
BuilderDef planarCurve(std::string type, std::string label, std::string prompt, std::vector<ParamDef> own, std::map<std::string, Value> defs,
                       std::function<std::pair<std::vector<V2>, bool>(const Node&)> shape) {
  BuilderDef b{type, label, "Curves", prompt};
  b.params = planeParams();
  b.params.insert(b.params.end(), own.begin(), own.end());
  b.defaults = planeDefaults();
  b.defaults.insert(defs.begin(), defs.end());
  b.out = Kind::Curve;
  b.build = [shape](const Node& n, Ctx&) {
    auto [pts2, closed] = shape(n);
    Frame f = planeFrom(n);
    std::vector<V3> pts;
    for (auto& q : pts2) pts.push_back(f.apply({q.x, q.y, 0}));
    return curveOutput(std::move(pts), closed, f.z);
  };
  return b;
}
std::vector<V2> ellipse(double a, double b, int n = 360) {
  std::vector<V2> p;
  for (int i = 0; i < n; i++) { double t = 2 * PI * i / n; p.push_back({a * std::cos(t), b * std::sin(t)}); }
  return p;
}
}  // namespace

BuilderDef circleCurve() {
  return planarCurve("circle", "Circle", "A circle in the chosen plane", {num("d", "Diameter", 0.2, 600, 0.05, "mm")}, {{"d", 20.0}},
                     [](const Node& n) { return std::pair{ellipse(n.num("d") / 2, n.num("d") / 2), true}; });
}
BuilderDef ellipseCurve() {
  return planarCurve("ellipse", "Ellipse", "Ovals, necklace outlines, bangle shapes", {num("w", "Width", 0.2, 600, 0.05, "mm"), num("h", "Height", 0.2, 600, 0.05, "mm")},
                     {{"w", 30.0}, {"h", 20.0}}, [](const Node& n) { return std::pair{ellipse(n.num("w") / 2, n.num("h") / 2), true}; });
}
BuilderDef rectCurve() {
  return planarCurve("rectangle", "Rectangle", "Rectangles with optional rounded corners",
                     {num("w", "Width", 0.2, 600, 0.05, "mm"), num("h", "Height", 0.2, 600, 0.05, "mm"), num("r", "Corner radius", 0, 100, 0.05, "mm")},
                     {{"w", 20.0}, {"h", 12.0}, {"r", 2.0}}, [](const Node& n) {
                       double w = n.num("w") / 2, h = n.num("h") / 2, r = std::min({n.num("r"), w, h});
                       std::vector<V2> p;
                       V2 c[4] = {{w - r, h - r}, {-w + r, h - r}, {-w + r, -h + r}, {w - r, -h + r}};
                       for (int k = 0; k < 4; k++)
                         for (int i = 0; i <= 12; i++) {
                           double a = (k * 90 + i * 7.5) * DEG;
                           p.push_back({c[k].x + r * std::cos(a), c[k].y + r * std::sin(a)});
                           if (r <= 0) break;
                         }
                       return std::pair{p, true};
                     });
}
BuilderDef polygonCurve() {
  return planarCurve("polygon", "Polygon", "Regular polygon (hexagon frames, octagon halos…)",
                     {num("sides", "Sides", 3, 24, 1), num("d", "Diameter", 0.2, 600, 0.05, "mm"), num("rot", "Rotation", -180, 180, 1, "°")},
                     {{"sides", 6.0}, {"d", 20.0}, {"rot", 0.0}}, [](const Node& n) {
                       int k = int(n.num("sides"));
                       std::vector<V2> p;
                       for (int i = 0; i < k; i++) { double a = (n.num("rot") + 90 + 360.0 * i / k) * DEG; p.push_back({n.num("d") / 2 * std::cos(a), n.num("d") / 2 * std::sin(a)}); }
                       return std::pair{resample(p, k * 24), true};
                     });
}
BuilderDef arcCurve() {
  return planarCurve("arc", "Arc", "Part of a circle: bangles, open hoops, crescents",
                     {num("d", "Diameter", 0.2, 600, 0.05, "mm"), num("a0", "Start angle", -360, 360, 1, "°"), num("a1", "End angle", -360, 360, 1, "°")},
                     {{"d", 30.0}, {"a0", 0.0}, {"a1", 180.0}}, [](const Node& n) {
                       std::vector<V2> p;
                       int k = 180;
                       for (int i = 0; i <= k; i++) { double a = lerp(n.num("a0"), n.num("a1"), double(i) / k) * DEG; p.push_back({n.num("d") / 2 * std::cos(a), n.num("d") / 2 * std::sin(a)}); }
                       return std::pair{p, false};
                     });
}
BuilderDef lineCurve() {
  return planarCurve("line", "Line", "Straight line (bars, drops, posts)", {num("length", "Length", 0.1, 600, 0.05, "mm"), num("angle", "Angle", -180, 180, 1, "°")},
                     {{"length", 20.0}, {"angle", 90.0}}, [](const Node& n) {
                       double a = n.num("angle") * DEG, h = n.num("length") / 2;
                       std::vector<V2> p;
                       for (int i = 0; i <= 40; i++) { double t = -h + 2 * h * i / 40; p.push_back({t * std::cos(a), t * std::sin(a)}); }
                       return std::pair{p, false};
                     });
}
BuilderDef splineCurve() {
  BuilderDef b = planarCurve("spline", "Freeform Curve", "Type control points as x y pairs separated by ; (smooth curve through them)",
                             {ParamDef{"points", "Points (x y; x y; …)", PKind::Text}, flag("closed", "Closed")},
                             {{"points", std::string("0 0; 8 6; 16 0; 24 6")}, {"closed", false}}, [](const Node& n) {
                               std::vector<V2> cp;
                               std::stringstream ss(n.str("points"));
                               for (std::string item; cp.size() < kMaxPoints && std::getline(ss, item, ';');) {  // typed: extra points are ignored
                                 std::stringstream is(item);
                                 double x, y;
                                 if (is >> x >> y) cp.push_back({x, y});
                               }
                               bool closed = n.flag("closed");
                               std::vector<V2> p;
                               if (cp.size() < 2) return std::pair{cp, closed};
                               // centripetal-ish Catmull-Rom through every point
                               size_t m = cp.size(), segs = closed ? m : m - 1;
                               auto P = [&](long i) { return closed ? cp[(i % long(m) + m) % m] : cp[std::clamp<long>(i, 0, long(m) - 1)]; };
                               for (size_t i = 0; i < segs; i++)
                                 for (int k = 0; k < 24; k++) {
                                   double t = k / 24.0, t2 = t * t, t3 = t2 * t;
                                   V2 a = P(long(i) - 1), b0 = P(long(i)), c0 = P(long(i) + 1), d = P(long(i) + 2);
                                   auto cr = [&](double pa, double pb, double pc, double pd) { return 0.5 * (2 * pb + (-pa + pc) * t + (2 * pa - 5 * pb + 4 * pc - pd) * t2 + (-pa + 3 * pb - 3 * pc + pd) * t3); };
                                   p.push_back({cr(a.x, b0.x, c0.x, d.x), cr(a.y, b0.y, c0.y, d.y)});
                                 }
                               if (!closed) p.push_back(cp.back());
                               return std::pair{p, closed};
                             });
  return b;
}

BuilderDef offsetCurve() {
  BuilderDef b{"offsetCurve", "Offset Curve", "Curves", "Pick a closed curve; makes a parallel curve outside (+) or inside (−)"};
  b.params = {ref("curve", "Closed curve", Kind::Curve, false, true), num("dist", "Distance", -50, 50, 0.05, "mm"),
              pick("corners", "Corners", {{"round", "Round"}, {"sharp", "Sharp"}, {"bevel", "Bevel"}})};
  b.defaults = {{"curve", std::string()}, {"dist", 1.0}, {"corners", std::string("round")}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    if (!cv.closed) return fail("offset needs a closed curve");
    // local 2D basis in the curve's plane
    V3 z = cv.normal.value_or(V3{0, 0, 1}), x = norm(std::fabs(z.z) < 0.9 ? cross({0, 0, 1}, z) : cross({0, 1, 0}, z)), y = cross(z, x);
    Frame f{cv.centroid, x, y, z};
    std::vector<V2> poly;
    for (auto& p : cv.pts) { V3 d = p - cv.centroid; poly.push_back({dot(d, x), dot(d, y)}); }
    auto jt = n.str("corners") == "sharp" ? CrossSection::JoinType::Miter : n.str("corners") == "bevel" ? CrossSection::JoinType::Square : CrossSection::JoinType::Round;
    auto polys = outlineSection(poly).Offset(n.num("dist"), jt, 4, 128).ToPolygons();
    if (polys.empty()) return fail("offset collapsed the curve");
    std::vector<V3> pts;
    for (auto& q : polys[0]) pts.push_back(f.apply({q.x, q.y, 0}));
    return curveOutput(std::move(pts), true, z);
  };
  return b;
}

}  // namespace facet
