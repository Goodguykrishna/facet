// More MatrixGold-class commands: gems between curves, gem offset curve, pearl cup, prongs on surface, milgrain,
// rope, objects on curve, curve on object, outside ring rail, bend, flow along curve, scoop, signet ring, imported mesh.
#include <algorithm>
#include <sstream>

#include "builder_util.h"

namespace facet {
using namespace bu;

namespace {
std::vector<V3> parsePts(const std::string& txt, std::vector<V3>* normals) {
  std::vector<V3> pts;
  std::stringstream ss(txt);
  for (std::string item; pts.size() <= kMaxPoints && std::getline(ss, item, ';');) {  // one past the limit: callers refuse it
    std::stringstream is(item);
    double x, y, z, a, b, c;
    if (!(is >> x >> y >> z)) continue;
    pts.push_back({x, y, z});
    if (normals) normals->push_back(is >> a >> b >> c ? norm(V3{a, b, c}) : V3{0, 0, 1});
  }
  return pts;
}
bool rayMesh(const Mesh& m, V3 o, V3 d, V3& hit, V3& nrm) {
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
    if (std::fabs(tt) < best) { best = std::fabs(tt); hit = o + d * tt; nrm = norm(cross(e1, e2)); any = true; }
  }
  return any;
}
Output solidOut(const Node& n, Manifold m) {
  Output o;
  o.kind = Kind::Solid;
  o.metal = n.str("metal");
  o.solid = fromManifold(m);
  return o;
}
Frame frameOnN(V3 p, V3 n) {
  V3 x = norm(std::fabs(n.z) < 0.95 ? cross({0, 0, 1}, n) : cross({0, 1, 0}, n));
  return {p, x, cross(n, x), n};
}
}  // namespace

