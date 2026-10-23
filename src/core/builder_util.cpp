#include "builder_util.h"

#include <map>
#include <tuple>
#include "exchange.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace facet::bu {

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

Section sectionAt(const std::vector<Station>& st, double u, bool closed) {
  auto make = [](const Station& a, const Station& b, double t) {
    t = smooth(t);
    const auto &pa = resampledProfile(a.profile), &pb = resampledProfile(b.profile);
    Section s{std::vector<V2>(pa.size()), lerp(a.w, b.w, t), lerp(a.h, b.h, t)};
    for (size_t k = 0; k < pa.size(); k++) s.pts[k] = {lerp(pa[k].x, pb[k].x, t), lerp(pa[k].y, pb[k].y, t)};
    return s;
  };
  if (st.size() == 1) return make(st[0], st[0], 0);
  if (!closed) {
    if (u <= st.front().u) return make(st.front(), st.front(), 0);
    if (u >= st.back().u) return make(st.back(), st.back(), 0);
  }
  size_t i = 0;
  while (i + 1 < st.size() && st[i + 1].u <= u) i++;
  if (u < st.front().u || i == st.size() - 1) {  // wrap: last → first
    double span = st.front().u + 1 - st.back().u, d = u >= st.back().u ? u - st.back().u : u + 1 - st.back().u;
    return make(st.back(), st.front(), span > 0 ? d / span : 0);
  }
  double span = st[i + 1].u - st[i].u;
  return make(st[i], st[i + 1], span > 0 ? (u - st[i].u) / span : 0);
}

void drawProfile(const Curve& rail, const Station& s, std::vector<float>& lines) {
  Frame f = rail.frame(s.u);
  const auto& pts = profile(s.profile).pts;
  for (size_t k = 0; k < pts.size(); k++) {
    const V2 &p0 = pts[k], &p1 = pts[(k + 1) % pts.size()];
    V3 a = f.apply({0, p0.x * s.w, p0.y * s.h}), b = f.apply({0, p1.x * s.w, p1.y * s.h});
    lines.insert(lines.end(), {float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)});
  }
}

std::vector<ParamDef> gemParams() {
  std::vector<std::pair<std::string, std::string>> cuts{{"diamond", "Natural (by shape)"}};
  for (auto& c : cutStyles()) cuts.push_back({c.key, c.label});
  return {pick("cut", "Cut style", cuts),
          pick("shape", "Shape", opts(gemShapes())),
          num("L", "Length (Y)", 0.3, 40, 0.01, "mm"),
          when(num("taper", "Taper", 0.1, 1, 0.01, "", "Narrow end ÷ wide end"), "shape=taperedBaguette"),
          num("W", "Width (X)", 0.3, 40, 0.01, "mm", "Fancy shapes only (round/square shapes use Length)"),
          when(num("depth", "Depth % (Z)", 15, 120, 0.5, "%", "Total depth as % of width"), "cut!=pearl"),
          when(pick("stone", "Stone", opts(stones())), "cut!=pearl"),
          flag("detail", "Detailed proportions", "Table, crown, girdle, facet rows, culet"),
          when(num("table", "Table %", 0, 95, 0.5, "%", "0 = style default"), "detail=1"),
          when(num("crown", "Crown height %", 0, 60, 0.5, "%", "0 = style default"), "detail=1"),
          when(num("girdle", "Girdle %", 0, 15, 0.1, "%", "0 = style default"), "detail=1"),
          when(num("rows", "Facet rows / symmetry", 0, 32, 1, "", "Brilliant: 8, 12, 16-fold · Step: rows · Rose/Briolette: facets. 0 = default"), "detail=1"),
          when(num("culet", "Culet %", 0, 20, 0.5, "%", "Open culet size (old cuts)"), "detail=1")};
}
std::map<std::string, Value> gemDefaults() {
  return {{"cut", std::string("diamond")}, {"shape", std::string("round")}, {"L", 6.5}, {"W", 6.5}, {"depth", 61.5}, {"stone", std::string("diamond")},
          {"detail", false}, {"table", 0.0}, {"crown", 0.0}, {"girdle", 0.0}, {"rows", 0.0}, {"culet", 0.0}, {"taper", 0.6}};
}
GemSpec specFrom(const Node& n) {
  GemSpec s;
  s.shape = n.str("shape").empty() ? "round" : n.str("shape");
  s.cut = resolveCut(n.str("cut"), s.shape);
  s.L = n.num("L");
  bool square = gemShape(s.shape).ratio == 1 && s.shape != "heart" && s.shape != "trillion" && s.shape != "triangle";
  s.W = square || s.cut == "pearl" ? s.L : n.num("W");
  s.depth = s.cut == "pearl" ? 100 : n.num("depth");
  s.stone = s.cut == "pearl" ? "pearl" : n.str("stone");
  if (n.p.count("taper")) s.taper = n.num("taper");
  if (n.flag("detail")) { s.table = n.num("table"); s.crown = n.num("crown"); s.girdle = n.num("girdle"); s.rows = n.num("rows"); s.culet = n.num("culet"); }
  return s;
}

