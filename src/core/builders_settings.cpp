// Settings (Matrix "Settings"): Head, Prong Placer, Bezel. All work on any gem node, anywhere.
#include "builder_util.h"
#include <algorithm>
#include <sstream>

namespace facet {
using namespace bu;

BuilderDef head() {
  BuilderDef b{"head", "Head", "Settings", "Pick the gem(s) to set: one head per stone"};
  b.params = {ref("gem", "Gem", Kind::Gems),
              num("prongs", "Prong count", 2, 8, 1),
              num("offset", "Prong layout angle", 0, 90, 1, "°", "45° on 4 prongs = X layout, 0° = + layout"),
              num("tip", "Prong tip Ø", 0.4, 2.5, 0.05, "mm"),
              num("base", "Prong base Ø", 0.4, 2.5, 0.05, "mm"),
              num("aboveGirdle", "Height above girdle", 0, 3, 0.05, "mm"),
              flag("autoHeight", "Sit on support", "Reach down to the rail / curve the stone sits on"),
              when(num("overall", "Overall height", 0.5, 20, 0.05, "mm", "Girdle down to the bottom rail"), "autoHeight=0"),
              num("basket", "Basket taper", 0, 0.9, 0.01, "", "How much the prongs pull in toward the base"),
              num("bend", "Prong bend", -1.5, 1.5, 0.05, "mm"),
              num("rails", "Gallery rails", 0, 3, 1),
              num("railSize", "Rail Ø", 0.3, 2, 0.05, "mm"),
              pick("baseStyle", "Base style", {{"ring", "Bottom rail"}, {"point", "Prongs meet at base"}}),
              num("baseWidth", "Base width", 0.8, 12, 0.05, "mm", "On a ring the basket narrows to this at the shank, so every prong ends inside the band: keep it under the shank's top width"),
              metalParam()};
  b.defaults = {{"gem", std::string()}, {"prongs", 4.0}, {"offset", 45.0}, {"tip", 1.0}, {"base", 0.9}, {"aboveGirdle", 0.6}, {"autoHeight", true},
                {"overall", 3.5}, {"basket", 0.45}, {"bend", 0.0}, {"rails", 1.0}, {"railSize", 0.7}, {"baseStyle", std::string("ring")}, {"baseWidth", 2.0}, {"metal", std::string("au18w")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto gem = c.input(n.str("gem"), Kind::Gems, err);
    if (!gem) return fail("pick a gem (" + err + ")");
    std::vector<Mesh> heads;
    for (auto& gi : gem->gems) {
      const GemTemplate& t = gemTemplate(gi.spec);
      const double gz = t.girdle / 2, tipR = n.num("tip") / 2, baseR = n.num("base") / 2;
      // on a ring the base stops up to 0.6 mm short of the finger side (buried in the shank, not showing in the hole),
      // but stays 1 mm under the culet so the stone's seat hole can't cut the base ring apart
      const double overall = n.flag("autoHeight") && gi.rest > t.pav * 0.8 ? std::min(gi.rest, std::max(t.pav + gz + 1.0, gi.rest - 0.6)) : std::max(n.num("overall"), t.pav + gz + 0.3);
      const double basket = n.num("basket"), bend = n.num("bend");
      const int count = std::max(2, int(n.num("prongs")));
      const bool point = n.str("baseStyle") == "point";
      std::vector<Manifold> parts;
      // standing on a ring (the stone rests on its rail): the base must fit inside the shank's width, or the outer
      // prongs come down beside the band instead of into it
      const bool onRing = n.flag("autoHeight") && gi.rest > t.pav * 0.8;
      double rMax = 0;
      for (auto& q : t.outline) rMax = std::max(rMax, std::hypot(q.x, q.y));
      const double baseCap = onRing ? std::max(baseR * 0.6, n.num("baseWidth") / 2 - baseR) : 1e9;  // prong centres at the base
      auto radiusAt = [&](double r0, double z) {  // prong centre radius at height z (girdle → base)
        double s = std::clamp((-gz - z) / std::max(0.01, overall - gz), 0.0, 1.0);
        const double end = point ? baseR * 0.4 : std::min(r0 * (1 - basket) + baseR * 0.5, baseCap * r0 / std::max(1e-9, rMax));
        return lerp(r0 + baseR * 0.25, end, s);
      };
      for (int k = 0; k < count; k++) {
        double az = (n.num("offset") + 360.0 * k / count) * DEG;
        V3 d{std::cos(az), std::sin(az), 0};
        double r0 = outlineRadius(t.outline, az), hag = n.num("aboveGirdle");
        std::vector<V3> path{d * (r0 + tipR * 0.3 - hag * 0.45) + V3{0, 0, gz + hag}, d * (r0 + baseR * 0.25) + V3{0, 0, -gz}};
        std::vector<double> radii{tipR, lerp(tipR, baseR, 0.3)};
        V3 m = path.back(), e = d * radiusAt(r0, -overall) + V3{0, 0, -overall}, ctrl = (m + e) * 0.5 + d * bend;
        for (int i = 1; i <= 8; i++) {
          double s = i / 8.0;
          V3 q = m * ((1 - s) * (1 - s)) + ctrl * (2 * s * (1 - s)) + e * (s * s);
          const double rad = lerp(radii[1], baseR, s);
          // below the bearing notch a prong runs outside the pavilion: grazing it would leave knife-thin lips along the cut
          if (const double below = -gz - q.z; below > 0.3 && below < t.pav) {
            const double out = r0 * (1 - below / t.pav) + rad + 0.05, now = std::hypot(q.x, q.y);
            if (now < out) q = V3{d.x * out, d.y * out, q.z};
          }
          path.push_back(q);
          radii.push_back(rad);
        }
        parts.push_back(tube(path, radii));
      }
      const double railR = n.num("railSize") / 2, r0 = outlineRadius(t.outline, 0) + 1e-9;
      const int rails = int(n.num("rails"));
      for (int i = 1; i <= rails; i++) {
        double z = lerp(-gz - t.pav * 0.35, -overall + railR * 2.5, double(i) / (rails + 1));
        parts.push_back(toManifold(loopWire(t.outline, radiusAt(r0, z) / r0, z, railR)));
      }
      if (!point) parts.push_back(toManifold(loopWire(t.outline, radiusAt(r0, -overall + baseR) / r0, -overall + baseR, std::max(railR, baseR * 0.9))));
      else parts.push_back(Manifold::Sphere(baseR * 1.3, 24).Translate({0, 0, -overall + baseR}));
      Manifold h = Manifold::BatchBoolean(parts, manifold::OpType::Add);
      h = h - toManifold(gemCutter(gi.spec, CutStyle::Hug, 12, 0, 1.0));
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

BuilderDef prongPlacer() {
  BuilderDef b{"prongPlacer", "Prong Placer", "Settings", "Pick a line or group of gems (several sets for a cluster): shared prongs, a cluster, or 2/4/6 per stone"};
  b.params = {ref("gems", "Gems", Kind::Gems, true),
              pick("layout", "Prong layout", {{"shared", "Shared between stones"}, {"cluster", "Cluster (shared wherever stones meet)"}, {"two", "2 per stone"},
                                               {"four", "4 per stone"}, {"six", "6 per stone"}, {"custom", "Prong Guides (your own angles)"}}),
              when([] { ParamDef d{"angles", "Prong angles", PKind::Text}; d.tip = "Directions round each stone in degrees, e.g. 0, 72, 144, 216, 288"; return d; }(), "layout=custom"),
              pick("tip", "Prong tip", {{"round", "Round"}, {"claw", "Claw (pointed, over the girdle)"}, {"flat", "Flat tab"}}),
              num("dia", "Prong Ø", 0.3, 2, 0.05, "mm"),
              num("above", "Height above girdle", 0, 3, 0.05, "mm"),
              num("below", "Depth below girdle", 0.2, 10, 0.05, "mm"),
              num("nudge", "Nudge into stone", 0, 0.9, 0.05, "", "How far prongs overlap the girdle (fraction of prong Ø)"),
              flag("rails", "Connect with rails", "Wires joining the prong bases (tennis lines, eternity)"),
              when(num("railDia", "Rail Ø", 0.3, 2, 0.05, "mm"), "rails=1"),
              flag("reach", "Reach the shank", "A stone standing on a ring rail: the prongs carry on down into the band"),
              when(num("baseWidth", "Base width", 0.8, 12, 0.05, "mm", "Keep it under the shank's top width"), "reach=1"),
              metalParam()};
  b.defaults = {{"gems", std::string()}, {"layout", std::string("shared")}, {"angles", std::string("0, 90, 180, 270")}, {"tip", std::string("round")}, {"dia", 0.7}, {"above", 0.45}, {"below", 1.6}, {"nudge", 0.35}, {"rails", false},
                {"railDia", 0.7}, {"reach", true}, {"baseWidth", 2.0}, {"metal", std::string("au18w")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    // one set, or several (a cluster's centre and its petals): their stones are held together
    std::vector<GemInst> all;
    bool loop = false;
    const auto ids = n.list("gems");
    for (auto& id : ids) {
      auto g = c.input(id, Kind::Gems, err);
      if (!g) return fail("pick gems (" + err + ")");
      all.insert(all.end(), g->gems.begin(), g->gems.end());
      loop = ids.size() == 1 && g->loop;
    }
    if (all.empty()) return fail("pick gems");
    ProngSpec ps{n.str("layout"), n.num("dia"), n.num("above"), n.num("below"), n.num("nudge"), n.flag("rails"), n.num("railDia")};
    ps.reach = n.flag("reach");
    ps.baseWidth = n.num("baseWidth");
    ps.tip = n.str("tip");
    {  // "0, 72, 144" or "0 72 144": every number is a direction
      std::string a = n.str("angles");
      std::replace(a.begin(), a.end(), ',', ' ');
      std::istringstream in(a);
      for (double d; in >> d;) if (ps.angles.size() < 24) ps.angles.push_back(d);
    }
    if (ps.layout == "custom" && ps.angles.empty()) return fail("type the prong angles, e.g. 0, 90, 180, 270");
    Manifold m = prongsFor(all, loop, ps);
    m = m - cuttersFor(all, CutStyle::Hug, 6, 0, 1.0);
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(m);
    for (auto& id : ids) o.owns.insert(id);
    return o;
  };
  return b;
}

// MatrixGold Gallery Rail: wire loops following the stone's outline under the girdle
BuilderDef galleryRail() {
  BuilderDef b{"galleryRail", "Gallery Rail", "Settings", "Pick the gem(s): wire rails that follow the stone's outline under the girdle"};
  b.params = {ref("gem", "Gem", Kind::Gems), num("rails", "Rails", 1, 3, 1), num("depth", "First rail depth", 0.05, 0.9, 0.01, "", "Down the pavilion: 0 = at the girdle, 1 = at the culet"),
              num("step", "Rail spacing", 0.3, 4, 0.05, "mm"), num("clear", "Clearance", 0, 1.5, 0.02, "mm", "Space between the stone and the wire"),
              num("wire", "Wire Ø", 0.3, 2, 0.05, "mm"), metalParam()};
  b.defaults = {{"gem", std::string()}, {"rails", 1.0}, {"depth", 0.3}, {"step", 0.9}, {"clear", 0.05}, {"wire", 0.7}, {"metal", std::string("au18w")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto gem = c.input(n.str("gem"), Kind::Gems, err);
    if (!gem) return fail("pick a gem (" + err + ")");
    std::vector<Mesh> out;
    for (auto& gi : gem->gems) {
      const GemTemplate& t = gemTemplate(gi.spec);
      const double gz = t.girdle / 2, r = n.num("wire") / 2;
      double R = 0;
      for (auto& q : t.outline) R = std::max(R, std::hypot(q.x, q.y));
      std::vector<Manifold> rails;
      for (int k = 0; k < int(n.num("rails")); k++) {
        const double down = n.num("depth") * t.pav + k * n.num("step");
        if (down > t.pav * 0.97) break;
        const double z = -gz - down, frac = 1 - down / t.pav;  // the pavilion's size at that depth (it narrows to the culet)
        // clearance measured square to the sloping pavilion, or the wire's upper side runs into the stone
        const double slope = R / std::max(0.05, t.pav);
        const double scale = std::max(0.05, (R * frac + (n.num("clear") + r) * std::sqrt(1 + slope * slope)) / R);
        rails.push_back(toManifold(loopWire(t.outline, scale, z, r)));
      }
      if (rails.empty()) continue;
      out.push_back(transform(fromManifold(Manifold::BatchBoolean(rails, manifold::OpType::Add)), gi.frame));
    }
    if (out.empty()) return fail("no rail fits: make the depth or spacing smaller");
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = concat(out);
    return o;
  };
  return b;
}

// MatrixGold Under Bezel: a collar under the girdle that follows the pavilion (the stone sits on it; open above)
BuilderDef underBezel() {
  BuilderDef b{"underBezel", "Under Bezel", "Settings", "Pick the gem(s): a tapered collar under the girdle, following the pavilion"};
  b.params = {ref("gem", "Gem", Kind::Gems), num("start", "Starts below girdle", 0, 3, 0.05, "mm"), num("height", "Height", 0.4, 10, 0.05, "mm"),
              num("wall", "Wall thickness", 0.3, 3, 0.05, "mm"), num("clear", "Clearance", 0, 1, 0.02, "mm"), metalParam()};
  b.defaults = {{"gem", std::string()}, {"start", 0.1}, {"height", 1.8}, {"wall", 0.6}, {"clear", 0.03}, {"metal", std::string("au18w")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto gem = c.input(n.str("gem"), Kind::Gems, err);
    if (!gem) return fail("pick a gem (" + err + ")");
    std::vector<Mesh> out;
    for (auto& gi : gem->gems) {
      const GemTemplate& t = gemTemplate(gi.spec);
      const double gz = t.girdle / 2;
      double R = 0;
      for (auto& q : t.outline) R = std::max(R, std::hypot(q.x, q.y));
      const double zTop = -gz - n.num("start"), zBot = zTop - n.num("height");
      auto scaleAt = [&](double z) { return std::max(0.08, 1 - (-gz - z) / t.pav); };  // pavilion size at depth
      const double sTop = scaleAt(zTop), sBot = scaleAt(zBot), clear = n.num("clear"), wall = n.num("wall");
      CrossSection cs = outlineSection(t.outline);
      // built from the bottom up, each wall scaled to the pavilion at its height
      auto ring = [&](double s, double grow) { return cs.Scale({s, s}).Offset(clear + grow, CrossSection::JoinType::Round, 2, 96); };
      const CrossSection outerBot = ring(sBot, wall), innerBot = ring(sBot, 0);
      const double k = sTop / sBot;  // how much bigger the top is
      Manifold body = Manifold::Extrude(outerBot.ToPolygons(), zTop - zBot, 0, 0, {k, k}).Translate({0, 0, zBot}) -
                      Manifold::Extrude(innerBot.ToPolygons(), zTop - zBot + 0.02, 0, 0, {k, k}).Translate({0, 0, zBot - 0.01});
      body = body - toManifold(gemCutter(gi.spec, CutStyle::Hug, 0.01, 0, 1.0));
      out.push_back(transform(fromManifold(body), gi.frame));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = concat(out);
    return o;
  };
  return b;
}

BuilderDef bezel() {
  BuilderDef b{"bezel", "Bezel", "Settings", "Pick the gem(s): a metal wall that wraps the girdle (any shape)"};
  b.params = {ref("gem", "Gem", Kind::Gems),
              num("wall", "Wall thickness", 0.2, 3, 0.05, "mm"),
              num("gap", "Girdle offset", 0, 0.5, 0.01, "mm", "Clearance between stone and wall"),
              num("lip", "Lip over crown", 0.05, 1.2, 0.05, "mm", "How far the bezel edge covers the crown, where the metal over it can be 0.6 mm or more (else the setter burnishes the wall over)"),
              num("above", "Height above girdle", 0, 3, 0.05, "mm"),
              num("below", "Depth below girdle", 0.3, 15, 0.05, "mm"),
              flag("hole", "Light hole", "Open back so light reaches the stone"),
              num("baseTaper", "Base taper", 0.5, 1, 0.01, "", "Bottom size relative to the top"),
              metalParam()};
  b.defaults = {{"gem", std::string()}, {"wall", 0.6}, {"gap", 0.03}, {"lip", 0.3}, {"above", 0.55}, {"below", 2.5}, {"hole", true}, {"baseTaper", 0.85}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto gem = c.input(n.str("gem"), Kind::Gems, err);
    if (!gem) return fail("pick a gem (" + err + ")");
    std::vector<Mesh> out;
    for (auto& gi : gem->gems) {
      const GemTemplate& t = gemTemplate(gi.spec);
      CrossSection cs = outlineSection(t.outline);
      const double gz = t.girdle / 2, top = gz + n.num("above"), bottom = -gz - n.num("below");
      const double R = std::max(0.5, outlineRadius(t.outline, 0));
      double far = 0.5;  // the stone's longest radius: the clearance (a scale) is the set gap there and less elsewhere, so the
      for (auto& q : t.outline) far = std::max(far, std::hypot(q.x, q.y));  // wall is never thinner than set on long stones
      auto outer = cs.Offset(n.num("gap") + n.num("wall"), CrossSection::JoinType::Round, 2, 96).ToPolygons();
      // full wall around the girdle and seat, tapering only below them (scaling the bottom down: built top-down, flipped)
      const double tp = n.num("baseTaper"), straight = std::max(bottom, -gz - 0.5);
      Manifold body = Manifold::Extrude(outer, top - straight).Translate({0, 0, straight});
      if (straight > bottom) body = body + Manifold::Extrude(outer, straight - bottom, 0, 0, {tp, tp}).Mirror({0, 0, 1}).Translate({0, 0, straight});
      const Manifold stoneCut = toManifold(gemCutter(gi.spec, CutStyle::Hug, 0.01, 0, 1 + n.num("gap") / far));
      body = body - stoneCut;
      // open above the crown, and wherever the crown comes within kLipMin of the top: a lip over the crown is only made
      // where it can be cast (cast-gold minimum wall); elsewhere the setter burnishes the straight wall over the stone
      constexpr double kLipMin = 0.6;
      CrossSection window = cs.Offset(-n.num("lip"), CrossSection::JoinType::Round, 2, 96);
      window = window + stoneCut.Slice(std::max(top - kLipMin, gz + 0.001));  // bezel too low for a castable lip: no lip
      if (!window.IsEmpty()) body = body - Manifold::Extrude(window.ToPolygons(), 30).Translate({0, 0, gz});  // down to the crown: no ledge over it
      if (n.flag("hole")) {
        auto light = cs.Offset(-std::max(0.35, R * 0.35), CrossSection::JoinType::Round, 2, 96).ToPolygons();
        if (!light.empty()) body = body - Manifold::Extrude(light, 40).Translate({0, 0, -30});
      }
      out.push_back(transform(fromManifold(body), gi.frame));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = concat(out);
    o.owns.insert(n.str("gem"));
    return o;
  };
  return b;
}

}  // namespace facet