BuilderDef gemsBetweenCurves() {
  BuilderDef b{"gemsBetweenCurves", "Gems Between 2 Curves", "Gems", "Pick two curves: stones sized to fill the gap between them (graduated lines, tapered baguettes)"};
  b.params = {ref("railA", "First curve", Kind::Curve), ref("railB", "Second curve", Kind::Curve)};
  for (auto& p : gemParams()) if (p.key != "L" && p.key != "W") b.params.push_back(p);
  for (auto& p : std::vector<ParamDef>{num("fill", "Fill %", 40, 110, 1, "%", "Stone size as % of the gap"), num("along", "Length along line ×", 0.3, 3, 0.05, "", "Elongated shapes: length along the line vs across"),
                                       num("gap", "Spacing", 0, 3, 0.01, "mm"), pick("orient", "Orientation", {{"up", "Plane normal"}, {"out", "Away from centre"}}),
                                       num("offset", "Placement offset", -10, 10, 0.01, "mm"), flag("autoSeat", "Cut seats in metal")})
    b.params.push_back(p);
  b.defaults = gemDefaults();
  b.defaults["shape"] = std::string("baguette");
  b.defaults["cut"] = std::string("diamond");
  b.defaults["depth"] = 60.0;
  b.defaults.insert({{"railA", std::string()}, {"railB", std::string()}, {"fill", 90.0}, {"along", 0.6}, {"gap", 0.15}, {"orient", std::string("up")}, {"offset", 0.0}, {"autoSeat", true}});
  b.out = Kind::Gems;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto A = c.input(n.str("railA"), Kind::Curve, err);
    auto B = c.input(n.str("railB"), Kind::Curve, err);
    if (!A || !B) return fail("pick two curves (" + err + ")");
    const Curve &ca = *A->curve, &cb = *B->curve;
    const int M = 1500;
    std::vector<V3> bs;
    for (int i = 0; i <= M; i++) bs.push_back(cb.at(double(i) / M));
    struct S { V3 mid, across, along, up; double w; };
    std::vector<S> st;
    std::vector<double> len{0};
    for (int i = 0; i <= M; i++) {
      double u = double(i) / M;
      V3 a = ca.at(u), best = bs[0];
      double bd = 1e18;
      for (auto& q : bs) if (double d = facet::len(q - a); d < bd) { bd = d; best = q; }
      Frame f = ca.frame(u);
      V3 across = norm(best - a), up = n.str("orient") == "out" ? f.z : f.y;
      st.push_back({(a + best) * 0.5, across, norm(cross(across, up)), up, bd});
      if (i) len.push_back(len.back() + facet::len(st[i].mid - st[i - 1].mid));
    }
    const double total = len.back(), fill = n.num("fill") / 100, along = n.num("along"), gap = n.num("gap");
    GemSpec base = specFrom(n);
    bool round = gemShape(base.shape).ratio == 1 && base.shape != "heart";
    auto at = [&](double s) { size_t i = std::min<size_t>(M, size_t(std::upper_bound(len.begin(), len.end(), s) - len.begin())); return st[i ? i - 1 : 0]; };
    Output o;
    o.kind = Kind::Gems;
    o.autoSeat = n.flag("autoSeat");
    double s = 0;
    for (int guard = 0; guard < 2000; guard++) {
      S cur = at(s);
      double across = cur.w * fill, alongLen = round ? across : across * along;
      if (across < 0.3) { s += 0.2; if (s > total) break; continue; }
      if (s == 0) s = alongLen / 2;
      cur = at(s);
      across = cur.w * fill;
      alongLen = round ? across : across * along;
      if (s + alongLen / 2 > total) break;
      GemSpec g = base;
      g.L = across;  // local Y spans the gap
      g.W = alongLen;
      Frame f{cur.mid, cur.along, cur.across, cur.up};
      if (g.shape == "taperedBaguette") {
        // Matrix 4.0: each baguette is cut to the gap at its own two sides, so converging curves stay filled edge to edge
        const double wl = at(std::max(0.0, s - alongLen / 2)).w * fill, wr = at(std::min(total, s + alongLen / 2)).w * fill;
        g.L = alongLen;                  // its taper runs along the line
        g.W = std::max(wl, wr);          // across the gap at the wide side
        g.taper = std::min(wl, wr) / std::max(1e-9, g.W);
        f = Frame{cur.mid, cur.across, wr >= wl ? cur.along : -cur.along, cur.up};  // local +Y toward the wide side
      }
      const GemTemplate& t = gemTemplate(g);
      f.o = cur.mid + cur.up * n.num("offset");
      if (dot(cross(f.x, f.y), f.z) < 0) f.x = -f.x;
      (void)t;
      o.gems.push_back({g, f, t.pav});
      S nxt = at(s + alongLen);
      double nextAlong = round ? nxt.w * fill : nxt.w * fill * along;
      s += (alongLen + nextAlong) / 2 + gap;
    }
    if (o.gems.empty()) return fail("the curves are too close together for stones");
    return o;
  };
  return b;
}