Manifold tube(const std::vector<V3>& path, const std::vector<double>& radii, int seg) {
  std::vector<Manifold> parts;
  for (size_t i = 0; i + 1 < path.size(); i++) {
    Manifold a = Manifold::Sphere(radii[i], seg).Translate(mv(path[i]));
    Manifold b = Manifold::Sphere(radii[i + 1], seg).Translate(mv(path[i + 1]));
    parts.push_back(Manifold::Hull({a, b}));
  }
  return parts.empty() ? Manifold() : Manifold::BatchBoolean(parts, manifold::OpType::Add);
}

Mesh loopWire(const std::vector<V2>& outline, double scale, double z, double r, int samples, int sides) {
  auto ol = resample(outline, samples);
  std::vector<std::vector<V3>> rings;
  for (size_t i = 0; i < ol.size(); i++) {
    V2 a = ol[(i + ol.size() - 1) % ol.size()], b = ol[(i + 1) % ol.size()];
    V3 t = norm({b.x - a.x, b.y - a.y, 0}), up{0, 0, 1}, out = norm(cross(t, up));
    V3 c{ol[i].x * scale, ol[i].y * scale, z};
    std::vector<V3> ring;
    for (int k = 0; k < sides; k++) { double ang = 2 * PI * k / sides; ring.push_back(c + out * (r * std::cos(ang)) + up * (r * std::sin(ang))); }
    rings.push_back(std::move(ring));
  }
  return loft(rings, true);
}

Manifold pipeAlong(const Curve& c, double r0, double r1, bool roundCaps, int sides) {
  int N = std::clamp(int(c.length / 0.12), 24, 900);
  std::vector<std::vector<V3>> rings;
  int count = c.closed ? N : N + 1;
  for (int i = 0; i < count; i++) {
    double u = double(i) / N;
    Frame f = c.frame(u);
    double r = c.closed ? r0 : lerp(r0, r1, u);
    std::vector<V3> ring;
    for (int k = 0; k < sides; k++) { double a = 2 * PI * k / sides; ring.push_back(f.o + f.y * (r * std::cos(a)) + f.z * (r * std::sin(a))); }
    rings.push_back(std::move(ring));
  }
  Manifold m = toManifold(loft(rings, c.closed));
  if (!c.closed && roundCaps) m = m + Manifold::Sphere(r0, sides).Translate(mv(c.at(0))) + Manifold::Sphere(r1, sides).Translate(mv(c.at(1)));
  return m;
}

std::vector<ParamDef> placeParams() {
  return {num("x", "Position X", -200, 200, 0.05, "mm"), num("y", "Position Y", -200, 200, 0.05, "mm"), num("z", "Position Z", -200, 200, 0.05, "mm"),
          num("rx", "Rotate X", -180, 180, 1, "°"), num("ry", "Rotate Y", -180, 180, 1, "°"), num("rz", "Rotate Z", -180, 180, 1, "°")};
}
std::map<std::string, Value> placeDefaults() { return {{"x", 0.0}, {"y", 0.0}, {"z", 0.0}, {"rx", 0.0}, {"ry", 0.0}, {"rz", 0.0}}; }
Frame placeFrom(const Node& n) { return placement({n.num("x"), n.num("y"), n.num("z")}, n.num("rx"), n.num("ry"), n.num("rz")); }

