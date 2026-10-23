// Gems (Matrix "Gems"): free gem, gems on any curve, halo for any centre shape.
#include "builder_util.h"

namespace facet {
using namespace bu;

BuilderDef gemFree() {
  BuilderDef b{"gem", "Gem", "Gems", "A stone anywhere: pendants, earrings, clusters. Position and rotate it freely."};
  b.params = gemParams();
  for (auto& p : placeParams()) b.params.push_back(p);
  b.params.push_back(num("rest", "Support depth", 0, 30, 0.05, "mm", "Girdle down to what it sits on (heads use this when 'Sit on support' is on)"));
  b.params.push_back(flag("autoSeat", "Cut seat in metal"));
  b.defaults = gemDefaults();
  for (auto& [k, v] : placeDefaults()) b.defaults[k] = v;
  b.defaults["rest"] = 0.0;
  b.defaults["autoSeat"] = true;
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx&) {
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    o.gems.push_back({specFrom(n), placeFrom(n), n.num("rest")});
    return o;
  };
  return b;
}

BuilderDef gemsOnCurve() {
  BuilderDef b{"gemsOnCurve", "Gems on Curve", "Gems", "Pick any curve: necklace lines, eternity bands, pavé rows, halos, tapered lines"};
  b.params = {ref("curve", "Curve", Kind::Curve)};
  for (auto& p : gemParams()) b.params.push_back(p);
  for (auto& p : std::vector<ParamDef>{
           num("endSize", "End size (taper)", 0, 40, 0.05, "mm", "0 = no taper; otherwise the size at the end of the line"),
           num("midSize", "Middle size (taper)", 0, 40, 0.05, "mm", "0 = straight taper; otherwise the size in the middle (graduated line)"),
           num("start", "Start position", 0, 1, 0.005, "", "Fraction of the curve where the line starts"),
           num("end", "End position", 0, 2, 0.005, "", "Fraction of the curve where it ends; past 1 carries on round a closed curve (a half eternity centred on top: 0.75 → 1.25)"),
           num("gap", "Spacing", 0, 10, 0.01, "mm", "Gap between girdles"),
           pick("method", "Spacing method", {{"fit", "Fit (justify to fill)"}, {"fixed", "Fixed spacing"}, {"count", "Fixed count"}}),
           when(num("count", "Count", 1, 2000, 1), "method=count"),
           pick("orient", "Orientation", {{"out", "Away from centre (ring, bangle)"}, {"up", "Plane normal (flat piece, necklace)"}, {"down", "Opposite normal"}, {"in", "Toward centre"}}),
           pick("place", "Placement", {{"girdle", "Girdle on curve"}, {"table", "Table on curve"}, {"culet", "Culet on curve"}}),
           num("offset", "Placement offset", -20, 20, 0.01, "mm", "Extra distance along the stone's axis"),
           num("lineRows", "Rows", 1, 12, 1, "", "Rows of stones side by side"),
           when(num("rowGap", "Row spacing", 0, 10, 0.01, "mm"), "lineRows!=1"),
           num("rotation", "Rotation", -180, 180, 1, "°"),
           flag("autoSeat", "Cut seats in metal")})
    b.params.push_back(p);
  b.defaults = gemDefaults();
  b.defaults["L"] = 2.0;
  b.defaults["W"] = 2.0;
  b.defaults.insert({{"curve", std::string()}, {"endSize", 0.0}, {"midSize", 0.0}, {"start", 0.0}, {"end", 1.0}, {"gap", 0.25}, {"method", std::string("fit")},
                     {"count", 10.0}, {"orient", std::string("up")}, {"place", std::string("girdle")}, {"offset", 0.0}, {"lineRows", 1.0}, {"rowGap", 0.25},
                     {"rotation", 0.0}, {"autoSeat", true}});
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    GemSpec base = specFrom(n);
    const double s0 = base.L, s2 = n.num("endSize") > 0 ? n.num("endSize") : s0, s1 = n.num("midSize") > 0 ? n.num("midSize") : (s0 + s2) / 2;
    const double ratioWL = base.W / base.L;
    auto sizeAt = [&](double t) { return t < 0.5 ? lerp(s0, s1, smooth(t * 2)) : lerp(s1, s2, smooth(t * 2 - 1)); };
    auto specOf = [&](double size) { GemSpec s = base; s.L = size; s.W = size * ratioWL; return s; };
    const std::string orient = n.str("orient"), place = n.str("place");
    auto gemFrame = [&](double u, const GemSpec& s) {
      Frame f = cv.frame(u);  // x tangent, y plane normal, z outward
      Frame g;
      if (orient == "out" || orient == "in") { V3 z = orient == "out" ? f.z : -f.z; g = {f.o, f.x, cross(z, f.x), z}; }
      else { V3 z = orient == "up" ? f.y : -f.y; g = {f.o, f.x, cross(z, f.x), z}; }
      const GemTemplate& t = gemTemplate(s);
      double shift = place == "culet" ? t.pav + t.girdle / 2 : place == "table" ? -(t.crown + t.girdle / 2) : 0;
      g.o = g.o + g.z * (shift + n.num("offset"));
      return std::pair{g.spin(n.num("rotation")), std::fabs(shift + n.num("offset"))};
    };
    // arc length of the path traced by gem centres (so outward-facing gems on a ring don't overlap)
    double u0 = n.num("start"), u1 = std::max(u0 + 1e-3, cv.closed ? std::min(n.num("end"), u0 + 1) : std::min(n.num("end"), 1.0));
    bool full = cv.closed && u0 <= 1e-6 && u1 >= 1 - 1e-6;
    const int M = 3000;
    std::vector<double> us(M + 1), S(M + 1, 0);
    V3 prev{};
    for (int i = 0; i <= M; i++) {
      us[i] = lerp(u0, u1, double(i) / M);
      V3 p = gemFrame(us[i], specOf(s0)).first.o;
      if (i) S[i] = S[i - 1] + len(p - prev);
      prev = p;
    }
    const double total = S[M];
    auto uAt = [&](double s) {
      s = std::clamp(s, 0.0, total);
      size_t i = std::upper_bound(S.begin(), S.end(), s) - S.begin();
      if (i == 0) return us[0];
      if (i > size_t(M)) return us[M];
      double d = S[i] - S[i - 1];
      return lerp(us[i - 1], us[i], d > 0 ? (s - S[i - 1]) / d : 0);
    };
    // lay out positions along the path
    const double gap = n.num("gap");
    std::vector<double> pos;
    std::string method = n.str("method");
    if (method == "count") {
      int k = std::max(1, int(n.num("count")));
      for (int i = 0; i < k; i++) pos.push_back(full ? total * i / k : (k == 1 ? total / 2 : total * i / (k - 1)));
    } else {
      double s = full ? 0 : sizeAt(0) / 2;
      while (true) {
        double size = sizeAt(total > 0 ? s / total : 0);
        if (!full && s + size / 2 > total + 1e-6) break;
        if (full && !pos.empty() && s > total - (size + gap) + 1e-6) break;
        pos.push_back(s);
        double nextSize = sizeAt(std::min(1.0, (s + size + gap) / std::max(total, 1e-9)));
        s += (size + nextSize) / 2 + gap;
        if (pos.size() > 5000) break;
      }
      if (method == "fit" && pos.size() > 1) {  // justify: spread leftover space evenly
        if (full) { for (size_t i = 0; i < pos.size(); i++) pos[i] = total * i / pos.size(); }
        else {
          double first = pos.front(), last = pos.back(), want = total - sizeAt(1) / 2;
          for (auto& p : pos) p = first + (p - first) * (want - first) / std::max(1e-9, last - first);
        }
      }
    }
    if (pos.empty()) return fail("curve too short for these stones");
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    o.loop = full;
    const int rows = std::max(1, int(n.num("lineRows")));
    for (int r = 0; r < rows; r++)
      for (double s : pos) {
        double t = total > 0 ? s / total : 0, size = sizeAt(t);
        GemSpec sp = specOf(size);
        auto [g, rest] = gemFrame(uAt(s), sp);
        g.o = g.o + g.y * ((r - (rows - 1) / 2.0) * (size * ratioWL + n.num("rowGap")));
        o.gems.push_back({sp, g, rest});
      }
    return o;
  };
  return b;
}