BuilderDef gemOffsetCurve() {
  BuilderDef b{"gemOffsetCurve", "Gem Offset Curve", "Gems", "Pick a gem: a curve following its girdle at a distance (custom halos, bezels, galleries)"};
  b.params = {ref("gem", "Gem", Kind::Gems), num("dist", "Girdle spacing", -3, 15, 0.01, "mm"), num("z", "Z offset", -20, 20, 0.05, "mm"),
              num("index", "Which stone", 0, 500, 1, "", "For groups: index of the stone")};
  b.defaults = {{"gem", std::string()}, {"dist", 0.5}, {"z", 0.0}, {"index", 0.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto g = c.input(n.str("gem"), Kind::Gems, err);
    if (!g || g->gems.empty()) return fail("pick a gem (" + err + ")");
    const GemInst& gi = g->gems[std::min<size_t>(g->gems.size() - 1, size_t(n.num("index")))];
    const GemTemplate& t = gemTemplate(gi.spec);
    auto polys = outlineSection(t.outline).Offset(n.num("dist"), CrossSection::JoinType::Round, 2, 128).ToPolygons();
    if (polys.empty()) return fail("offset collapsed the outline");
    std::vector<V3> pts;
    for (auto& q : polys[0]) pts.push_back(gi.frame.apply({q.x, q.y, n.num("z")}));
    return curveOutput(std::move(pts), true, gi.frame.z);
  };
  return b;
}

BuilderDef pearlCup() {
  BuilderDef b{"pearlCup", "Pearl Cup", "Settings", "Pick a pearl (or any stone): a cup with a peg, optionally with an earring post"};
  b.params = {ref("gem", "Pearl", Kind::Gems), num("cover", "Coverage %", 10, 60, 1, "%"), num("wall", "Cup thickness", 0.3, 2, 0.05, "mm"),
              num("peg", "Peg Ø", 0.5, 2, 0.05, "mm"), num("pegLen", "Peg height %", 10, 90, 1, "%", "How far the peg goes into the pearl"),
              flag("post", "Add earring post"), when(num("postLen", "Post length", 4, 16, 0.1, "mm"), "post=1"), metalParam()};
  b.defaults = {{"gem", std::string()}, {"cover", 28.0}, {"wall", 0.5}, {"peg", 0.9}, {"pegLen", 45.0}, {"post", false}, {"postLen", 10.0}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto g = c.input(n.str("gem"), Kind::Gems, err);
    if (!g) return fail("pick a pearl (" + err + ")");
    std::vector<Mesh> parts;
    for (auto& gi : g->gems) {
      double R = gi.spec.W / 2, t = n.num("wall"), cut = -R + 2 * R * n.num("cover") / 100;
      Manifold cup = (Manifold::Sphere(R + t, 96) - Manifold::Sphere(R * 1.002, 96)).TrimByPlane({0, 0, -1}, -cut);
      Manifold peg = Manifold::Cylinder(R * n.num("pegLen") / 100 + R * 0.8, n.num("peg") / 2, n.num("peg") / 2, 24).Translate({0, 0, -R - t * 0.5});
      Manifold m = cup + peg;
      if (n.flag("post")) m = m + Manifold::Cylinder(n.num("postLen"), 0.45, 0.45, 24).Translate({0, 0, -R - t - n.num("postLen") + 0.2});
      parts.push_back(transform(fromManifold(m), gi.frame));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = concat(parts);
    o.owns.insert(n.str("gem"));
    return o;
  };
  return b;
}

BuilderDef prongsOnSurface() {
  BuilderDef b{"prongsOnSurface", "Prongs on Surface", "Settings", "Click on any metal to place individual prongs/beads exactly where you want"};
  b.params = {ParamDef{"points", "Points (x y z nx ny nz; …)", PKind::Text}, num("dia", "Prong Ø", 0.2, 3, 0.05, "mm"), num("height", "Height", 0.1, 6, 0.05, "mm"),
              num("taper", "Base scale", 0.3, 2, 0.05), num("sink", "Sink into surface", 0, 3, 0.05, "mm"), metalParam()};
  b.defaults = {{"points", std::string()}, {"dia", 0.7}, {"height", 0.9}, {"taper", 1.0}, {"sink", 0.4}, {"metal", std::string("au18w")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx&) {
    std::vector<V3> nrm;
    auto pts = parsePts(n.str("points"), &nrm);
    if (pts.empty()) return fail("click on the metal to place prongs");
    if (pts.size() > kMaxPoints) return fail("more than " + std::to_string(kMaxPoints) + " prongs");
    std::vector<Manifold> parts;
    const double r = n.num("dia") / 2;
    for (size_t i = 0; i < pts.size(); i++) {
      V3 bot = pts[i] - nrm[i] * n.num("sink"), top = pts[i] + nrm[i] * n.num("height");
      parts.push_back(Manifold::Hull({Manifold::Sphere(r * n.num("taper"), 20).Translate(mv(bot)), Manifold::Sphere(r, 20).Translate(mv(top))}));
    }
    return solidOut(n, Manifold::BatchBoolean(parts, manifold::OpType::Add));
  };
  return b;
}

BuilderDef milgrain() {
  BuilderDef b{"milgrain", "Milgrain", "Solids", "Pick a curve or edge line: a row of tiny beads along it"};
  b.params = {ref("curve", "Curve", Kind::Curve), num("dia", "Bead Ø", 0.15, 3, 0.01, "mm"), num("gap", "Gap", -0.3, 3, 0.01, "mm", "Negative = beads overlap (stronger)"),
              num("up", "Offset out", -5, 5, 0.01, "mm"), num("side", "Offset sideways", -10, 10, 0.01, "mm"), metalParam()};
  b.defaults = {{"curve", std::string()}, {"dia", 0.5}, {"gap", -0.05}, {"up", 0.0}, {"side", 0.0}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    const double d = n.num("dia"), pitch = std::max(0.05, d + n.num("gap"));
    if (cv.length / pitch > 20000) return fail("too many beads: the curve is too long for this bead size");
    int count = std::max(2, int(cv.length / pitch));
    std::vector<Manifold> beads;
    Manifold proto = Manifold::Sphere(d / 2, 16);
    for (int i = 0; i < count; i++) {
      Frame f = cv.frame(cv.closed ? double(i) / count : (i + 0.5) / count);
      beads.push_back(proto.Translate(mv(f.o + f.z * n.num("up") + f.y * n.num("side"))));
    }
    return solidOut(n, Manifold::BatchBoolean(beads, manifold::OpType::Add));
  };
  return b;
}

BuilderDef rope() {
  BuilderDef b{"rope", "Rope", "Solids", "Pick a curve: twisted strands along it (rope bands, twisted wire)"};
  b.params = {ref("curve", "Curve", Kind::Curve), num("dia", "Rope Ø", 0.4, 10, 0.05, "mm"), num("strands", "Strands", 2, 8, 1), num("pitch", "Twist length", 0.5, 30, 0.1, "mm", "Length of one full twist"),
              metalParam()};
  b.defaults = {{"curve", std::string()}, {"dia", 1.6}, {"strands", 3.0}, {"pitch", 4.0}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    const int k = std::max(2, int(n.num("strands")));
    const double R = n.num("dia") / 2, r = R * (k == 2 ? 0.52 : k == 3 ? 0.48 : 0.42), off = R - r;
    const int N = std::clamp(int(cv.length / 0.1), 200, 4000);
    double pitch = n.num("pitch");
    if (cv.closed) pitch = cv.length / std::max(1.0, std::round(cv.length / pitch));  // whole turns so the loop closes cleanly
    std::vector<Manifold> strands;
    for (int s = 0; s < k; s++) {
      std::vector<V3> pts;
      for (int i = 0; i < (cv.closed ? N : N + 1); i++) {
        double u = double(i) / N, th = 2 * PI * (u * cv.length / pitch) + 2 * PI * s / k;
        Frame f = cv.frame(u);
        pts.push_back(f.o + f.y * (off * std::cos(th)) + f.z * (off * std::sin(th)));
      }
      strands.push_back(pipeAlong(Curve(pts, cv.closed), r, r, true, 14));
    }
    return solidOut(n, Manifold::BatchBoolean(strands, manifold::OpType::Add));
  };
  return b;
}

BuilderDef objectsOnCurve() {
  BuilderDef b{"objectsOnCurve", "Objects on Curve", "Solids", "Pick an object (modelled at the origin) and a curve: copies follow the curve"};
  b.params = {ref("object", "Object", Kind::None), ref("curve", "Curve", Kind::Curve), num("count", "Count", 1, 500, 1), num("start", "Start", 0, 1, 0.005), num("end", "End", 0, 1, 0.005),
              num("endScale", "End scale", 0.1, 4, 0.01, "", "Copies grow/shrink toward the end"), num("spin", "Spin", -180, 180, 1, "°"), flag("hideInput", "Hide original")};
  b.defaults = {{"object", std::string()}, {"curve", std::string()}, {"count", 8.0}, {"start", 0.0}, {"end", 1.0}, {"endScale", 1.0}, {"spin", 0.0}, {"hideInput", true}};
  b.out = Kind::None;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto obj = c.input(n.str("object"), Kind::None, err);
    auto cur = c.input(n.str("curve"), Kind::Curve, err);
    if (!obj || !cur) return fail("pick an object and a curve (" + err + ")");
    const Curve& cv = *cur->curve;
    int k = std::max(1, int(n.num("count")));
    if (auto why = tooManyCopies(k, *obj); !why.empty()) return fail(why);
    Output o = *obj;
    o.solid = {};
    o.gems.clear();
    o.lines.clear();
    o.curve.reset();
    std::vector<Mesh> solids;
    for (int i = 0; i < k; i++) {
      double t = k == 1 ? 0.5 : (cv.closed && n.num("end") - n.num("start") > 0.999 ? double(i) / k : double(i) / (k - 1));
      Frame f = cv.frame(lerp(n.num("start"), n.num("end"), t)).spin(n.num("spin"));
      Frame g{f.o, f.x, f.y, f.z};
      Output copy = transformOutput(*obj, g, lerp(1, n.num("endScale"), t), false);
      solids.push_back(copy.solid);
      o.gems.insert(o.gems.end(), copy.gems.begin(), copy.gems.end());
    }
    o.solid = concat(solids);
    if (!obj->gems.empty()) o.kind = Kind::Gems;
    return o;
  };
  return b;
}

BuilderDef curveOnObject() {
  BuilderDef b{"curveOnObject", "Curve on Object", "Curves", "Pick a curve and a solid: the curve is projected onto the surface (follows its shape)"};
  b.params = {ref("curve", "Curve", Kind::Curve), ref("target", "Object", Kind::Solid), num("lift", "Lift off surface", -5, 5, 0.01, "mm")};
  b.defaults = {{"curve", std::string()}, {"target", std::string()}, {"lift", 0.0}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto cur = c.input(n.str("curve"), Kind::Curve, err);
    auto tgt = c.input(n.str("target"), Kind::Solid, err);
    if (!cur || !tgt) return fail("pick a curve and an object (" + err + ")");
    V3 dir = cur->curve->normal.value_or(V3{0, 0, 1});
    std::vector<V3> pts;
    const int N = 400;
    for (int i = 0; i < (cur->curve->closed ? N : N + 1); i++) {
      V3 p = cur->curve->at(double(i) / N), h, nr;
      if (!rayMesh(tgt->solid, p, dir, h, nr)) continue;
      if (dot(nr, dir) < 0) nr = -nr;
      pts.push_back(h + nr * n.num("lift"));
    }
    if (pts.size() < 2) return fail("the curve doesn't land on the object: move it over the surface");
    auto o = curveOutput(pts, cur->curve->closed && pts.size() > N * 0.95, V3{0, 0, 0});
    return o;
  };
  return b;
}

BuilderDef outsideRingRail() {
  BuilderDef b{"outsideRingRail", "Outside Ring Rail", "Ring", "Pick a ring rail: an outer rail with set thickness at the top, sides and bottom"};
  b.params = {ref("rail", "Ring rail", Kind::Curve), num("top", "Top thickness", 0, 15, 0.05, "mm"), num("side", "Side thickness", 0, 15, 0.05, "mm"), num("bottom", "Bottom thickness", 0, 15, 0.05, "mm")};
  b.defaults = {{"rail", std::string()}, {"top", 2.2}, {"side", 1.8}, {"bottom", 1.5}};
  b.out = Kind::Curve;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("rail"), Kind::Curve, err);
    if (!in) return fail("pick a ring rail (" + err + ")");
    const Curve& cv = *in->curve;
    std::vector<V3> pts;
    for (int i = 0; i < 512; i++) {
      double u = i / 512.0, th = 2 * PI * u, ct = std::cos(th);
      double r = n.num("side") + (n.num("top") - n.num("side")) * std::pow(std::max(0.0, ct), 2) + (n.num("bottom") - n.num("side")) * std::pow(std::max(0.0, -ct), 2);
      Frame f = cv.frame(u);
      pts.push_back(f.o + f.z * r);
    }
    return curveOutput(pts, true, cv.normal.value_or(V3{0, 1, 0}));
  };
  return b;
}

