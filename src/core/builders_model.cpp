// Free modelling: the designer draws and builds; nothing is pre-decided.
// Drawn curves, Extrude, Revolve, Loft, Ring from Curve, Custom Gem, Gems on Surface, Auto Pavé,
// Pavé Beads, Gem/Channel Cutters.
#include <sstream>

#include "builder_util.h"

namespace facet {
using namespace bu;

namespace {

std::vector<V3> parsePoints3(const std::string& txt, std::vector<V3>* normals = nullptr) {
  std::vector<V3> pts;
  std::stringstream ss(txt);
  for (std::string item; pts.size() <= kMaxPoints && std::getline(ss, item, ';');) {  // one past the limit: callers refuse it
    std::stringstream is(item);
    double x, y, z;
    if (!(is >> x >> y >> z)) continue;
    pts.push_back({x, y, z});
    double nx, ny, nz;
    if (normals) normals->push_back(is >> nx >> ny >> nz ? norm(V3{nx, ny, nz}) : V3{0, 0, 1});
  }
  return pts;
}

/** 2D basis in a planar curve's plane (origin = centroid). */
Frame curvePlane(const Curve& c) {
  V3 z = c.normal.value_or(V3{0, 0, 1});
  V3 x = norm(std::fabs(z.z) < 0.9 ? cross({0, 0, 1}, z) : cross({0, 1, 0}, z));
  if (std::fabs(z.y) > 0.9) x = {1, 0, 0};
  return {c.centroid, x, cross(z, x), z};
}
std::vector<V2> to2D(const Curve& c, const Frame& f) {
  std::vector<V2> o;
  for (auto& p : c.pts) { V3 d = p - f.o; o.push_back({dot(d, f.x), dot(d, f.y)}); }
  return o;
}

/** Ray vs triangle mesh: nearest hit (both directions allowed when twoSided). */
bool raycast(const Mesh& m, V3 o, V3 d, V3& hit, V3& nrm, bool twoSided) {
  double best = 1e18;
  bool any = false;
  for (size_t t = 0; t < m.tri.size(); t += 3) {
    auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
    V3 v0 = P(m.tri[t]), e1 = P(m.tri[t + 1]) - v0, e2 = P(m.tri[t + 2]) - v0, pv = cross(d, e2);
    double det = dot(e1, pv);
    if (std::fabs(det) < 1e-14) continue;
    V3 tv = o - v0;
    double u = dot(tv, pv) / det;
    if (u < 0 || u > 1) continue;
    V3 qv = cross(tv, e1);
    double v = dot(d, qv) / det;
    if (v < 0 || u + v > 1) continue;
    double tt = dot(e2, qv) / det;
    if ((tt > 0 || twoSided) && std::fabs(tt) < best) { best = std::fabs(tt); hit = o + d * tt; nrm = norm(cross(e1, e2)); any = true; }
  }
  return any;
}

/** Gem frame sitting on a surface point with outward normal n. */
Frame frameOn(V3 p, V3 n, double spin) {
  V3 x = norm(std::fabs(n.z) < 0.95 ? cross({0, 0, 1}, n) : cross({0, 1, 0}, n));
  Frame f{p, x, cross(n, x), n};
  return f.spin(spin);
}

std::vector<ParamDef> placementParams() {
  return {pick("place", "Placement", {{"table", "Table at surface"}, {"girdle", "Girdle at surface"}, {"culet", "Culet at surface"}}),
          num("offset", "Placement offset", -10, 10, 0.01, "mm", "+ raises the stone, − sinks it"), num("rotation", "Rotation", -180, 180, 1, "°"),
          flag("autoSeat", "Cut seats in metal")};
}
std::map<std::string, Value> placementDefaults() { return {{"place", std::string("table")}, {"offset", -0.05}, {"rotation", 0.0}, {"autoSeat", true}}; }
double placementShift(const Node& n, const GemTemplate& t) {
  std::string p = n.str("place");
  return (p == "culet" ? t.pav + t.girdle / 2 : p == "table" ? -(t.crown + t.girdle / 2) : 0) + n.num("offset");
}

}  // namespace

BuilderDef drawnCurve() {
  BuilderDef b{"drawnCurve", "Curve", "Curves", "Click points in the viewport (Enter to finish). Edit the points here any time."};
  b.params = {ParamDef{"points", "Points (x y z; …)", PKind::Text}, pick("style", "Type", {{"interp", "Smooth (through points)"}, {"poly", "Polyline (straight)"}}), flag("closed", "Closed")};
  b.defaults = {{"points", std::string("0 0 0; 10 5 0; 20 0 0")}, {"style", std::string("interp")}, {"closed", false}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx&) {
    auto cp = parsePoints3(n.str("points"));
    if (cp.size() > kMaxPoints) return fail("more than " + std::to_string(kMaxPoints) + " points");
    bool closed = n.flag("closed") && cp.size() > 2;
    if (cp.size() < 2) return fail("needs at least 2 points");
    std::vector<V3> p;
    if (n.str("style") == "poly") {
      for (size_t i = 0; i < cp.size(); i++) {
        V3 a = cp[i], c = cp[(i + 1) % cp.size()];
        if (!closed && i + 1 == cp.size()) { p.push_back(a); break; }
        for (int k = 0; k < 16; k++) p.push_back(a + (c - a) * (k / 16.0));
      }
    } else {
      size_t m = cp.size(), segs = closed ? m : m - 1;
      auto P = [&](long i) { return closed ? cp[(i % long(m) + m) % m] : cp[std::clamp<long>(i, 0, long(m) - 1)]; };
      for (size_t i = 0; i < segs; i++)
        for (int k = 0; k < 24; k++) {
          double t = k / 24.0, t2 = t * t, t3 = t2 * t;
          V3 a = P(long(i) - 1), b0 = P(long(i)), c0 = P(long(i) + 1), d = P(long(i) + 2);
          p.push_back((b0 * 2 + (c0 - a) * t + (a * 2 - b0 * 5 + c0 * 4 - d) * t2 + (b0 * 3 - a - c0 * 3 + d) * t3) * 0.5);
        }
      if (!closed) p.push_back(cp.back());
    }
    Output o = curveOutput(p, closed, V3{0, 0, 0});
    if (o.curve) { auto c = std::make_shared<Curve>(p, closed); o.curve = c; o.lines.clear(); c->lines(o.lines); }
    for (auto& q : cp) {  // control points as small crosses
      const float s = 0.25f;
      o.lines.insert(o.lines.end(), {float(q.x - s), float(q.y), float(q.z), float(q.x + s), float(q.y), float(q.z), float(q.x), float(q.y - s), float(q.z), float(q.x), float(q.y + s), float(q.z)});
    }
    return o;
  };
  return b;
}

BuilderDef extrude() {
  BuilderDef b{"extrude", "Extrude", "Surfaces", "Pick a curve: closed → solid plate (pendant shapes, charms); open → wall of given thickness"};
  b.params = {ref("curve", "Curve", Kind::Curve), num("height", "Height", -100, 100, 0.05, "mm"), flag("both", "Both sides (centred)"),
              when(num("thick", "Wall thickness", 0.1, 20, 0.05, "mm", "For open curves"), ""), num("taper", "Top scale", 0.1, 3, 0.01, "", "1 = straight, <1 = tapered"),
              metalParam()};
  b.defaults = {{"curve", std::string()}, {"height", 1.5}, {"both", false}, {"thick", 0.8}, {"taper", 1.0}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    Frame f = curvePlane(cv);
    std::vector<V2> poly = to2D(cv, f);
    if (!cv.closed) {  // ribbon: offset both sides of the open path
      std::vector<V2> left, right;
      double h = n.num("thick") / 2;
      for (size_t i = 0; i < poly.size(); i++) {
        V2 a = poly[i ? i - 1 : 0], b2 = poly[std::min(i + 1, poly.size() - 1)];
        double dx = b2.x - a.x, dy = b2.y - a.y, l = std::hypot(dx, dy) + 1e-12;
        left.push_back({poly[i].x - dy / l * h, poly[i].y + dx / l * h});
        right.push_back({poly[i].x + dy / l * h, poly[i].y - dx / l * h});
      }
      poly = left;
      poly.insert(poly.end(), right.rbegin(), right.rend());
    }
    auto cs = outlineSection(poly);
    double H = n.num("height"), tp = n.num("taper");
    if (std::fabs(H) < 1e-3) return fail("height is zero");
    Manifold m = Manifold::Extrude(cs.ToPolygons(), std::fabs(H), 0, 0, {tp, tp});
    if (H < 0) m = m.Mirror({0, 0, 1});
    if (n.flag("both")) m = m.Translate({0, 0, -H / 2});
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = transform(fromManifold(m), f);
    return o;
  };
  return b;
}

BuilderDef revolve() {
  BuilderDef b{"revolve", "Revolve", "Surfaces", "Pick a profile curve: spun around an axis (beads, domes, cups, band profiles, finials)"};
  b.params = {ref("curve", "Profile curve", Kind::Curve), pick("axis", "Axis", {{"z", "Z (vertical)"}, {"y", "Y"}, {"x", "X"}}), num("angle", "Angle", 1, 360, 1, "°"),
              num("segments", "Smoothness", 16, 256, 1), metalParam()};
  b.defaults = {{"curve", std::string()}, {"axis", std::string("z")}, {"angle", 360.0}, {"segments", 128.0}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a profile curve (" + err + ")");
    const std::string ax = n.str("axis");
    auto radial = [&](V3 p) { return ax == "z" ? V2{std::hypot(p.x, p.y), p.z} : ax == "y" ? V2{std::hypot(p.x, p.z), p.y} : V2{std::hypot(p.y, p.z), p.x}; };
    std::vector<V2> poly;
    for (auto& p : in->curve->pts) poly.push_back(radial(p));
    if (!in->curve->closed) { poly.insert(poly.begin(), V2{0, poly.front().y}); poly.push_back({0, poly.back().y}); }  // close to the axis
    manifold::SimplePolygon sp;
    for (auto& q : poly) sp.push_back({q.x, q.y});
    CrossSection cs(manifold::Polygons{sp}, CrossSection::FillRule::NonZero);
    Manifold m = Manifold::Revolve(cs.ToPolygons(), int(n.num("segments")), n.num("angle"));  // around Z, profile (r, z)
    if (ax == "y") m = m.Rotate(-90, 0, 0);
    if (ax == "x") m = m.Rotate(0, 90, 0);
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(m);
    return o;
  };
  return b;
}

BuilderDef loftOp() {
  BuilderDef b{"loft", "Loft", "Surfaces", "Pick 2+ closed curves in order: a solid that flows through them (bails, cones, settings, organic forms)"};
  b.params = {ref("curves", "Closed curves (in order)", Kind::Curve, true, true), metalParam()};
  b.defaults = {{"curves", std::string()}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    std::vector<std::vector<V3>> rings;
    for (auto& id : n.list("curves")) {
      auto in = c.input(id, Kind::Curve, err);
      if (!in) return fail("a curve input is broken (" + err + ")");
      if (!in->curve->closed) return fail("loft needs closed curves");
      std::vector<V3> r;
      const int N = 128;
      for (int i = 0; i < N; i++) r.push_back(in->curve->at(double(i) / N));
      if (!rings.empty()) {  // align start + direction with the previous ring to avoid twisting
        const auto& prev = rings.back();
        size_t best = 0;
        double bd = 1e18;
        for (size_t i = 0; i < r.size(); i++) if (double d = len(r[i] - prev[0]); d < bd) { bd = d; best = i; }
        std::rotate(r.begin(), r.begin() + long(best), r.end());
        if (len(r[1] - prev[1]) > len(r.back() - prev[1])) { std::reverse(r.begin() + 1, r.end()); }
      }
      rings.push_back(std::move(r));
    }
    if (rings.size() < 2) return fail("pick at least 2 closed curves");
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(toManifold(loft(rings, false)));
    return o;
  };
  return b;
}

BuilderDef ringFromCurve() {
  BuilderDef b{"ringFromCurve", "Ring from Curve", "Ring", "Pick any closed curve (circle, oval, freeform): a ring band with your profile, width and thickness"};
  b.params = {ref("curve", "Closed curve", Kind::Curve, false, true), pick("profile", "Profile", opts(profiles())),
              num("topW", "Top width", 0.5, 40, 0.05, "mm"), num("botW", "Bottom width", 0.5, 40, 0.05, "mm"),
              num("topT", "Top thickness", 0.3, 15, 0.05, "mm"), num("botT", "Bottom thickness", 0.3, 15, 0.05, "mm"),
              num("topU", "Top position", -1, 1, 0.005, "", "Auto finds the curve's highest point; adjust to move the top"),
              flag("inward", "Grow inward", "Thickness goes inside the curve instead of outside"), metalParam()};
  b.defaults = {{"curve", std::string()}, {"profile", std::string("comfort")}, {"topW", 2.6}, {"botW", 2.0}, {"topT", 1.9}, {"botT", 1.5}, {"topU", 0.0}, {"inward", false}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a closed curve (" + err + ")");
    const Curve& cv = *in->curve;
    if (!cv.closed) return fail("needs a closed curve");
    V3 up = std::fabs(cv.normal.value_or(V3{0, 0, 1}).z) > 0.9 ? V3{0, 1, 0} : V3{0, 0, 1};
    double top = 0, best = -1e18;
    for (int i = 0; i < 720; i++) if (double h = dot(cv.at(i / 720.0), up); h > best) { best = h; top = i / 720.0; }
    top += n.num("topU");
    const int N = std::clamp(int(cv.length / 0.15), 180, 720);
    const auto& prof = resampledProfile(n.str("profile"));
    const double sgn = n.flag("inward") ? -1 : 1;
    std::vector<std::vector<V3>> rings;
    for (int i = 0; i < N; i++) {
      double u = double(i) / N, s = (1 + std::cos(2 * PI * (u - top))) / 2, e = smooth(s);
      double w = lerp(n.num("botW"), n.num("topW"), e), t = lerp(n.num("botT"), n.num("topT"), e);
      Frame f = cv.frame(u);
      std::vector<V3> ring;
      for (auto& q : prof) ring.push_back(f.apply({0, q.x * w, sgn * q.y * t}));
      rings.push_back(std::move(ring));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.curve = in->curve;  // its rail: the Viewport Control Handles sit on it
    o.solid = fromManifold(toManifold(loft(rings, true)));
    return o;
  };
  return b;
}

BuilderDef customGem() {
  BuilderDef b{"customGem", "Custom Gem", "Gems", "Pick any closed curve: a gem with exactly that girdle outline (any cut style)"};
  b.params = {ref("curve", "Closed girdle curve", Kind::Curve, false, true)};
  for (auto& p : gemParams()) if (p.key != "shape" && p.key != "L" && p.key != "W") b.params.push_back(p);
  b.params.push_back(num("lift", "Lift off curve", -20, 20, 0.05, "mm", "Move the girdle along the curve's plane normal"));
  b.params.push_back(flag("autoSeat", "Cut seat in metal"));
  b.defaults = gemDefaults();
  b.defaults["cut"] = std::string("brilliant");
  b.defaults.insert({{"curve", std::string()}, {"lift", 0.0}, {"autoSeat", true}});
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a closed curve (" + err + ")");
    if (!in->curve->closed) return fail("needs a closed curve");
    Frame f = curvePlane(*in->curve);
    auto outline = std::make_shared<std::vector<V2>>(resample(to2D(*in->curve, f), 160));
    GemSpec s = specFrom(n);
    s.shape = "round";
    if (s.cut == "diamond") s.cut = "brilliant";
    s.custom = outline;
    char k[64];
    size_t h = 0;
    for (auto& q : *outline) h = h * 31 + std::hash<long long>()((long long)(q.x * 1000)) * 7 + std::hash<long long>()((long long)(q.y * 1000));
    std::snprintf(k, sizeof k, "c%zx", h);
    s.customKey = k;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& q : *outline) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    s.W = x1 - x0; s.L = y1 - y0;
    f.o = f.o + f.z * n.num("lift");
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    o.gems.push_back({s, f, 0});
    return o;
  };
  return b;
}