std::vector<ParamDef> planeParams() {
  return {pick("plane", "Plane", {{"top", "Top (XY)"}, {"front", "Front (XZ)"}, {"right", "Right (YZ)"}}),
          num("cx", "Centre X", -200, 200, 0.05, "mm"), num("cy", "Centre Y", -200, 200, 0.05, "mm"), num("cz", "Centre Z", -200, 200, 0.05, "mm")};
}
std::map<std::string, Value> planeDefaults() { return {{"plane", std::string("top")}, {"cx", 0.0}, {"cy", 0.0}, {"cz", 0.0}}; }
Frame planeFrom(const Node& n) { return planeFrame(n.str("plane"), {n.num("cx"), n.num("cy"), n.num("cz")}); }

Output curveOutput(std::vector<V3> pts, bool closed, V3 normal) {
  Output o;
  o.kind = Kind::Curve;
  if (pts.size() < 2) return fail("curve needs at least 2 points");
  o.curve = std::make_shared<Curve>(std::move(pts), closed, normal);
  o.curve->lines(o.lines);
  return o;
}

CrossSection outlineSection(const std::vector<V2>& o) {
  manifold::SimplePolygon poly;
  for (auto& q : o) poly.push_back({q.x, q.y});
  return CrossSection(manifold::Polygons{poly}, CrossSection::FillRule::NonZero);
}

Manifold cuttersFor(const std::vector<GemInst>& gems, CutStyle style, double up, double hole, double clear) {
  std::map<std::string, std::vector<Frame>> bySpec;
  std::map<std::string, GemSpec> specs;
  for (auto& g : gems) { bySpec[g.spec.key()].push_back(g.frame); specs[g.spec.key()] = g.spec; }
  std::vector<Manifold> parts;
  for (auto& [k, frames] : bySpec) {
    const Mesh& c = gemCutter(specs[k], style, up, hole, clear);
    for (auto& f : frames) parts.push_back(toManifold(transform(c, f)));
  }
  return parts.empty() ? Manifold() : Manifold::BatchBoolean(parts, manifold::OpType::Add);
}