namespace {
BuilderDef deformOp(std::string type, std::string label, std::string prompt, std::vector<ParamDef> own, std::map<std::string, Value> defs,
                    std::function<void(manifold::vec3&, V3 lo, V3 hi, const Node&)> warp) {
  BuilderDef b{type, label, "Transform", prompt};
  b.params = {ref("input", "Solid", Kind::Solid)};
  b.params.insert(b.params.end(), own.begin(), own.end());
  b.params.push_back(flag("hideInput", "Hide original"));
  b.defaults = std::move(defs);
  b.defaults["input"] = std::string();
  b.defaults["hideInput"] = true;
  b.out = Kind::Solid;
  b.build = [warp](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    if (!in) return fail("pick a solid (" + err + ")");
    V3 lo, hi;
    boundsOf(*in, lo, hi);
    Output o = *in;
    double edge = std::max(0.15, std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}) / 300);
    o.solid = fromManifold(toManifold(in->solid).RefineToLength(edge).Warp([&](manifold::vec3& p) { warp(p, lo, hi, n); }));
    return o;
  };
  return b;
}
}  // namespace

BuilderDef bendOp() {
  return deformOp("bend", "Bend", "Pick a solid laid along X: bends it into an arc (flat designs → bangles, curved tops)", {num("angle", "Bend angle", -360, 360, 1, "°")}, {{"angle", 90.0}},
                  [](manifold::vec3& p, V3 lo, V3 hi, const Node& n) {
                    double a = n.num("angle") * DEG;
                    if (std::fabs(a) < 1e-6) return;
                    double L = std::max(1e-6, hi.x - lo.x), R = L / std::fabs(a), cx = (lo.x + hi.x) / 2, dz = (a > 0 ? p.z - lo.z : hi.z - p.z);
                    double phi = (p.x - cx) / R * (a > 0 ? 1 : 1);
                    double r = R + dz;
                    p.x = cx + r * std::sin(phi);
                    p.z = a > 0 ? lo.z - R + r * std::cos(phi) : hi.z + R - r * std::cos(phi);
                  });
}