// MatrixGold 3.10 Scanned Gem Converter: a scanned stone (any mesh) → a real gem on the same girdle outline
static std::vector<V2> hull2(std::vector<V2> p) {  // Andrew's monotone chain, CCW
  std::sort(p.begin(), p.end(), [](V2 a, V2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
  if (p.size() < 3) return p;
  std::vector<V2> h(2 * p.size());
  size_t k = 0;
  auto crossz = [](V2 o, V2 a, V2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
  for (size_t i = 0; i < p.size(); i++) { while (k >= 2 && crossz(h[k - 2], h[k - 1], p[i]) <= 0) k--; h[k++] = p[i]; }
  for (size_t i = p.size() - 1, t = k + 1; i > 0; i--) { while (k >= t && crossz(h[k - 2], h[k - 1], p[i - 1]) <= 0) k--; h[k++] = p[i - 1]; }
  h.resize(k - 1);
  return h;
}
BuilderDef gemFromScan() {
  BuilderDef b{"gemFromScan", "Scanned Gem", "Gems", "Pick a scanned stone (an imported mesh): a gem with its girdle outline and proportions, ready to set"};
  b.params = {ref("mesh", "Scanned stone", Kind::Solid)};
  for (auto& p : gemParams()) if (p.key != "shape" && p.key != "L" && p.key != "W" && p.key != "depth" && p.key != "taper") b.params.push_back(p);
  b.params.push_back(flag("flip", "Table the other way", "If the scan's table came out underneath"));
  b.params.push_back(flag("autoSeat", "Cut seat in metal"));
  b.defaults = gemDefaults();
  b.defaults["cut"] = std::string("brilliant");
  b.defaults.insert({{"mesh", std::string()}, {"flip", false}, {"autoSeat", true}});
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("mesh"), Kind::Solid, err);
    if (!in) return fail("pick an imported scan (" + err + ")");
    const auto& pos = in->solid.pos;
    const size_t N = pos.size() / 3;
    if (N < 12) return fail("the mesh has too few points to be a stone");
    // axes: the scan's principal directions; a gem is flattest along its depth
    V3 cen{0, 0, 0};
    for (size_t i = 0; i < N; i++) cen = cen + V3{pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]};
    cen = cen * (1.0 / N);
    double C[3][3] = {};
    for (size_t i = 0; i < N; i++) {
      const double d[3] = {pos[i * 3] - cen.x, pos[i * 3 + 1] - cen.y, pos[i * 3 + 2] - cen.z};
      for (int r = 0; r < 3; r++) for (int q = 0; q < 3; q++) C[r][q] += d[r] * d[q];
    }
    double V[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int sweep = 0; sweep < 50; sweep++)  // Jacobi: rotate the largest off-diagonal to zero
      for (int pI = 0; pI < 3; pI++)
        for (int qI = pI + 1; qI < 3; qI++) {
          if (std::fabs(C[pI][qI]) < 1e-12) continue;
          const double th = 0.5 * std::atan2(2 * C[pI][qI], C[qI][qI] - C[pI][pI]), cs = std::cos(th), sn = std::sin(th);
          for (int k = 0; k < 3; k++) { const double a = C[k][pI], bq = C[k][qI]; C[k][pI] = cs * a - sn * bq; C[k][qI] = sn * a + cs * bq; }
          for (int k = 0; k < 3; k++) { const double a = C[pI][k], bq = C[qI][k]; C[pI][k] = cs * a - sn * bq; C[qI][k] = sn * a + cs * bq; }
          for (int k = 0; k < 3; k++) { const double a = V[k][pI], bq = V[k][qI]; V[k][pI] = cs * a - sn * bq; V[k][qI] = sn * a + cs * bq; }
        }
    int zi = 0;
    for (int k = 1; k < 3; k++) if (C[k][k] < C[zi][zi]) zi = k;
    V3 z{V[0][zi], V[1][zi], V[2][zi]};
    int li = zi == 0 ? 1 : 0;  // the longest direction becomes the stone's length (local Y), as for every Facet gem
    for (int k = 0; k < 3; k++) if (k != zi && C[k][k] > C[li][li]) li = k;
    V3 yl{V[0][li], V[1][li], V[2][li]};
    yl = norm(yl - z * dot(yl, z));
    V3 x = cross(yl, z);
    // the table side is the flatter, smaller end: more points sit near the extreme along +z when the table is there
    double zMin = 1e18, zMax = -1e18;
    std::vector<double> h(N);
    for (size_t i = 0; i < N; i++) { h[i] = dot(V3{pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]} - cen, z); zMin = std::min(zMin, h[i]); zMax = std::max(zMax, h[i]); }
    const double span = zMax - zMin;
    if (span < 1e-6) return fail("the mesh is flat: not a stone");
    // girdle: where the stone is widest
    const int slabs = 40;
    std::vector<double> width(slabs, 0);
    std::vector<std::vector<V2>> slabPts(slabs);
    V3 y = cross(z, x);
    for (size_t i = 0; i < N; i++) {
      const int s = std::clamp(int((h[i] - zMin) / span * slabs), 0, slabs - 1);
      const V3 d = V3{pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]} - cen;
      slabPts[size_t(s)].push_back({dot(d, x), dot(d, y)});
    }
    for (int s = 0; s < slabs; s++) for (auto& q : slabPts[size_t(s)]) width[size_t(s)] = std::max(width[size_t(s)], std::hypot(q.x, q.y));
    int gs = 0;
    for (int s = 1; s < slabs; s++) if (width[size_t(s)] > width[size_t(gs)]) gs = s;
    const double gz = zMin + (gs + 0.5) / slabs * span;
    // the table is on the shorter side of the girdle (crown < pavilion)
    bool up = (zMax - gz) < (gz - zMin);
    if (n.flag("flip")) up = !up;
    if (!up) { z = -z; x = -x; }  // keep the frame right-handed (y stays along the length)
    y = cross(z, x);
    std::vector<V2> all;
    for (size_t i = 0; i < N; i++) { const V3 d = V3{pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]} - cen; all.push_back({dot(d, x), dot(d, y)}); }
    std::vector<V2> outline = hull2(all);
    if (outline.size() < 3) return fail("could not find the girdle outline");
    V2 oc{0, 0};
    for (auto& q : outline) oc = {oc.x + q.x / outline.size(), oc.y + q.y / outline.size()};
    for (auto& q : outline) q = {q.x - oc.x, q.y - oc.y};
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& q : outline) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    GemSpec s = specFrom(n);
    s.shape = "round";
    if (s.cut == "diamond") s.cut = "brilliant";
    s.W = x1 - x0;
    s.L = y1 - y0;
    s.depth = std::clamp(span / std::max(1e-6, std::min(s.W, s.L)) * 100, 15.0, 120.0);  // measured total depth
    if (!n.flag("detail")) {
      const double crownH = up ? zMax - gz : gz - zMin;
      s.crown = std::clamp(crownH / std::min(s.W, s.L) * 100, 5.0, 40.0);  // measured crown height
    }
    s.custom = std::make_shared<std::vector<V2>>(resample(outline, 160));
    char k[64];
    size_t hsh = 0;
    for (auto& q : *s.custom) hsh = hsh * 31 + std::hash<long long>()((long long)(q.x * 1000)) * 7 + std::hash<long long>()((long long)(q.y * 1000));
    std::snprintf(k, sizeof k, "s%zx", hsh);
    s.customKey = k;
    // girdle centre: gz was measured along the scan's original axis, which z may now point against
    const Frame f{cen + x * oc.x + y * oc.y + z * (up ? gz : -gz), x, y, z};
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    o.gems.push_back({s, f, 0});
    o.owns.insert(n.str("mesh"));  // the scan is replaced by the stone (hidden, kept in history)
    return o;
  };
  return b;
}