Manifold prongsFor(const std::vector<GemInst>& gems, bool loop, const ProngSpec& p) {
  const double pr = p.dia / 2;
  std::vector<Manifold> parts;
  std::vector<V3> sideA, sideB;  // prong bases along each side (for rails)
  auto prong = [&](const GemInst& g, V3 c, V3 z) {
    const GemTemplate& t = gemTemplate(g.spec);
    double gz = t.girdle / 2;
    V3 top = c + z * (gz + p.above), bot = c - z * (gz + p.below);
    // which way the stone is from the prong, flat across the girdle: claws and tabs lean that way, over the stone
    V3 in = (g.frame.o - c) - z * dot(g.frame.o - c, z);
    in = len(in) > 1e-9 ? norm(in) : V3{};
    if (p.tip == "claw")  // tapers from the full prong at the girdle to a point hooked over the stone
      parts.push_back(Manifold::Hull({Manifold::Sphere(pr, 20).Translate(mv(bot)), Manifold::Sphere(pr, 20).Translate(mv(c + z * gz)),
                                      Manifold::Sphere(pr * 0.3, 12).Translate(mv(top + in * (pr * 0.9)))}));
    else if (p.tip == "flat") {  // a tab: the prong flattened across, folded a little over the girdle
      const V3 side = norm(cross(z, in.x == 0 && in.y == 0 && in.z == 0 ? g.frame.x : in));
      std::vector<Manifold> h;
      for (double s2 : {-1.0, 1.0}) {
        h.push_back(Manifold::Sphere(pr * 0.55, 12).Translate(mv(bot + side * (pr * 0.6 * s2))));
        h.push_back(Manifold::Sphere(pr * 0.45, 12).Translate(mv(top + in * (pr * 0.4) + side * (pr * 0.75 * s2))));
      }
      parts.push_back(Manifold::Hull(h));
    } else
      parts.push_back(Manifold::Hull({Manifold::Sphere(pr, 20).Translate(mv(bot)), Manifold::Sphere(pr * 1.05, 20).Translate(mv(top))}));
    return bot;
  };
  auto radiusToward = [&](const GemInst& g, V3 dirWorld) {
    const GemTemplate& t = gemTemplate(g.spec);
    return outlineRadius(t.outline, std::atan2(dot(dirWorld, g.frame.y), dot(dirWorld, g.frame.x)));
  };
  const size_t n = gems.size();
  std::vector<V3> feet;
  auto reachDown = [&](const GemInst& g) {
    const GemTemplate& t = gemTemplate(g.spec);
    return p.reach && g.rest - 0.6 > t.girdle / 2 + p.below + 0.2;
  };
  auto baseHalf = [&](const GemInst&) { return std::max(pr * 0.6, p.baseWidth / 2 - pr * 1.1); };
  if (p.layout == "cluster" && n >= 1) {
    // MatrixGold's Cluster Prong Placer: a prong in every gap where neighbouring stones meet (shared by 2 or 3 of
    // them), then more on the free side of any stone still held by fewer than three
    struct Spot { V3 at, z; const GemInst* g; };
    std::vector<Spot> spots;
    const double reach = pr * (1 - p.nudge);
    auto inside = [&](V3 q, const GemInst& g) {  // q (seen from above the stone) within its girdle plus the prong
      const V3 d = q - g.frame.o, flat = d - g.frame.z * dot(d, g.frame.z);
      return len(flat) < radiusToward(g, len(flat) > 1e-9 ? norm(flat) : g.frame.x) + reach - 1e-3;
    };
    for (size_t i = 0; i < n; i++)
      for (size_t j = i + 1; j < n; j++) {
        const GemInst &a = gems[i], &b = gems[j];
        const V3 along = b.frame.o - a.frame.o;
        const double dist = len(along);
        if (dist < 1e-6) continue;
        const V3 u = along * (1 / dist), z = norm(a.frame.z + b.frame.z), across = norm(cross(z, u));
        const double Ra = radiusToward(a, u), Rb = radiusToward(b, -u);
        if (dist - Ra - Rb > 2 * pr + 0.6) continue;  // not neighbours: too far apart to share a prong
        // the two points just outside both girdles, either side of the line between the stones
        const double ra = Ra + reach, rb = Rb + reach, x = (dist * dist + ra * ra - rb * rb) / (2 * dist);
        const double y = std::sqrt(std::max(ra * ra - x * x, (ra * 0.35) * (ra * 0.35)));
        for (double sgn : {-1.0, 1.0}) {
          const V3 q = a.frame.o + u * x + across * (y * sgn);
          bool blocked = false;  // a third stone sitting on that spot: the triple junction handles it
          for (size_t k = 0; k < n && !blocked; k++) if (k != i && k != j) blocked = inside(q, gems[k]);
          if (!blocked) spots.push_back({q, z, &a});
        }
      }
    // spots close together (three stones round one gap) become one prong between them
    std::vector<Spot> merged;
    std::vector<int> weight;
    for (auto& s2 : spots) {
      size_t k = 0;
      while (k < merged.size() && len(merged[k].at - s2.at) > p.dia * 1.15) k++;
      if (k == merged.size()) { merged.push_back(s2); weight.push_back(1); }
      else { merged[k].at = (merged[k].at * double(weight[k]) + s2.at) * (1.0 / (weight[k] + 1)); weight[k]++; }
    }
    // every stone held by at least three: add prongs where its girdle is free, as far from the others as possible
    for (auto& g : gems) {
      std::vector<double> held;
      for (auto& m : merged) {
        const V3 d = m.at - g.frame.o, flat = d - g.frame.z * dot(d, g.frame.z);
        if (len(flat) < radiusToward(g, len(flat) > 1e-9 ? norm(flat) : g.frame.x) + pr * 1.6) held.push_back(std::atan2(dot(flat, g.frame.y), dot(flat, g.frame.x)));
      }
      for (int tries = 0; held.size() < 3 && tries < 6; tries++) {
        double best = 0, bestGap = -1;
        for (int k = 0; k < 72; k++) {  // the free direction farthest from every prong it already has
          const double a = 2 * PI * k / 72;
          double gap = 2 * PI;
          for (double h : held) gap = std::min(gap, std::fabs(std::remainder(a - h, 2 * PI)));
          const V3 d = norm(g.frame.x * std::cos(a) + g.frame.y * std::sin(a));
          const V3 q = g.frame.o + d * (radiusToward(g, d) + reach);
          bool blocked = false;
          for (auto& o : gems) if (&o != &g) blocked |= inside(q, o);
          if (!blocked && gap > bestGap) bestGap = gap, best = a;
        }
        if (bestGap < 0) break;
        const V3 d = norm(g.frame.x * std::cos(best) + g.frame.y * std::sin(best));
        merged.push_back({g.frame.o + d * (radiusToward(g, d) + reach), g.frame.z, &g});
        held.push_back(best);
      }
    }
    for (auto& m : merged) prong(*m.g, m.at, m.z);
  } else if (p.layout == "custom" && !p.angles.empty()) {  // Prong Guides: the designer's own angles round every stone
    for (auto& g : gems)
      for (double deg : p.angles) {
        const V3 d = norm(g.frame.x * std::cos(deg * DEG) + g.frame.y * std::sin(deg * DEG));
        prong(g, g.frame.o + d * (radiusToward(g, d) + pr * (1 - p.nudge)), g.frame.z);
      }
  } else if (p.layout == "shared" && n >= 2) {
    size_t pairs = loop ? n : n - 1;
    for (size_t i = 0; i < pairs; i++) {
      const GemInst &a = gems[i], &b = gems[(i + 1) % n];
      V3 mid = (a.frame.o + b.frame.o) * 0.5, along = norm(b.frame.o - a.frame.o), z = norm(a.frame.z + b.frame.z);
      V3 across = norm(cross(z, along));
      double half = len(b.frame.o - a.frame.o) / 2, R = radiusToward(a, across);
      double s = std::sqrt(std::max(0.0, std::pow(R + pr * (1 - p.nudge), 2) - half * half));
      s = std::max(s, R * 0.35);
      sideA.push_back(prong(a, mid + across * s, z));
      sideB.push_back(prong(a, mid - across * s, z));
    }
    if (!loop) {  // end prongs
      for (int e = 0; e < 2; e++) {
        const GemInst& g = gems[e ? n - 1 : 0];
        V3 other = gems[e ? n - 2 : 1].frame.o, away = norm(g.frame.o - other), across = norm(cross(g.frame.z, away));
        for (int s = -1; s <= 1; s += 2) {
          V3 d = norm(away * 0.5 + across * (0.866 * s));
          V3 b = prong(g, g.frame.o + d * (radiusToward(g, d) + pr * (1 - p.nudge)), g.frame.z);
          (s < 0 ? sideB : sideA).insert(e ? (s < 0 ? sideB : sideA).end() : (s < 0 ? sideB : sideA).begin(), b);
        }
      }
    }
  } else {
    int each = p.layout == "two" ? 2 : p.layout == "six" ? 6 : 4;
    double start = each == 2 ? 90 : each == 6 ? 30 : 45;
    for (auto& g : gems) {
      V3 a0{}, b0{};
      int na = 0, nb = 0;
      for (int k = 0; k < each; k++) {
        double a = (start + 360.0 * k / each) * DEG;
        V3 d = norm(g.frame.x * std::cos(a) + g.frame.y * std::sin(a));
        V3 b = prong(g, g.frame.o + d * (radiusToward(g, d) + pr * (1 - p.nudge)), g.frame.z);
        if (std::sin(a) >= 0) sideA.push_back(b), a0 = a0 + b, na++;
        else sideB.push_back(b), b0 = b0 + b, nb++;
        if (reachDown(g)) {  // on into the shank: down and in to the base, which fits inside the band's width
          const V3 foot = g.frame.o - g.frame.z * (g.rest - 0.6) + d * baseHalf(g);  // 0.6 mm inside the shank, not through to the finger
          parts.push_back(Manifold::Hull({Manifold::Sphere(pr, 20).Translate(mv(b)), Manifold::Sphere(pr, 20).Translate(mv(foot))}));
          feet.push_back(foot);
        }
      }
      if (feet.size() >= 3) {  // a base ring through the feet makes it a basket that sits in the shank
        feet.push_back(feet.front());
        parts.push_back(tube(feet, std::vector<double>(feet.size(), pr * 0.9), 16));
      }
      feet.clear();
      // rails along each side alone would leave two loose loops: a bar under each stone joins them, where it clears the culet
      const GemTemplate& t = gemTemplate(g.spec);
      if (p.rails && na && nb && p.below >= t.pav + p.railDia / 2 + 0.1)
        parts.push_back(tube({a0 * (1.0 / na), b0 * (1.0 / nb)}, {p.railDia / 2, p.railDia / 2}, 16));
    }
  }
  if (p.rails && sideA.size() >= 2) {
    for (auto* side : {&sideA, &sideB}) {
      std::vector<V3> path = *side;
      if (loop) path.push_back(path.front());
      parts.push_back(tube(path, std::vector<double>(path.size(), p.railDia / 2), 16));
    }
  }
  return parts.empty() ? Manifold() : Manifold::BatchBoolean(parts, manifold::OpType::Add);
}