BuilderDef flowAlongCurve() {
  BuilderDef b{"flowCurve", "Flow along Curve", "Transform", "Pick a solid laid along X and a curve: the solid is bent to follow the curve (Smart Flow)"};
  b.params = {ref("input", "Solid", Kind::Solid), ref("curve", "Curve", Kind::Curve), flag("stretch", "Stretch to fit the curve"), num("start", "Start", 0, 1, 0.005), flag("hideInput", "Hide original")};
  b.defaults = {{"input", std::string()}, {"curve", std::string()}, {"stretch", true}, {"start", 0.0}, {"hideInput", true}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    auto cur = c.input(n.str("curve"), Kind::Curve, err);
    if (!in || !cur) return fail("pick a solid and a curve (" + err + ")");
    V3 lo, hi;
    boundsOf(*in, lo, hi);
    const Curve& cv = *cur->curve;
    const double Lx = std::max(1e-6, hi.x - lo.x), k = n.flag("stretch") ? cv.length / Lx : 1, cy = (lo.y + hi.y) / 2;
    Output o = *in;
    o.solid = fromManifold(toManifold(in->solid).RefineToLength(std::max(0.15, Lx / 400)).Warp([&](manifold::vec3& p) {
      double u = n.num("start") + (p.x - lo.x) * k / cv.length;
      if (cv.closed) u -= std::floor(u);
      Frame f = cv.frame(u);
      V3 q = f.o + f.y * (p.y - cy) + f.z * (p.z - lo.z);
      p = {q.x, q.y, q.z};
    }));
    return o;
  };
  return b;
}

