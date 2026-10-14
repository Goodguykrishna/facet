// Builder definitions (Facet's "Dynamic Commands"). Parameter names follow the Matrix training guide
// where a jeweller would expect them; geometry is our own.
#include <algorithm>
#include <map>
#include <mutex>

#include "data.h"
#include "graph.h"

namespace facet {
using manifold::Manifold;

namespace {

std::vector<std::pair<std::string, std::string>> opts(const auto& table) {
  std::vector<std::pair<std::string, std::string>> o;
  for (auto& [k, v] : table) o.push_back({k, v.label});
  return o;
}
ParamDef num(std::string k, std::string l, double mn, double mx, double st, std::string unit = "", std::string tip = "") {
  ParamDef p{k, l, PKind::Number, mn, mx, st, unit};
  p.tip = tip;
  return p;
}
ParamDef pick(std::string k, std::string l, std::vector<std::pair<std::string, std::string>> o, std::string tip = "") {
  ParamDef p{k, l, PKind::Enum};
  p.options = std::move(o);
  p.tip = tip;
  return p;
}
ParamDef ref(std::string k, std::string l, Kind accepts, bool many = false) {
  ParamDef p{k, l, many ? PKind::RefList : PKind::Ref};
  p.accepts = accepts;
  return p;
}
ParamDef flag(std::string k, std::string l, std::string tip = "") {
  ParamDef p{k, l, PKind::Bool};
  p.tip = tip;
  return p;
}
Output fail(std::string e) { Output o; o.error = std::move(e); return o; }

double outlineRadius(const std::vector<V2>& o, double phi) {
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

const std::vector<V2>& resampledProfile(const std::string& key) {
  static std::map<std::string, std::vector<V2>> cache;
  static std::mutex mu;
  std::lock_guard<std::mutex> lock(mu);
  auto it = cache.find(key);
  if (it == cache.end()) it = cache.emplace(key, resample(profile(key).pts, 64)).first;
  return it->second;
}

/** Stations sorted by u; returns interpolated profile ring (local y across, z up) at u (closed rail). */
struct Section { std::vector<V2> pts; double w, h; };
Section sectionAt(const std::vector<Station>& st, double u) {
  if (st.size() == 1) return {resampledProfile(st[0].profile), st[0].w, st[0].h};
  size_t i = 0;
  while (i + 1 < st.size() && st[i + 1].u <= u) i++;
  const Station* a;
  const Station* b;
  double span, d;
  if (u < st.front().u || i == st.size() - 1) {  // wrap segment: last → first
    a = &st.back(); b = &st.front();
    span = st.front().u + 1 - st.back().u;
    d = u >= st.back().u ? u - st.back().u : u + 1 - st.back().u;
  } else {
    a = &st[i]; b = &st[i + 1];
    span = b->u - a->u; d = u - a->u;
  }
  double t = smooth(span > 0 ? d / span : 0);
  const auto &pa = resampledProfile(a->profile), &pb = resampledProfile(b->profile);
  Section s{std::vector<V2>(pa.size()), lerp(a->w, b->w, t), lerp(a->h, b->h, t)};
  for (size_t k = 0; k < pa.size(); k++) s.pts[k] = {lerp(pa[k].x, pb[k].x, t), lerp(pa[k].y, pb[k].y, t)};
  return s;
}
void drawProfile(const Curve& rail, const Station& s, std::vector<float>& lines) {
  Frame f = rail.frame(s.u);
  const auto& pts = profile(s.profile).pts;
  for (size_t k = 0; k < pts.size(); k++) {
    V3 a = f.apply({0, pts[k].x * s.w, pts[k].y * s.h}), b = f.apply({0, pts[(k + 1) % pts.size()].x * s.w, pts[(k + 1) % pts.size()].y * s.h});
    lines.insert(lines.end(), {float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)});
  }
}

GemSpec specFrom(const Node& n) {
  GemSpec s;
  s.cut = n.str("cut");
  s.shape = n.str("shape");
  s.L = n.num("L");
  s.W = gemShape(s.shape).ratio == 1 && s.shape != "heart" ? s.L : n.num("W");
  if (s.shape == "heart") s.W = n.num("W") > 0 ? n.num("W") : s.L;
  s.depth = s.cut == "pearl" ? 100 : n.num("depth");
  s.stone = s.cut == "pearl" ? "pearl" : n.str("stone");
  return s;
}

/** Tube through spheres along a polyline (watertight: union of sphere hulls). */
Manifold tube(const std::vector<V3>& path, const std::vector<double>& radii, int seg = 20) {
  std::vector<Manifold> parts;
  for (size_t i = 0; i + 1 < path.size(); i++) {
    Manifold a = Manifold::Sphere(radii[i], seg).Translate(mv(path[i]));
    Manifold b = Manifold::Sphere(radii[i + 1], seg).Translate(mv(path[i + 1]));
    parts.push_back(Manifold::Hull({a, b}));
  }
  return Manifold::BatchBoolean(parts, manifold::OpType::Add);
}
/** Closed round wire following a planar outline (local XY plane at height z). */
Mesh loopWire(const std::vector<V2>& outline, double scale, double z, double r) {
  auto ol = resample(outline, 96);
  std::vector<std::vector<V3>> rings;
  for (size_t i = 0; i < ol.size(); i++) {
    V2 a = ol[(i + ol.size() - 1) % ol.size()], b = ol[(i + 1) % ol.size()];
    V3 t = norm({b.x - a.x, b.y - a.y, 0}), up{0, 0, 1}, out = norm(cross(t, up));
    V3 c{ol[i].x * scale, ol[i].y * scale, z};
    std::vector<V3> ring;
    for (int k = 0; k < 12; k++) { double ang = 2 * PI * k / 12; ring.push_back(c + out * (r * std::cos(ang)) + up * (r * std::sin(ang))); }
    rings.push_back(ring);
  }
  return loft(rings, true);
}

// ------------------------------------------------------------------ builders

BuilderDef ringRail() {
  BuilderDef b{"ringRail", "Ring Rail", "Tools", "Finger size for the ring (the inner circle everything is built on)"};
  b.params = {pick("region", "Region", opts(sizeSystems())), num("size", "Finger size", 0, 100, 0.25, "", "Size in the selected region")};
  b.defaults = {{"region", std::string("us")}, {"size", 7.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx&) {
    const SizeSystem& s = sizeSystem(n.str("region"));
    double r = s.toCirc(n.num("size")) / (2 * PI);
    if (r < 3 || r > 30) return fail("size out of range");
    Output o;
    o.kind = Kind::Curve;
    // ring stands in the XZ plane (front view), finger along +Y, u = 0 at 12 o'clock, 0.5 at 6 o'clock
    o.curve = std::make_shared<Curve>(circle({0, 0, 0}, r, {0, 1, 0}, {0, 0, 1}));
    o.curve->lines(o.lines);
    return o;
  };
  return b;
}

BuilderDef profilePlacer() {
  BuilderDef b{"profilePlacer", "Profile Placer", "Tools", "Select the ring rail, then set where the cross-section sits"};
  b.params = {ref("rail", "Ring rail", Kind::Curve),
              pick("profile", "Profile", opts(profiles())),
              num("position", "Profile position", 0, 1, 0.005, "", "0 = top (12 o'clock), 0.5 = bottom (6 o'clock)"),
              num("width", "Profile width", 0.5, 25, 0.05, "mm"),
              num("height", "Profile height", 0.3, 12, 0.05, "mm", "Thickness outward from the rail"),
              flag("mirror", "Profile mirror", "Mirror across the ring's centre line")};
  b.defaults = {{"rail", std::string()}, {"profile", std::string("comfort")}, {"position", 0.0}, {"width", 2.2}, {"height", 1.8}, {"mirror", false}};
  b.out = Kind::Profiles;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick a ring rail (" + err + ")");
    Output o;
    o.kind = Kind::Profiles;
    o.curve = rail->curve;
    double u = n.num("position");
    o.stations.push_back({u, n.num("width"), n.num("height"), n.str("profile")});
    double m = 1 - u;
    if (n.flag("mirror") && std::fabs(m - u) > 1e-6 && std::fabs(m - u - 1) > 1e-6) o.stations.push_back({m >= 1 ? m - 1 : m, n.num("width"), n.num("height"), n.str("profile")});
    for (auto& s : o.stations) drawProfile(*o.curve, s, o.lines);
    return o;
  };
  return b;
}

BuilderDef sweep1() {
  BuilderDef b{"sweep1", "Sweep 1 (ring shank)", "Surface", "Select the ring rail, then the profiles to sweep"};
  b.params = {ref("rail", "Ring rail", Kind::Curve), ref("profiles", "Profiles", Kind::Profiles, true), pick("metal", "Metal", opts(metals()))};
  b.defaults = {{"rail", std::string()}, {"profiles", std::string()}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick a ring rail (" + err + ")");
    std::vector<Station> st;
    for (auto& id : n.list("profiles")) {
      auto pr = c.input(id, Kind::Profiles, err);
      if (!pr) return fail("a profile input is broken (" + err + ")");
      st.insert(st.end(), pr->stations.begin(), pr->stations.end());
    }
    if (st.empty()) return fail("pick at least one profile");
    std::sort(st.begin(), st.end(), [](auto& a, auto& b) { return a.u < b.u; });
    const int N = 360;
    std::vector<std::vector<V3>> rings;
    for (int i = 0; i < N; i++) {
      double u = double(i) / N;
      Frame f = rail->curve->frame(u);
      Section s = sectionAt(st, u);
      std::vector<V3> ring;
      for (auto& q : s.pts) ring.push_back(f.apply({0, q.x * s.w, q.y * s.h}));
      rings.push_back(std::move(ring));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(toManifold(loft(rings, true)));
    return o;
  };
  return b;
}

std::vector<ParamDef> gemParams() {
  return {pick("cut", "Gem cut", {{"diamond", "Faceted"}, {"cabochon", "Cabochon"}, {"pearl", "Pearl"}}),
          pick("shape", "Shape", opts(gemShapes())),
          num("L", "Length", 0.5, 30, 0.05, "mm"),
          num("W", "Width", 0.5, 30, 0.05, "mm", "Fancy shapes only (round/square shapes use Length)"),
          num("depth", "Depth %", 20, 100, 0.5, "%", "Total depth as % of width"),
          pick("stone", "Stone", opts(stones()))};
}
std::map<std::string, Value> gemDefaults() {
  return {{"cut", std::string("diamond")}, {"shape", std::string("round")}, {"L", 6.5}, {"W", 6.5}, {"depth", 61.5}, {"stone", std::string("diamond")}};
}

BuilderDef gemOnRail() {
  BuilderDef b{"gemOnRail", "Gem on Ring Rail", "Gems", "Select the ring rail; the gem sits above 12 o'clock"};
  b.params = {ref("rail", "Ring rail", Kind::Curve)};
  for (auto& p : gemParams()) b.params.push_back(p);
  b.params.push_back(num("count", "Count", 1, 15, 1));
  b.params.push_back(num("spacing", "Spacing", 0, 5, 0.05, "mm"));
  b.params.push_back(num("zOffset", "Z offset", -5, 15, 0.05, "mm", "Rail to culet"));
  b.params.push_back(num("rotation", "Rotation", -180, 180, 1, "°"));
  b.params.push_back(flag("autoSeat", "Cut seat in metal", "Automatically cut a seat for the stone in any metal it touches"));
  b.defaults = gemDefaults();
  b.defaults.insert({{"rail", std::string()}, {"count", 1.0}, {"spacing", 0.3}, {"zOffset", 1.5}, {"rotation", 0.0}, {"autoSeat", true}});
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick a ring rail (" + err + ")");
    GemSpec spec = specFrom(n);
    const GemTemplate& t = gemTemplate(spec);
    double rest = n.num("zOffset") + t.pav + t.girdle / 2;
    double railR = len(rail->curve->pts[0]);
    int count = std::max(1, int(n.num("count")));
    double pitch = spec.W + n.num("spacing");
    double du = pitch / (2 * PI * (railR + rest));  // arc spacing measured at girdle height
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    for (int k = 0; k < count; k++) {
      double u = (k - (count - 1) / 2.0) * du;
      Frame f = rail->curve->frame(u);
      f.o = f.o + f.z * rest;
      o.gems.push_back({spec, f.spin(n.num("rotation")), rest});
    }
    return o;
  };
  return b;
}

BuilderDef head() {
  BuilderDef b{"head", "Head", "Settings", "Select the gem to set"};
  b.params = {ref("gem", "Gem", Kind::Gems),
              num("prongs", "Prong count", 2, 8, 1),
              num("offset", "Prong layout angle", 0, 90, 1, "°", "45° on 4 prongs = X layout, 0° = + layout"),
              num("tip", "Prong tip Ø", 0.4, 2.5, 0.05, "mm"),
              num("base", "Prong base Ø", 0.4, 2.5, 0.05, "mm"),
              num("aboveGirdle", "Height above girdle", 0, 3, 0.05, "mm"),
              flag("autoHeight", "Sit on rail", "Head reaches down to the ring rail automatically"),
              num("overall", "Overall height", 0.5, 15, 0.05, "mm", "Girdle down to the bottom rail (when not sitting on the rail)"),
              num("basket", "Basket taper", 0, 0.9, 0.01, "", "How much the prongs pull in toward the base"),
              num("bend", "Prong bend", -1.5, 1.5, 0.05, "mm"),
              num("rails", "Gallery rails", 0, 3, 1),
              num("railSize", "Rail Ø", 0.3, 2, 0.05, "mm"),
              pick("baseStyle", "Base style", {{"ring", "Bottom rail"}, {"point", "Prongs meet at base"}}),
              pick("metal", "Metal", opts(metals()))};
  b.defaults = {{"gem", std::string()}, {"prongs", 4.0}, {"offset", 45.0}, {"tip", 1.0}, {"base", 0.9}, {"aboveGirdle", 0.6}, {"autoHeight", true},
                {"overall", 4.0}, {"basket", 0.45}, {"bend", 0.0}, {"rails", 1.0}, {"railSize", 0.7}, {"baseStyle", std::string("ring")}, {"metal", std::string("au18w")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto gem = c.input(n.str("gem"), Kind::Gems, err);
    if (!gem) return fail("pick a gem (" + err + ")");
    std::vector<Mesh> heads;
    for (auto& gi : gem->gems) {
      const GemTemplate& t = gemTemplate(gi.spec);
      const double gz = t.girdle / 2, tipR = n.num("tip") / 2, baseR = n.num("base") / 2;
      const double overall = n.flag("autoHeight") ? gi.rest : n.num("overall");
      const double basket = n.num("basket"), bend = n.num("bend");
      const int count = std::max(2, int(n.num("prongs")));
      const bool point = n.str("baseStyle") == "point";
      std::vector<Manifold> parts;
      auto radiusAt = [&](double r0, double z) {  // prong centre radius at height z (girdle → base)
        double s = std::clamp((-gz - z) / std::max(0.01, overall - gz), 0.0, 1.0);
        return lerp(r0 + baseR * 0.25, point ? baseR * 0.4 : r0 * (1 - basket) + baseR * 0.5, s);
      };
      for (int k = 0; k < count; k++) {
        double az = (n.num("offset") + 360.0 * k / count) * DEG;
        V3 d{std::cos(az), std::sin(az), 0};
        double r0 = outlineRadius(t.outline, az);
        double hag = n.num("aboveGirdle");
        // tip leans in over the crown; girdle point hugs the stone; then a (bent) leg down to the base
        std::vector<V3> path{d * (r0 + tipR * 0.3 - hag * 0.45) + V3{0, 0, gz + hag}, d * (r0 + baseR * 0.25) + V3{0, 0, -gz}};
        std::vector<double> radii{tipR, lerp(tipR, baseR, 0.3)};
        V3 m = path.back(), e = d * radiusAt(r0, -overall) + V3{0, 0, -overall};
        V3 ctrl = (m + e) * 0.5 + d * bend;
        for (int i = 1; i <= 8; i++) {
          double s = i / 8.0;
          path.push_back(m * ((1 - s) * (1 - s)) + ctrl * (2 * s * (1 - s)) + e * (s * s));
          radii.push_back(lerp(radii[1], baseR, s));
        }
        parts.push_back(tube(path, radii));
      }
      // gallery rails between girdle and base, plus the bottom rail
      double railR = n.num("railSize") / 2;
      int rails = int(n.num("rails"));
      for (int i = 1; i <= rails; i++) {
        double z = lerp(-gz - t.pav * 0.35, -overall + railR * 2.5, double(i) / (rails + 1));
        double r0 = outlineRadius(t.outline, 0) + 1e-9;
        parts.push_back(toManifold(loopWire(t.outline, radiusAt(r0, z) / r0, z, railR)));
      }
      if (!point) {
        double r0 = outlineRadius(t.outline, 0) + 1e-9;
        parts.push_back(toManifold(loopWire(t.outline, radiusAt(r0, -overall + baseR) / r0, -overall + baseR, std::max(railR, baseR * 0.9))));
      } else {
        parts.push_back(Manifold::Sphere(baseR * 1.3, 24).Translate({0, 0, -overall + baseR}));
      }
      Manifold h = Manifold::BatchBoolean(parts, manifold::OpType::Add);
      h = h - toManifold(gemCutter(gi.spec, CutStyle::Hug, 12, 0, 1.0));  // notch prongs for the stone
      heads.push_back(transform(fromManifold(h), gi.frame));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = concat(heads);
    o.owns.insert(n.str("gem"));
    return o;
  };
  return b;
}

}  // namespace

const std::vector<BuilderDef>& builders() {
  static const std::vector<BuilderDef> all = {ringRail(), profilePlacer(), sweep1(), gemOnRail(), head()};
  return all;
}

std::vector<Node> quickStartScene() {
  // Mirrors Gemvision's MatrixGold Quick Start walkthrough, step for step.
  auto make = [](std::string id, std::string type, std::string name, std::map<std::string, Value> over) {
    Node n{id, type, name, true, builder(type)->defaults};
    for (auto& [k, v] : over) n.p[k] = v;
    return n;
  };
  return {
      make("n1", "ringRail", "Ring Rail", {}),
      make("n2", "gemOnRail", "Center Gem", {{"rail", std::string("n1")}, {"L", 6.0}, {"W", 6.0}, {"zOffset", 1.5}}),
      make("n3", "head", "Head", {{"gem", std::string("n2")}}),
      make("n4", "profilePlacer", "Profile (top)", {{"rail", std::string("n1")}, {"position", 0.04}, {"height", 2.4}, {"width", 2.3}, {"mirror", true}}),
      make("n5", "profilePlacer", "Profile (bottom)", {{"rail", std::string("n1")}, {"position", 0.5}, {"height", 1.7}, {"width", 2.0}}),
      make("n6", "sweep1", "Shank", {{"rail", std::string("n1")}, {"profiles", std::string("n4,n5")}}),
  };
}

}  // namespace facet