BuilderDef halo() {
  BuilderDef b{"halo", "Halo", "Gems", "Pick the centre gem: a ring of small stones around any shape, with metal and prongs"};
  b.params = {ref("gem", "Centre gem", Kind::Gems),
              num("size", "Halo stone size", 0.6, 4, 0.05, "mm"),
              pick("stone", "Stone", opts(stones())),
              num("gap", "Gap to centre", 0, 3, 0.01, "mm", "Centre girdle to halo girdles"),
              num("spacing", "Stone spacing", 0, 1, 0.01, "mm"),
              num("drop", "Height offset", -6, 2, 0.05, "mm", "Halo girdles relative to the centre girdle (negative = lower)"),
              num("wall", "Metal around stones", 0.1, 1.5, 0.05, "mm"),
              num("depth", "Metal depth", 0.4, 6, 0.05, "mm", "How far the halo metal reaches below the stones"),
              pick("prongs", "Prongs", {{"shared", "Shared prongs"}, {"none", "No prongs (channel)"}}),
              num("prongDia", "Prong Ø", 0.3, 1.2, 0.05, "mm"),
              metalParam()};
  b.defaults = {{"gem", std::string()}, {"size", 1.2}, {"stone", std::string("diamond")}, {"gap", 0.35}, {"spacing", 0.12}, {"drop", -0.6}, {"wall", 0.35},
                {"depth", 1.4}, {"prongs", std::string("shared")}, {"prongDia", 0.55}, {"metal", std::string("au18w")}};
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto centre = c.input(n.str("gem"), Kind::Gems, err);
    if (!centre) return fail("pick a centre gem (" + err + ")");
    Output o;
    o.kind = Kind::Gems;
    o.loop = true;
    o.metal = n.str("metal");
    o.owns = {n.str("gem"), n.id};
    std::vector<Mesh> metal;
    const double s = n.num("size"), gap = n.num("gap"), wall = n.num("wall");
    GemSpec hs{"diamond", "round", s, s, 61.5, n.str("stone")};
    const GemTemplate& ht = gemTemplate(hs);
    for (auto& cg : centre->gems) {
      const GemTemplate& ct = gemTemplate(cg.spec);
      CrossSection cs = outlineSection(ct.outline);
      auto mid = cs.Offset(gap + s / 2, CrossSection::JoinType::Round, 2, 96).ToPolygons();
      if (mid.empty()) continue;
      std::vector<V3> path;
      const double z = ct.girdle / 2 * 0 + n.num("drop");
      for (auto& q : mid[0]) path.push_back({q.x, q.y, z});
      Curve loop(path, true, V3{0, 0, 1});
      int count = std::max(3, int(std::floor(loop.length / (s + n.num("spacing")))));
      std::vector<GemInst> local;
      for (int i = 0; i < count; i++) {
        Frame f = loop.frame(double(i) / count);
        local.push_back({hs, {f.o, f.x, cross(V3{0, 0, 1}, f.x), {0, 0, 1}}, 0});
      }
      // metal: band under the stones between inner and outer walls
      auto outer = cs.Offset(gap + s + wall, CrossSection::JoinType::Round, 2, 96), inner = cs.Offset(std::max(0.02, gap - wall), CrossSection::JoinType::Round, 2, 96);
      double top = z - ht.girdle / 2 - ht.crown * 0.1, bottom = z - ht.girdle / 2 - n.num("depth");
      Manifold band = Manifold::Extrude((outer - inner).ToPolygons(), top - bottom).Translate({0, 0, bottom});
      if (n.str("prongs") == "shared") band = band + prongsFor(local, true, {"shared", n.num("prongDia"), ht.crown * 0.55, n.num("depth") * 0.9, 0.25, false, 0});
      band = band - cuttersFor(local, CutStyle::Open, 3, 0.8) - cuttersFor(local, CutStyle::Hug, 3, 0, 1.0);
      metal.push_back(transform(fromManifold(band), cg.frame));
      for (auto& g : local) o.gems.push_back({g.spec, {cg.frame.apply(g.frame.o), cg.frame.x * g.frame.x.x + cg.frame.y * g.frame.x.y + cg.frame.z * g.frame.x.z,
                                                       cg.frame.x * g.frame.y.x + cg.frame.y * g.frame.y.y + cg.frame.z * g.frame.y.z, cg.frame.z}, 0});
    }
    o.solid = concat(metal);
    return o;
  };
  return b;
}

}  // namespace facet