BuilderDef gemsOnSurface() {
  BuilderDef b{"gemsOnSurface", "Gems on Surface", "Pavé", "Click on any metal to drop stones exactly where you want (Enter to finish). Each click adds one."};
  b.params = {ParamDef{"points", "Points (x y z nx ny nz; …)", PKind::Text}};
  for (auto& p : gemParams()) b.params.push_back(p);
  for (auto& p : placementParams()) b.params.push_back(p);
  b.defaults = gemDefaults();
  b.defaults["L"] = 1.5;
  b.defaults["W"] = 1.5;
  for (auto& [k, v] : placementDefaults()) b.defaults[k] = v;
  b.defaults["points"] = std::string();
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx&) {
    std::vector<V3> normals;
    auto pts = parsePoints3(n.str("points"), &normals);
    if (pts.empty()) return fail("click on the metal to place stones");
    if (pts.size() > kMaxPoints) return fail("more than " + std::to_string(kMaxPoints) + " stones");
    GemSpec s = specFrom(n);
    const GemTemplate& t = gemTemplate(s);
    double shift = placementShift(n, t);
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    for (size_t i = 0; i < pts.size(); i++) {
      Frame f = frameOn(pts[i], normals[i], n.num("rotation"));
      f.o = f.o + f.z * shift;
      o.gems.push_back({s, f, std::fabs(shift)});
    }
    return o;
  };
  return b;
}

