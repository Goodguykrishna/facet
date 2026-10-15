// Rings: Ring Rail, Profile Placer, Sweep 1, Gem on Ring Rail (Matrix "Tools" / "Surface").
#include "builder_util.h"

namespace facet {
using namespace bu;

BuilderDef ringRail() {
  BuilderDef b{"ringRail", "Ring Rail", "Rings", "Finger size: the inner circle a ring is built on"};
  b.params = {pick("region", "Region", opts(sizeSystems())), num("size", "Finger size", 0, 100, 0.25, "", "Size in the selected region")};
  b.defaults = {{"region", std::string("us")}, {"size", 7.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx&) {
    const SizeSystem& s = sizeSystem(n.str("region"));
    double r = s.toCirc(n.num("size")) / (2 * PI);
    if (r < 3 || r > 30) return fail("size out of range");
    Output o;
    o.kind = Kind::Curve;
    // stands in the XZ plane (Front view), finger along +Y; u = 0 at 12 o'clock, 0.5 at 6 o'clock
    o.curve = std::make_shared<Curve>(circle({0, 0, 0}, r, {0, 1, 0}, {0, 0, 1}));
    o.curve->lines(o.lines);
    return o;
  };
  return b;
}

BuilderDef profilePlacer() {
  BuilderDef b{"profilePlacer", "Profile Placer", "Rings", "Pick a curve (ring rail or any curve), then set where the cross-section sits"};
  b.params = {ref("rail", "Curve", Kind::Curve),
              pick("profile", "Profile", opts(profiles())),
              num("position", "Profile position", 0, 1, 0.005, "", "0 = start (12 o'clock on a ring rail), 0.5 = halfway"),
              num("width", "Profile width", 0.3, 40, 0.05, "mm"),
              num("height", "Profile height", 0.2, 20, 0.05, "mm", "Thickness outward from the curve"),
              flag("mirror", "Profile mirror", "Mirror across the curve's centre line")};
  b.defaults = {{"rail", std::string()}, {"profile", std::string("comfort")}, {"position", 0.0}, {"width", 2.2}, {"height", 1.8}, {"mirror", false}};
  b.out = Kind::Profiles;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick a curve (" + err + ")");
    Output o;
    o.kind = Kind::Profiles;
    o.curve = rail->curve;
    double u = n.num("position"), m = 1 - u;
    o.stations.push_back({u, n.num("width"), n.num("height"), n.str("profile")});
    if (n.flag("mirror") && std::fabs(m - u) > 1e-6 && std::fabs(m - u - 1) > 1e-6) o.stations.push_back({m >= 1 ? m - 1 : m, n.num("width"), n.num("height"), n.str("profile")});
    for (auto& s : o.stations) drawProfile(*o.curve, s, o.lines);
    return o;
  };
  return b;
}

BuilderDef sweep1() {
  BuilderDef b{"sweep1", "Sweep 1", "Rings", "Pick a curve, then the profiles to sweep along it (rings, bangles, frames, wires)"};
  b.params = {ref("rail", "Curve", Kind::Curve), ref("profiles", "Profiles", Kind::Profiles, true), metalParam()};
  b.defaults = {{"rail", std::string()}, {"profiles", std::string()}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick a curve (" + err + ")");
    std::vector<Station> st;
    for (auto& id : n.list("profiles")) {
      auto pr = c.input(id, Kind::Profiles, err);
      if (!pr) return fail("a profile input is broken (" + err + ")");
      st.insert(st.end(), pr->stations.begin(), pr->stations.end());
    }
    if (st.empty()) return fail("pick at least one profile");
    std::sort(st.begin(), st.end(), [](auto& a, auto& b) { return a.u < b.u; });
    const Curve& cv = *rail->curve;
    const int N = std::clamp(int(cv.length / 0.15), 120, 720);
    std::vector<std::vector<V3>> rings;
    int count = cv.closed ? N : N + 1;
    for (int i = 0; i < count; i++) {
      double u = double(i) / N;
      Frame f = cv.frame(u);
      Section s = sectionAt(st, u, cv.closed);
      std::vector<V3> ring;
      for (auto& q : s.pts) ring.push_back(f.apply({0, q.x * s.w, q.y * s.h}));
      rings.push_back(std::move(ring));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(toManifold(loft(rings, cv.closed)));
    return o;
  };
  return b;
}

BuilderDef gemOnRail() {
  BuilderDef b{"gemOnRail", "Gem on Ring Rail", "Rings", "Pick the ring rail; the gem sits above 12 o'clock"};
  b.params = {ref("rail", "Ring rail", Kind::Curve)};
  for (auto& p : gemParams()) b.params.push_back(p);
  for (auto& p : {num("count", "Count", 1, 15, 1), num("spacing", "Spacing", 0, 5, 0.05, "mm"), num("zOffset", "Z offset", -5, 15, 0.05, "mm", "Rail to culet"),
                  num("rotation", "Rotation", -180, 180, 1, "°"), flag("autoSeat", "Cut seat in metal", "Cut a seat for the stone in any metal it touches")})
    b.params.push_back(p);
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
    double railR = len(rail->curve->at(0) - rail->curve->centroid);
    int count = std::max(1, int(n.num("count")));
    double du = (spec.W + n.num("spacing")) / (2 * PI * (railR + rest));
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    for (int k = 0; k < count; k++) {
      Frame f = rail->curve->frame((k - (count - 1) / 2.0) * du);
      f.o = f.o + f.z * rest;
      o.gems.push_back({spec, f.spin(n.num("rotation")), rest});
    }
    return o;
  };
  return b;
}

}  // namespace facet