BuilderDef scoop() {
  BuilderDef b{"scoop", "Scoop", "Ring", "Pick a solid: hollows it out with an even wall to save metal (open on the inside of the ring)"};
  b.params = {ref("input", "Solid", Kind::Solid), num("wall", "Wall thickness", 0.3, 3, 0.05, "mm"), pick("open", "Open toward", {{"inside", "Inside of the ring"}, {"back", "Back (−Z)"}, {"none", "Closed (needs drain holes)"}}),
              flag("hideInput", "Hide original")};
  b.defaults = {{"input", std::string()}, {"wall", 0.8}, {"open", std::string("inside")}, {"hideInput", true}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    if (!in) return fail("pick a solid (" + err + ")");
    Manifold A = toManifold(in->solid);
    // erosion on a simplified copy: same wall within 0.01 mm, ~25× faster than the full mesh
    Manifold inner = A.Simplify(0.01).MinkowskiDifference(Manifold::Sphere(n.num("wall"), 12));
    if (inner.IsEmpty()) return fail("wall is thicker than the piece");
    std::vector<Manifold> cut{inner};
    if (n.str("open") == "inside")
      for (double k : {0.92, 0.84, 0.76, 0.66, 0.55}) cut.push_back(inner.Scale({k, 1, k}));  // radially toward the finger (ring axis = Y)
    else if (n.str("open") == "back")
      for (double d : {1.0, 2.0, 4.0, 8.0}) cut.push_back(inner.Translate({0, 0, -d}));
    Output o = *in;
    o.solid = fromManifold(A - Manifold::BatchBoolean(cut, manifold::OpType::Add));
    return o;
  };
  return b;
}