BuilderDef autoPave() {
  BuilderDef b{"autoPave", "Auto Pavé", "Pavé", "Pick the metal and a closed region curve drawn over it: fills the region with a packed pavé of stones"};
  b.params = {ref("target", "Metal surface", Kind::Solid), ref("region", "Closed region curve", Kind::Curve, false, true)};
  for (auto& p : gemParams()) b.params.push_back(p);
  for (auto& p : std::vector<ParamDef>{pick("pattern", "Pattern", {{"hex", "Hexagonal (pavé)"}, {"grid", "Square grid"}}), num("gap", "Gap", 0, 2, 0.01, "mm"),
                                       num("margin", "Border margin", 0, 5, 0.05, "mm"), num("angle", "Pattern angle", -90, 90, 1, "°")})
    b.params.push_back(p);
  for (auto& p : placementParams()) b.params.push_back(p);
  b.defaults = gemDefaults();
  b.defaults["L"] = 1.2;
  b.defaults["W"] = 1.2;
  for (auto& [k, v] : placementDefaults()) b.defaults[k] = v;
  b.defaults.insert({{"target", std::string()}, {"region", std::string()}, {"pattern", std::string("hex")}, {"gap", 0.15}, {"margin", 0.2}, {"angle", 0.0}});
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto tgt = c.input(n.str("target"), Kind::Solid, err);
    if (!tgt) return fail("pick the metal to pavé (" + err + ")");
    auto reg = c.input(n.str("region"), Kind::Curve, err);
    if (!reg) return fail("draw a closed region curve over the metal (" + err + ")");
    if (!reg->curve->closed) return fail("region curve must be closed");
    Frame f = curvePlane(*reg->curve);
    auto poly = to2D(*reg->curve, f);
    GemSpec s = specFrom(n);
    const GemTemplate& t = gemTemplate(s);
    const double pitch = s.W + n.num("gap"), shift = placementShift(n, t);
    auto inside = [&](V2 q) {
      bool in = false;
      for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
        if ((poly[i].y > q.y) != (poly[j].y > q.y) && q.x < (poly[j].x - poly[i].x) * (q.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x) in = !in;
      if (!in) return false;
      double clear = s.W / 2 + n.num("margin");
      for (size_t i = 0; i < poly.size(); i++) {  // keep away from the edge
        V2 a = poly[i], b2 = poly[(i + 1) % poly.size()];
        double ex = b2.x - a.x, ey = b2.y - a.y, l2 = ex * ex + ey * ey;
        double tt = l2 > 0 ? std::clamp(((q.x - a.x) * ex + (q.y - a.y) * ey) / l2, 0.0, 1.0) : 0;
        if (std::hypot(q.x - a.x - ex * tt, q.y - a.y - ey * tt) < clear) return false;
      }
      return true;
    };
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& q : poly) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    const bool hex = n.str("pattern") == "hex";
    const double dy = hex ? pitch * std::sqrt(3.0) / 2 : pitch, ang = n.num("angle") * DEG, R = std::hypot(x1 - x0, y1 - y0);
    const V2 mid{(x0 + x1) / 2, (y0 + y1) / 2};
    if ((2 * R / pitch + 1) * (2 * R / dy + 1) > 4e6) return fail("the region is too large for stones this small");
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    int row = 0;
    for (double v = -R; v <= R; v += dy, row++)
      for (double u = -R + (hex && (row % 2) ? pitch / 2 : 0); u <= R; u += pitch) {
        V2 q{mid.x + u * std::cos(ang) - v * std::sin(ang), mid.y + u * std::sin(ang) + v * std::cos(ang)};
        if (!inside(q)) continue;
        V3 hit, nrm;
        if (!raycast(tgt->solid, f.apply({q.x, q.y, 0}), f.z, hit, nrm, true)) continue;
        if (dot(nrm, f.z) < 0) nrm = -nrm;  // face the stone toward the drawing side
        Frame g = frameOn(hit, nrm, n.num("rotation"));
        g.o = g.o + g.z * shift;
        o.gems.push_back({s, g, std::fabs(shift)});
        if (o.gems.size() > 3000) return fail("too many stones: enlarge them or shrink the region");
      }
    if (o.gems.empty()) return fail("no stones fit: check the region lies over the metal");
    return o;
  };
  return b;
}