bool boundsOf(const Output& o, V3& lo, V3& hi) {
  lo = {1e18, 1e18, 1e18};
  hi = {-1e18, -1e18, -1e18};
  auto grow = [&](V3 p) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  };
  if (o.curve) for (auto& p : o.curve->pts) grow(p);
  for (size_t i = 0; i < o.solid.pos.size(); i += 3) grow({o.solid.pos[i], o.solid.pos[i + 1], o.solid.pos[i + 2]});
  for (auto& g : o.gems) {
    const Mesh& m = gemTemplate(g.spec).mesh;
    for (size_t i = 0; i < m.pos.size(); i += 3) grow(g.frame.apply({m.pos[i], m.pos[i + 1], m.pos[i + 2]}));
  }
  return lo.x <= hi.x;
}

Output transformOutput(const Output& in, const Frame& f, double s, bool mirror) {
  Output o = in;
  auto X = [&](V3 p) { if (mirror) p.x = -p.x; return f.apply(p * s); };
  auto R = [&](V3 v) { if (mirror) v.x = -v.x; return f.x * v.x + f.y * v.y + f.z * v.z; };
  if (in.curve) {
    std::vector<V3> pts;
    for (auto& p : in.curve->pts) pts.push_back(X(p));
    o.curve = std::make_shared<Curve>(std::move(pts), in.curve->closed, norm(R(in.curve->normal.value_or(V3{0, 0, 1}))));
  }
  if (!in.solid.empty()) {
    for (size_t i = 0; i < o.solid.pos.size(); i += 3) {
      V3 p = X({in.solid.pos[i], in.solid.pos[i + 1], in.solid.pos[i + 2]});
      o.solid.pos[i] = float(p.x); o.solid.pos[i + 1] = float(p.y); o.solid.pos[i + 2] = float(p.z);
    }
    if (mirror) for (size_t t = 0; t < o.solid.tri.size(); t += 3) std::swap(o.solid.tri[t + 1], o.solid.tri[t + 2]);
  }
  for (auto& g : o.gems) {
    Frame q{X(g.frame.o), R(g.frame.x), R(g.frame.y), R(g.frame.z)};
    if (mirror) q.x = -q.x;  // keep frames right-handed (gems are mirror-symmetric across their y axis)
    g.frame = q;
  }
  o.lines.clear();
  for (size_t i = 0; i < in.lines.size(); i += 3) {
    V3 p = X({in.lines[i], in.lines[i + 1], in.lines[i + 2]});
    o.lines.insert(o.lines.end(), {float(p.x), float(p.y), float(p.z)});
  }
  return o;
}