BuilderDef signetRing() {
  BuilderDef b{"signet", "Signet / Award Ring", "Ring", "Pick a ring rail: a signet with a flat top face of any shape, blended into the shank"};
  b.params = {ref("rail", "Ring rail", Kind::Curve), pick("shape", "Top shape", {{"oval", "Oval"}, {"round", "Round"}, {"cushion", "Cushion"}, {"octagon", "Octagon"}, {"baguette", "Rectangle"}, {"shield", "Shield"}}),
              num("L", "Top length (along finger)", 4, 30, 0.1, "mm"), num("W", "Top width", 4, 30, 0.1, "mm"), num("plate", "Top thickness", 0.8, 6, 0.05, "mm"),
              num("shoulder", "Shoulder reach", 10, 80, 1, "°", "How far down the shank the top blends"), num("bandW", "Band width", 1.5, 12, 0.05, "mm"),
              num("bandT", "Band thickness", 1, 5, 0.05, "mm"), metalParam()};
  b.defaults = {{"rail", std::string()}, {"shape", std::string("oval")}, {"L", 14.0}, {"W", 12.0}, {"plate", 2.2}, {"shoulder", 38.0}, {"bandW", 3.2}, {"bandT", 1.8}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("rail"), Kind::Curve, err);
    if (!in) return fail("pick a ring rail (" + err + ")");
    const Curve& cv = *in->curve;
    const double r = len(cv.at(0) - cv.centroid), bw = n.num("bandW"), bt = n.num("bandT");
    const auto& prof = resampledProfile("comfort");
    auto ringAt = [&](double u, double w, double t) {
      Frame f = cv.frame(u);
      std::vector<V3> ring;
      for (auto& q : prof) ring.push_back(f.apply({0, q.x * w, q.y * t}));
      return ring;
    };
    std::vector<std::vector<V3>> rings;
    for (int i = 0; i < 360; i++) rings.push_back(ringAt(i / 360.0, bw, bt));
    Manifold band = toManifold(loft(rings, true));
    // top plate: girdle-style outline in XY (finger along Y), sitting on top of the band
    auto ol = gemOutline(n.str("shape"), n.num("L"), n.num("W"));
    double zTop = r + bt + n.num("plate") * 0.6;
    std::vector<V3> plate;
    for (auto& q : ol) { plate.push_back({q.x, q.y, zTop}); plate.push_back({q.x * 0.98, q.y * 0.98, zTop - n.num("plate")}); }
    // shoulders: hull of the plate and the band section near the top
    std::vector<V3> shoulder = plate;
    double reach = n.num("shoulder") / 360.0;
    for (double u : {-reach, -reach * 0.5, 0.0, reach * 0.5, reach}) for (auto& p : ringAt(u, bw, bt)) shoulder.push_back(p);
    Manifold top = hull(shoulder);
    Manifold m = band + top;
    m = m - Manifold::Cylinder(200, r - 0.002, r - 0.002, 256, true).Rotate(90, 0, 0);  // keep the finger hole clean
    return solidOut(n, m);
  };
  return b;
}