BuilderDef paveBeads() {
  BuilderDef b{"paveBeads", "Pavé Prongs", "Pavé", "Pick a pavé group: a bead/prong in every gap between three stones (and between pairs at the edges)"};
  b.params = {ref("gems", "Gems", Kind::Gems), num("dia", "Bead Ø", 0.2, 1.5, 0.05, "mm"), num("above", "Height above girdle", 0, 2, 0.05, "mm"),
              num("below", "Depth below girdle", 0.2, 6, 0.05, "mm"), num("reach", "Neighbour distance", 1.0, 2.0, 0.05, "", "How far apart stones can be and still share a bead (× stone size)"),
              metalParam()};
  b.defaults = {{"gems", std::string()}, {"dia", 0.55}, {"above", 0.3}, {"below", 1.0}, {"reach", 1.35}, {"metal", std::string("au18w")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("gems"), Kind::Gems, err);
    if (!in) return fail("pick a group of gems (" + err + ")");
    const auto& g = in->gems;
    const size_t N = g.size();
    auto near = [&](size_t i, size_t j) { return len(g[i].frame.o - g[j].frame.o) < (g[i].spec.W + g[j].spec.W) / 2 * n.num("reach"); };
    std::vector<std::vector<size_t>> nb(N);
    for (size_t i = 0; i < N; i++) for (size_t j = i + 1; j < N; j++) if (near(i, j)) { nb[i].push_back(j); nb[j].push_back(i); }
    std::vector<Manifold> parts;
    std::set<long long> used;
    const double r = n.num("dia") / 2;
    auto bead = [&](V3 p, V3 z, double gz) {
      long long key = (long long)std::llround(p.x * 20) * 1000003LL + (long long)std::llround(p.y * 20) * 1009LL + std::llround(p.z * 20);
      if (!used.insert(key).second) return;
      V3 top = p + z * (gz + n.num("above")), bot = p - z * (gz + n.num("below"));
      parts.push_back(Manifold::Hull({Manifold::Sphere(r, 16).Translate(mv(bot)), Manifold::Sphere(r, 16).Translate(mv(top))}));
    };
    for (size_t i = 0; i < N; i++)
      for (size_t j : nb[i]) {
        if (j < i) continue;
        bool tri = false;
        for (size_t k : nb[i]) {
          if (k <= j || std::find(nb[j].begin(), nb[j].end(), k) == nb[j].end()) continue;
          tri = true;
          V3 z = norm(g[i].frame.z + g[j].frame.z + g[k].frame.z);
          bead((g[i].frame.o + g[j].frame.o + g[k].frame.o) * (1.0 / 3), z, gemTemplate(g[i].spec).girdle / 2);
        }
        if (!tri) {  // edge pair: two beads either side of the gap
          V3 mid = (g[i].frame.o + g[j].frame.o) * 0.5, z = norm(g[i].frame.z + g[j].frame.z), along = norm(g[j].frame.o - g[i].frame.o), side = norm(cross(z, along));
          double R = g[i].spec.W / 2, half = len(g[j].frame.o - g[i].frame.o) / 2, s = std::sqrt(std::max(0.0, (R + r * 0.6) * (R + r * 0.6) - half * half));
          bead(mid + side * std::max(s, R * 0.4), z, gemTemplate(g[i].spec).girdle / 2);
          bead(mid - side * std::max(s, R * 0.4), z, gemTemplate(g[i].spec).girdle / 2);
        }
      }
    if (parts.empty()) return fail("no neighbouring stones found: raise 'Neighbour distance'");
    Manifold m = Manifold::BatchBoolean(parts, manifold::OpType::Add) - cuttersFor(g, CutStyle::Hug, 4, 0, 1.0);
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(m);
    o.owns.insert(n.str("gems"));
    return o;
  };
  return b;
}