int springApart(std::vector<V3>& pts, const std::vector<V3>& normals, double minDist, int iterations) {
  const size_t n = pts.size();
  int tooClose = 0;
  for (int it = 0; it < iterations; it++) {
    // neighbours through a grid of minDist cells
    std::map<std::tuple<long, long, long>, std::vector<size_t>> grid;
    auto cell = [&](V3 p) { return std::make_tuple(std::lround(std::floor(p.x / minDist)), std::lround(std::floor(p.y / minDist)), std::lround(std::floor(p.z / minDist))); };
    for (size_t i = 0; i < n; i++) grid[cell(pts[i])].push_back(i);
    std::vector<V3> push(n, V3{0, 0, 0});
    tooClose = 0;
    for (size_t i = 0; i < n; i++) {
      auto [cx, cy, cz] = cell(pts[i]);
      for (long dx = -1; dx <= 1; dx++)
        for (long dy = -1; dy <= 1; dy++)
          for (long dz = -1; dz <= 1; dz++) {
            auto g = grid.find({cx + dx, cy + dy, cz + dz});
            if (g == grid.end()) continue;
            for (size_t j : g->second) {
              if (j <= i) continue;
              V3 d = pts[i] - pts[j];
              double l = len(d);
              if (l >= minDist - 1e-6) continue;
              tooClose++;
              if (l < 1e-9) { d = cross(normals[i], V3{1, 0, 0}); if (len(d) < 1e-6) d = cross(normals[i], V3{0, 1, 0}); l = 0; }
              const V3 u = norm(d) * ((minDist - l) * 0.5 * 1.05);
              push[i] = push[i] + u;
              push[j] = push[j] - u;
            }
          }
    }
    if (!tooClose) break;
    for (size_t i = 0; i < n; i++) pts[i] = pts[i] + push[i] - normals[i] * dot(push[i], normals[i]);  // slide along the surface
  }
  return tooClose;
}