BuilderDef importedMesh() {
  BuilderDef b{"importedMesh", "Imported Mesh", "Solids", "A mesh brought in from STL/OBJ (Blender, scans, other CAD). Move it with the gumball."};
  b.params = {ParamDef{"source", "Source file", PKind::Text}, pick("role", "Use as", {{"metal", "Metal"}, {"cutter", "Cutter (red tool)"}}), metalParam()};
  b.defaults = {{"source", std::string()}, {"data", std::string()}, {"role", std::string("metal")}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx&) {
    // data = "x y z …|a b c …" (positions | triangles), written by the importer
    const std::string& d = n.str("data");
    auto bar = d.find('|');
    if (bar == std::string::npos) return fail("no mesh data: re-import the file");
    // a project file carries the mesh inline, so the import limit is enforced here too, before parsing anything
    auto tokens = [&](size_t from, size_t to) {
      size_t k = 0;
      for (size_t i = from; i < to; i++) k += d[i] != ' ' && (i == from || d[i - 1] == ' ');
      return k;
    };
    if (tokens(bar + 1, d.size()) > 3 * kMaxMeshTris || tokens(0, bar) > 9 * kMaxMeshTris)
      return fail("mesh has more than " + std::to_string(kMaxMeshTris / 1000000) + " million triangles: reduce it and re-import");
    Mesh m;
    std::string pd = d.substr(0, bar);
    std::replace(pd.begin(), pd.end(), ',', '.');  // saved under a decimal-comma locale by older versions: spaces separate the numbers
    std::stringstream ps(pd), ts(d.substr(bar + 1));
    for (float v; ps >> v;) m.pos.push_back(v);
    for (uint32_t v; ts >> v;) m.tri.push_back(v);
    if (m.tri.empty()) return fail("mesh has no triangles");
    // the data comes from a file: check it before anything indexes with it
    const size_t nv = m.pos.size() / 3;
    bool ok = m.pos.size() % 3 == 0 && m.tri.size() % 3 == 0;
    for (float v : m.pos) ok = ok && std::isfinite(v);
    for (uint32_t v : m.tri) ok = ok && v < nv;
    if (!ok) return fail("mesh data is damaged: re-import the file");
    Manifold man = toManifold(m);
    if (man.Status() != Manifold::Error::NoError || man.IsEmpty()) return fail("mesh is not watertight: repair it before importing (it can still be shown)");
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("role") == "cutter" ? "cutter" : n.str("metal");
    o.solid = fromManifold(man);
    return o;
  };
  return b;
}

}  // namespace facet