BuilderDef gemCutterOp() {
  BuilderDef b{"gemCutter", "Gem Cutter", "Cutters", "Pick gems: cutter solids (red) you can Boolean from any metal yourself"};
  b.params = {ref("gems", "Gems", Kind::Gems), pick("style", "Seat style", {{"open", "Open (straight wall up)"}, {"hug", "Follows the crown"}}),
              num("clear", "Girdle clearance", 0, 0.5, 0.01, "mm"), num("up", "Height above girdle", 0, 20, 0.05, "mm"), num("hole", "Hole depth below culet", 0, 20, 0.05, "mm")};
  b.defaults = {{"gems", std::string()}, {"style", std::string("open")}, {"clear", 0.05}, {"up", 3.0}, {"hole", 1.5}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("gems"), Kind::Gems, err);
    if (!in) return fail("pick gems (" + err + ")");
    std::vector<Manifold> parts;
    for (auto& g : in->gems) {
      double R = std::max(0.3, g.spec.W / 2);
      parts.push_back(toManifold(transform(gemCutter(g.spec, n.str("style") == "hug" ? CutStyle::Hug : CutStyle::Open, n.num("up"), n.num("hole"), 1 + n.num("clear") / R), g.frame)));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = "cutter";
    o.solid = fromManifold(Manifold::BatchBoolean(parts, manifold::OpType::Add));
    return o;
  };
  return b;
}