// clicked points "x y z nx ny nz; …" (Sprue, Object on Surface, Pull / Push); the normal defaults to +Z
std::vector<std::pair<V3, V3>> pointsWithNormals(const std::string& txt) {
  std::vector<std::pair<V3, V3>> out;
  std::string t = txt;
  for (auto& ch : t) if (ch == ';') ch = '\n';
  std::stringstream ss(t);
  std::string line;
  while (std::getline(ss, line)) {
    std::stringstream ls(line);
    V3 p, n{0, 0, 1};
    if (!(ls >> p.x >> p.y >> p.z)) continue;
    if (!(ls >> n.x >> n.y >> n.z)) n = {0, 0, 1};
    out.push_back({p, len(n) > 1e-9 ? norm(n) : V3{0, 0, 1}});
  }
  return out;
}

}  // namespace facet::bu

namespace facet {
Frame nodeXform(const Node& n, double& scale, bool& identity) {
  Frame f;
  scale = n.p.count("_s") ? n.num("_s") : 1;
  if (scale <= 0) scale = 1;
  identity = std::fabs(scale - 1) < 1e-12;
  std::string s = n.str("_xf");
  if (s.empty()) return f;
  // older versions wrote "2,5" under a decimal-comma locale; numbers are separated by spaces, so a comma is a decimal point
  std::replace(s.begin(), s.end(), ',', '.');
  double m[12];
  int k = 0;
  std::stringstream ss(s);
  while (k < 12 && ss >> m[k]) k++;
  if (k < 12) return f;
  f.x = {m[0], m[3], m[6]};
  f.y = {m[1], m[4], m[7]};
  f.z = {m[2], m[5], m[8]};
  f.o = {m[9], m[10], m[11]};
  identity = identity && std::fabs(m[0] - 1) + std::fabs(m[4] - 1) + std::fabs(m[8] - 1) + std::fabs(m[1]) + std::fabs(m[2]) + std::fabs(m[3]) + std::fabs(m[5]) + std::fabs(m[6]) +
                             std::fabs(m[7]) + std::fabs(m[9]) + std::fabs(m[10]) + std::fabs(m[11]) < 1e-12;
  return f;
}
std::string xformString(const Frame& f) {
  const double v[12] = {f.x.x, f.y.x, f.z.x, f.x.y, f.y.y, f.z.y, f.x.z, f.y.z, f.z.z, f.o.x, f.o.y, f.o.z};
  std::string s;
  for (int i = 0; i < 12; i++) s += (i ? " " : "") + numText(v[i], 9);  // '.' in every locale: read back with C++ streams
  return s;
}

}  // namespace facet
