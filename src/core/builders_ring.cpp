// Rings: Ring Rail, Profile Placer, Sweep 1, Gem on Ring Rail (Matrix "Tools" / "Surface").
#include "builder_util.h"

namespace facet {
using namespace bu;

BuilderDef ringRail() {
  BuilderDef b{"ringRail", "Ring Rail", "Ring", "Finger size: the inner circle a ring is built on"};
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

// MatrixGold Bangle Rail: the inside of a bangle, standing in the Front view like a ring rail (u = 0 at the top)
BuilderDef bangleRail() {
  BuilderDef b{"bangleRail", "Bangle Rail", "Ring", "Wrist size: the inner oval a bangle is built on (then Profile Placer + Sweep, or Shank)"};
  b.params = {pick("size", "Wrist size", {{"xs", "XS  (56 × 48 mm)"}, {"s", "S  (60 × 50 mm)"}, {"m", "M  (64 × 54 mm)"}, {"l", "L  (68 × 57 mm)"}, {"xl", "XL  (72 × 60 mm)"}, {"custom", "Custom"}}),
              when(num("w", "Inside width", 40, 100, 0.5, "mm"), "size=custom"), when(num("h", "Inside height", 30, 100, 0.5, "mm"), "size=custom")};
  b.defaults = {{"size", std::string("m")}, {"w", 64.0}, {"h", 54.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx&) {
    static const std::map<std::string, std::pair<double, double>> sizes{{"xs", {56, 48}}, {"s", {60, 50}}, {"m", {64, 54}}, {"l", {68, 57}}, {"xl", {72, 60}}};
    auto it = sizes.find(n.str("size"));
    const double w = it != sizes.end() ? it->second.first : n.num("w"), h = it != sizes.end() ? it->second.second : n.num("h");
    std::vector<V3> p;
    const int seg = 512;
    for (int i = 0; i < seg; i++) {
      const double a = 2 * PI * i / seg;
      p.push_back(V3{0, 0, 1} * (h / 2 * std::cos(a)) + V3{1, 0, 0} * (w / 2 * std::sin(a)));  // same direction and start as a ring rail
    }
    Output o;
    o.kind = Kind::Curve;
    o.curve = std::make_shared<Curve>(std::move(p), true, V3{0, 1, 0});
    o.curve->lines(o.lines);
    return o;
  };
  return b;
}

// MatrixGold Matching Band: a band beside an engagement ring with the ring's front outline cut from its top, so the
// head nests into it when they are worn together
BuilderDef matchingBand() {
  BuilderDef b{"matchingBand", "Matching Band", "Ring", "Pick the ring rail and the engagement ring: a band that sits beside it, shaped around its head"};
  b.params = {ref("rail", "Ring rail", Kind::Curve, false, true), ref("target", "Engagement ring parts", Kind::Solid, true), pick("side", "Side", {{"right", "Right (+Y)"}, {"left", "Left (−Y)"}}),
              pick("profile", "Profile", opts(profiles())), num("width", "Width", 1, 8, 0.05, "mm"), num("height", "Thickness", 0.8, 6, 0.05, "mm"),
              num("gap", "Gap to the ring", 0, 1.5, 0.02, "mm"), metalParam()};
  b.defaults = {{"rail", std::string()}, {"target", std::string()}, {"side", std::string("right")}, {"profile", std::string("comfort")}, {"width", 2.2}, {"height", 1.7},
                {"gap", 0.15}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick the ring rail (" + err + ")");
    std::vector<Manifold> parts;
    Mesh all;
    for (auto& id : n.list("target")) {
      auto t = c.input(id, Kind::Solid, err);
      if (!t || t->solid.pos.empty()) return fail("an engagement ring part has no metal (" + err + ")");
      parts.push_back(toManifold(t->solid));
      all = concat({all, t->solid});
    }
    if (parts.empty()) return fail("pick the engagement ring's parts (shank, head, halo…)");
    const Curve& cv = *rail->curve;
    const Manifold ring = Manifold::BatchBoolean(parts, manifold::OpType::Add);
    // beside the ring: next to its band (measured below the head, where the band is plain)
    const double sgn = n.str("side") == "left" ? -1 : 1;
    double bandHalf = 0;
    for (size_t i = 0; i + 2 < all.pos.size(); i += 3) if (all.pos[i + 2] < 0) bandHalf = std::max<double>(bandHalf, sgn * all.pos[i + 1]);
    const double w = n.num("width"), gap = n.num("gap"), y0 = bandHalf + gap + w / 2;
    const std::vector<Station> st{{0.0, w, n.num("height"), n.str("profile")}};
    const Section prof = sectionAt(st, 0, true);
    const int N = std::clamp(int(cv.length / 0.12), 160, 900);
    std::vector<std::vector<V3>> rings;
    for (int i = 0; i < N; i++) {
      Frame f = cv.frame(double(i) / N);
      std::vector<V3> r;
      for (auto& q : prof.pts) r.push_back(f.apply({0, q.x * w, q.y * n.num("height")}) + V3{0, sgn * y0, 0});
      rings.push_back(std::move(r));
    }
    Manifold band = toManifold(loft(rings, true));
    // whatever part of the ring reaches into the band's own strip along the finger (prongs, basket, halo flaring out), seen
    // from the front and grown by the gap, is cut through the band: it dips under the head and hugs it
    const double yA = sgn * (y0 - w / 2 - gap), yB = sgn * (y0 + w / 2 + gap);
    const Manifold strip = Manifold::Cube({400, std::fabs(yB - yA), 400}, false).Translate({-200, std::min(yA, yB), -200});
    const Manifold inStrip = ring ^ strip;
    Manifold cut;
    if (!inStrip.IsEmpty()) {
      const Manifold turned = inStrip.Rotate(-90, 0, 0);  // finger axis (Y) → Z: Project() looks down Z
      const CrossSection face = CrossSection(turned.Project(), CrossSection::FillRule::Positive).Offset(gap, CrossSection::JoinType::Round, 2, 64);
      cut = Manifold::Extrude(face.ToPolygons(), 4 * (y0 + w)).Translate({0, 0, -2 * (y0 + w)}).Rotate(90, 0, 0);
    }
    band = band - cut;
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(band);
    return o;
  };
  return b;
}

BuilderDef profilePlacer() {
  BuilderDef b{"profilePlacer", "Profile Placer", "Ring", "Pick a curve (ring rail or any curve), then set where the cross-section sits"};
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
  BuilderDef b{"sweep1", "Sweep 1", "Ring", "Pick a curve, then the profiles to sweep along it (rings, bangles, frames, wires)"};
  b.params = {ref("rail", "Curve", Kind::Curve), ref("profiles", "Profiles", Kind::Profiles, true),
              flag("cap", "Round the ends", "MatrixGold Profile Cap: an open curve's two ends close with a dome instead of a flat cut"), metalParam()};
  b.defaults = {{"rail", std::string()}, {"profiles", std::string()}, {"cap", false}, {"metal", std::string("au18y")}};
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
    if (!cv.closed && n.flag("cap")) {  // domes: each end section carries on past the end, shrinking to a point
      auto dome = [&](double u, double dir, bool atStart) {
        Frame f = cv.frame(u);
        Section s = sectionAt(st, u, false);
        const double r = std::max(0.05, std::min(s.w, s.h) / 2);
        std::vector<std::vector<V3>> extra;
        for (int k = 1; k <= 8; k++) {
          const double a = PI / 2 * k / 8, sc = std::max(0.02, std::cos(a)), along = r * std::sin(a) * dir;
          std::vector<V3> ring;
          for (auto& q : s.pts) ring.push_back(f.apply({along, q.x * s.w * sc, (q.y - 0.5) * s.h * sc + s.h * 0.5}));
          extra.push_back(std::move(ring));
        }
        if (atStart) { std::reverse(extra.begin(), extra.end()); rings.insert(rings.begin(), extra.begin(), extra.end()); }
        else rings.insert(rings.end(), extra.begin(), extra.end());
      };
      dome(0, -1, true);
      dome(1, 1, false);
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(toManifold(loft(rings, cv.closed)));
    return o;
  };
  return b;
}

// MatrixGold Sweep 2: a profile carried between two rails; its width is the gap between them at every point
BuilderDef sweep2() {
  BuilderDef b{"sweep2", "Sweep 2", "Ring", "Pick two rails (and optionally profiles on the first): the shape spans the gap between them, so its width follows the rails"};
  b.params = {ref("rail", "First rail", Kind::Curve), ref("rail2", "Second rail", Kind::Curve), ref("profiles", "Profiles (optional)", Kind::Profiles, true),
              pick("profile", "Profile (no profiles picked)", opts(profiles())), num("height", "Height (no profiles picked)", 0.2, 30, 0.05, "mm"),
              flag("flip", "Other side up"), metalParam()};
  b.defaults = {{"rail", std::string()}, {"rail2", std::string()}, {"profiles", std::string()}, {"profile", std::string("comfort")}, {"height", 1.6},
                {"flip", false}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto r1 = c.input(n.str("rail"), Kind::Curve, err);
    if (!r1) return fail("pick the first rail (" + err + ")");
    auto r2 = c.input(n.str("rail2"), Kind::Curve, err);
    if (!r2) return fail("pick the second rail (" + err + ")");
    const Curve &A = *r1->curve, &B = *r2->curve;
    if (A.closed != B.closed) return fail("the rails must both be closed or both open");
    std::vector<Station> st;
    for (auto& id : n.list("profiles")) {
      auto pr = c.input(id, Kind::Profiles, err);
      if (!pr) return fail("a profile input is broken (" + err + ")");
      st.insert(st.end(), pr->stations.begin(), pr->stations.end());
    }
    if (st.empty()) st.push_back({0, 1, n.num("height"), n.str("profile")});
    std::sort(st.begin(), st.end(), [](auto& a, auto& b) { return a.u < b.u; });
    // open rails drawn in opposite directions: follow the second one backwards
    const bool reversed = !A.closed && len(A.at(0) - B.at(1)) + len(A.at(1) - B.at(0)) < len(A.at(0) - B.at(0)) + len(A.at(1) - B.at(1));
    const V3 planeUp = A.normal.value_or(V3{0, 0, 1});
    const int N = std::clamp(int(std::max(A.length, B.length) / 0.15), 120, 720);
    const int count = A.closed ? N : N + 1;
    std::vector<std::vector<V3>> rings;
    double narrowest = 1e9;
    for (int i = 0; i < count; i++) {
      const double u = double(i) / N;
      const V3 a = A.at(u), b2 = B.at(reversed ? 1 - u : u), mid = (a + b2) * 0.5;
      const double w = len(b2 - a);
      narrowest = std::min(narrowest, w);
      const V3 x = w > 1e-9 ? (b2 - a) * (1 / w) : V3{1, 0, 0};
      const double e = 0.5 / N;
      const V3 t = norm((A.at(u + e) + B.at(reversed ? 1 - u - e : u + e)) * 0.5 - (A.at(u - e) + B.at(reversed ? 1 - u + e : u - e)) * 0.5);
      V3 up = norm(cross(x, t));
      if (dot(up, planeUp) < 0) up = -up;  // the same side up all the way round
      if (n.flag("flip")) up = -up;
      const Section s = sectionAt(st, u, A.closed);
      std::vector<V3> ring;
      for (auto& q : s.pts) ring.push_back(mid + x * (q.x * w) + up * (q.y * s.h));
      rings.push_back(std::move(ring));
    }
    if (narrowest < 0.05) return fail("the rails touch: they need a gap between them all the way along");
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(toManifold(loft(rings, A.closed)));
    if (o.solid.tri.empty()) return fail("the sweep folds over itself: check the rails don't cross");
    return o;
  };
  return b;
}

// MatrixGold's shank tools in one builder: Plain, Cathedral (shoulders rise to the head), Split (two arms open at the top),
// Bypass (the two ends pass each other). Sizes stay when the style changes.
BuilderDef shank() {
  BuilderDef b{"shank", "Shank", "Ring", "Pick a ring rail: a whole shank, plain, cathedral, split or bypass"};
  b.params = {ref("rail", "Ring rail", Kind::Curve, false, true),
              pick("style", "Style", {{"plain", "Plain"}, {"cathedral", "Cathedral"}, {"split", "Split shank"}, {"bypass", "Bypass"}}),
              pick("profile", "Profile", opts(profiles())),
              num("topW", "Width at top", 0.8, 20, 0.05, "mm"), num("botW", "Width at bottom", 0.8, 20, 0.05, "mm"),
              num("topH", "Thickness at top", 0.6, 10, 0.05, "mm"), num("botH", "Thickness at bottom", 0.6, 10, 0.05, "mm"),
              when(num("rise", "Shoulder rise", 0, 8, 0.05, "mm", "How far the shoulders climb toward the head"), "style=cathedral"),
              when(num("reach", "Shoulder length", 0.02, 0.25, 0.005, "", "Part of the ring the shoulders cover (from the top)"), "style=cathedral"),
              when(num("gap", "Split gap", 0.2, 12, 0.05, "mm", "Space between the two arms at the top"), "style=split"),
              when(num("split", "Split length", 0.03, 0.3, 0.005, "", "Part of the ring that is split (from the top)"), "style=split"),
              when(num("pass", "Pass distance", 0.5, 12, 0.05, "mm", "How far apart the two ends run side by side"), "style=bypass"),
              when(num("overlap", "Overlap", 0.02, 0.2, 0.005, "", "How far each end runs past the top"), "style=bypass"),
              metalParam()};
  b.defaults = {{"rail", std::string()}, {"style", std::string("plain")}, {"profile", std::string("comfort")}, {"topW", 2.4}, {"botW", 2.0}, {"topH", 2.0},
                {"botH", 1.6}, {"rise", 2.0}, {"reach", 0.1}, {"gap", 2.5}, {"split", 0.12}, {"pass", 3.0}, {"overlap", 0.06}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick a ring rail (" + err + ")");
    const Curve& cv = *rail->curve;
    if (!cv.closed) return fail("needs a closed rail (a ring rail or circle)");
    const std::string style = n.str("style");
    const std::vector<Station> st{{0.0, 1, 1, n.str("profile")}};
    const Section prof = sectionAt(st, 0, true);
    auto fromTop = [](double u) { return std::min(u, 1 - u); };                 // 0 at 12 o'clock, 0.5 at 6
    auto t = [&](double u) { return (1 - std::cos(2 * PI * u)) / 2; };            // 0 top → 1 bottom
    auto width = [&](double u) { return lerp(n.num("topW"), n.num("botW"), t(u)); };
    auto height = [&](double u) {
      double h = lerp(n.num("topH"), n.num("botH"), t(u));
      if (style == "cathedral") {  // shoulders: a smooth climb near the top
        const double r = n.num("reach"), d = fromTop(u);
        if (d < r) h += n.num("rise") * std::pow(std::cos(PI / 2 * d / r), 2);
      }
      return h;
    };
    const int N = std::clamp(int(cv.length / 0.12), 160, 900);
    // one arm: lateral offset and width as functions of u, over [u0, u1] (open) or the whole ring
    auto arm = [&](std::function<double(double)> side, std::function<double(double)> w, double u0, double u1, bool loop,
                   std::function<double(double)> endScale = nullptr) {  // endScale(raw u): thins the free ends of a bypass
      std::vector<std::vector<V3>> rings;
      const int steps = loop ? N : std::max(8, int(N * (u1 - u0)));
      for (int i = 0; i < (loop ? steps : steps + 1); i++) {
        double u = u0 + (u1 - u0) * double(i) / steps;
        double uu = u - std::floor(u);
        Frame f = cv.frame(uu);
        std::vector<V3> ring;
        const double k = endScale ? endScale(u) : 1.0;
        for (auto& q : prof.pts) ring.push_back(f.apply({0, q.x * w(uu) * k + side(uu), q.y * height(uu) * k}));
        rings.push_back(std::move(ring));
      }
      return toManifold(loft(rings, loop));
    };
    Manifold m;
    if (style == "plain" || style == "cathedral") {
      m = arm([](double) { return 0.0; }, width, 0, 1, true);
    } else if (style == "split") {
      // two full arms that coincide below the split (they fuse into one shank) and part at the top
      const double sp = n.num("split"), gap = n.num("gap");
      auto open = [&](double u) { const double d = fromTop(u); return d >= sp ? 0.0 : std::pow(std::cos(PI / 2 * d / sp), 2); };
      auto armW = [&](double u) { return lerp(width(u), std::max(0.6, width(u) * 0.55), open(u)); };
      auto off = [&](double u) { return (gap / 2 + armW(u) / 2) * open(u); };
      m = arm([&](double u) { return off(u); }, armW, 0, 1, true) + arm([&](double u) { return -off(u); }, armW, 0, 1, true);
    } else if (style == "bypass") {
      // each half runs from 6 o'clock past the top; near the top the two ends sit side by side
      const double ov = n.num("overlap"), pass = n.num("pass");
      auto near = [&](double u) { const double d = fromTop(u); return d >= 0.2 ? 0.0 : std::pow(std::cos(PI / 2 * d / 0.2), 2); };
      auto armW = [&](double u) { return lerp(width(u), std::max(0.6, width(u) * 0.6), near(u)); };
      auto off = [&](double u) { return (pass / 2) * near(u); };
      // the free ends taper (to 30 %) over their last stretch, rounding off like a hand-made bypass
      auto taperFrom = [&](double end, double dir) {
        return [=](double u) { const double d = (u - end) * dir; return d >= ov * 1.6 ? 1.0 : 0.3 + 0.7 * std::sin(PI / 2 * std::clamp(d / (ov * 1.6), 0.0, 1.0)); };
      };
      m = arm([&](double u) { return off(u); }, armW, -ov, 0.5, false, taperFrom(-ov, 1))     // left half: 6 o'clock → over the top
          + arm([&](double u) { return -off(u); }, armW, 0.5, 1 + ov, false, taperFrom(1 + ov, -1));  // right half: the other way
    } else return fail("unknown style");
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(m);
    return o;
  };
  return b;
}

BuilderDef gemOnRail() {
  BuilderDef b{"gemOnRail", "Gem on Ring Rail", "Ring", "Pick the ring rail; the gem sits above 12 o'clock"};
  b.params = {ref("rail", "Ring rail", Kind::Curve, false, true)};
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