BuilderDef channelCutter() {
  BuilderDef b{"channelCutter", "Channel Cutter", "Cutters", "Pick a line of gems: one continuous channel cutter (red) along them"};
  b.params = {ref("gems", "Gems", Kind::Gems), num("width", "Width % of girdle", 50, 120, 1, "%"), num("up", "Height above girdle", 0, 10, 0.05, "mm"),
              num("depth", "Depth % of stone", 50, 150, 1, "%")};
  b.defaults = {{"gems", std::string()}, {"width", 100.0}, {"up", 2.0}, {"depth", 100.0}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("gems"), Kind::Gems, err);
    if (!in || in->gems.empty()) return fail("pick a line of gems (" + err + ")");
    std::vector<Manifold> pieces;
    std::vector<Manifold> blocks;
    for (auto& g : in->gems) {
      const GemTemplate& t = gemTemplate(g.spec);
      double w = g.spec.W / 2 * n.num("width") / 100, top = t.girdle / 2 + n.num("up"), bot = -(t.girdle / 2 + t.pav * n.num("depth") / 100);
      std::vector<V3> pts;
      for (double sx : {-1.0, 1.0}) for (double sy : {-1.0, 1.0}) for (double z : {top, bot}) pts.push_back(g.frame.apply({sx * w * 0.6, sy * w, z * (z < 0 && std::fabs(sx) > 0 ? 1 : 1)}));
      blocks.push_back(hull(pts));
    }
    size_t pairs = in->loop ? blocks.size() : blocks.size() - 1;
    for (size_t i = 0; i < pairs; i++) pieces.push_back(Manifold::Hull({blocks[i], blocks[(i + 1) % blocks.size()]}));
    if (pieces.empty()) pieces.push_back(blocks[0]);
    Output o;
    o.kind = Kind::Solid;
    o.metal = "cutter";
    o.solid = fromManifold(Manifold::BatchBoolean(pieces, manifold::OpType::Add));
    return o;
  };
  return b;
}

// MatrixGold's pavé cutters (red tools, then Boolean ▸ Difference): Scallop, Micro-prong, Azure / Honeycomb
BuilderDef paveCutter() {
  BuilderDef b{"paveCutter", "Pavé Cutters", "Cutters", "Pick a row or group of stones: scallops, micro-prongs or light holes cut around them"};
  b.params = {ref("gems", "Gems", Kind::Gems),
              pick("style", "Style", {{"scallop", "Scallop (U under each stone, through the sides)"}, {"microprong", "Micro-prong (clears metal, leaves a prong between stones)"},
                                      {"azure", "Azure (round light hole under each stone)"}, {"honeycomb", "Honeycomb (hexagonal light holes)"}}),
              num("size", "Size % of stone", 30, 150, 1, "%"), num("depth", "Depth", 0.2, 12, 0.05, "mm", "How deep the cut goes"),
              when(num("prong", "Prong Ø", 0.3, 1.5, 0.05, "mm", "The prong left standing between stones"), "style=microprong"),
              when(num("drop", "Centre below girdle", 0, 5, 0.05, "mm", "Where each U is centred under the girdle"), "style=scallop")};
  b.defaults = {{"gems", std::string()}, {"style", std::string("scallop")}, {"size", 80.0}, {"depth", 3.0}, {"prong", 0.6}, {"drop", 0.4}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("gems"), Kind::Gems, err);
    if (!in || in->gems.empty()) return fail("pick stones (" + err + ")");
    const std::string style = n.str("style");
    const double k = n.num("size") / 100, depth = n.num("depth");
    const auto& gs = in->gems;
    std::vector<Manifold> parts;
    auto along = [&](size_t i) {  // direction of the row at stone i (its own x if alone)
      if (gs.size() < 2) return gs[i].frame.x;
      const V3 a = gs[i == 0 ? 0 : i - 1].frame.o, b2 = gs[i + 1 < gs.size() ? i + 1 : i].frame.o;
      V3 d = b2 - a;
      d = d - gs[i].frame.z * dot(d, gs[i].frame.z);
      return len(d) > 1e-9 ? norm(d) : gs[i].frame.x;
    };
    for (size_t i = 0; i < gs.size(); i++) {
      const GemTemplate& t = gemTemplate(gs[i].spec);
      double R = 0;
      for (auto& q : t.outline) R = std::max(R, std::hypot(q.x, q.y));
      const Frame& f = gs[i].frame;
      const double gz = t.girdle / 2;
      const V3 al = along(i), across = norm(cross(f.z, al));
      if (style == "scallop") {
        // a cylinder across the row, centred just under the girdle: the band's top edge gets a U under each stone
        const double r = R * k;
        const V3 c0 = f.o - f.z * (gz + n.num("drop"));
        const double L = 40;
        Manifold cyl = Manifold::Cylinder(L, r, r, 48, true);  // along z, centred
        const V3 zAx = across, xAx = al, yAx = cross(zAx, xAx);
        const double m[12] = {xAx.x, xAx.y, xAx.z, yAx.x, yAx.y, yAx.z, zAx.x, zAx.y, zAx.z, c0.x, c0.y, c0.z};
        parts.push_back(cyl.Transform(manifold::mat3x4({m[0], m[1], m[2]}, {m[3], m[4], m[5]}, {m[6], m[7], m[8]}, {m[9], m[10], m[11]})));
      } else if (style == "azure" || style == "honeycomb") {
        // a hole from just under the culet down through the back
        const double r = R * k, z0 = -gz - t.pav * 0.85;
        Manifold hole = style == "azure" ? Manifold::Cylinder(depth, r, r, 48) : Manifold::Cylinder(depth, r, r, 6);
        const V3 o = f.o + f.z * (z0 - depth), zAx = f.z, xAx = al, yAx = cross(zAx, xAx);
        parts.push_back(hole.Transform(manifold::mat3x4({xAx.x, xAx.y, xAx.z}, {yAx.x, yAx.y, yAx.z}, {zAx.x, zAx.y, zAx.z}, {o.x, o.y, o.z})));
      } else if (style == "microprong") {
        // the metal around each stone, from just under the girdle up (the stone's seat stays)
        const double r = R * std::max(1.0, k) + 0.05, z0 = -gz - 0.15;
        Manifold well = Manifold::Cylinder(depth, r, r, 48);
        const V3 o = f.o + f.z * z0, zAx = f.z, xAx = al, yAx = cross(zAx, xAx);
        parts.push_back(well.Transform(manifold::mat3x4({xAx.x, xAx.y, xAx.z}, {yAx.x, yAx.y, yAx.z}, {zAx.x, zAx.y, zAx.z}, {o.x, o.y, o.z})));
      } else return fail("unknown style");
    }
    Manifold cut = Manifold::BatchBoolean(parts, manifold::OpType::Add);
    if (style == "microprong" && gs.size() >= 2) {  // leave a prong standing at each side where two stones meet
      const double pr = n.num("prong") / 2;
      std::vector<Manifold> keep;
      const size_t pairs = in->loop ? gs.size() : gs.size() - 1;
      for (size_t i = 0; i < pairs; i++) {
        const auto& a = gs[i];
        const auto& b2 = gs[(i + 1) % gs.size()];
        const GemTemplate& ta = gemTemplate(a.spec);
        double R = 0;
        for (auto& q : ta.outline) R = std::max(R, std::hypot(q.x, q.y));
        const V3 mid = (a.frame.o + b2.frame.o) * 0.5, z = norm(a.frame.z + b2.frame.z), al = norm(b2.frame.o - a.frame.o), across = norm(cross(z, al));
        const double half = len(b2.frame.o - a.frame.o) / 2, side = std::sqrt(std::max(0.0, R * R - half * half)) + pr * 0.4;
        for (double sgn : {-1.0, 1.0}) {
          const V3 o = mid + across * (sgn * side) - z * (ta.girdle / 2 + 0.2);
          keep.push_back(Manifold::Cylinder(depth + 0.4, pr, pr, 20).Transform(
              manifold::mat3x4({al.x, al.y, al.z}, {across.x, across.y, across.z}, {z.x, z.y, z.z}, {o.x, o.y, o.z})));
        }
      }
      if (!keep.empty()) cut = cut - Manifold::BatchBoolean(keep, manifold::OpType::Add);
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = "cutter";
    o.solid = fromManifold(cut);
    return o;
  };
  return b;
}

}  // namespace facet
