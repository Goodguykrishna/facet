// Transform (Matrix "Transform"): every operation keeps parametric history and works on curves, solids and gems.
#include "builder_util.h"

#include <sstream>

namespace facet {
using namespace bu;

namespace {
Output combine(std::vector<Output> parts) {
  Output o = parts.front();
  std::vector<Mesh> solids;  // one concatenation: growing the result copy by copy was quadratic
  for (auto& p : parts) solids.push_back(std::move(p.solid));
  for (size_t i = 1; i < parts.size(); i++) {
    o.gems.insert(o.gems.end(), parts[i].gems.begin(), parts[i].gems.end());
    o.lines.insert(o.lines.end(), parts[i].lines.begin(), parts[i].lines.end());
  }
  o.solid = concat(solids);
  o.loop = false;
  return o;
}
/** Reflect across the plane through the origin with normal axis (0 = X, 1 = Y, 2 = Z). */
Output reflect(const Output& in, int axis) {
  auto R = [axis](V3 v) { (axis == 0 ? v.x : axis == 1 ? v.y : v.z) *= -1; return v; };
  Output o = in;
  if (in.curve) {
    std::vector<V3> pts;
    for (auto& p : in.curve->pts) pts.push_back(R(p));
    o.curve = std::make_shared<Curve>(std::move(pts), in.curve->closed, R(in.curve->normal.value_or(V3{0, 0, 1})));
  }
  for (size_t i = 0; i < o.solid.pos.size(); i += 3) (axis == 0 ? o.solid.pos[i] : axis == 1 ? o.solid.pos[i + 1] : o.solid.pos[i + 2]) *= -1;
  for (size_t t = 0; t < o.solid.tri.size(); t += 3) std::swap(o.solid.tri[t + 1], o.solid.tri[t + 2]);
  for (auto& g : o.gems) g.frame = {R(g.frame.o), -R(g.frame.x), R(g.frame.y), R(g.frame.z)};  // stay right-handed
  for (size_t i = 0; i < o.lines.size(); i += 3) (axis == 0 ? o.lines[i] : axis == 1 ? o.lines[i + 1] : o.lines[i + 2]) *= -1;
  return o;
}
BuilderDef op(std::string type, std::string label, std::string prompt, std::vector<ParamDef> own, std::map<std::string, Value> defs,
              std::function<Output(const Output&, const Node&)> f) {
  BuilderDef b{type, label, "Transform", prompt};
  b.params = {ref("input", "Object", Kind::None)};
  b.params.insert(b.params.end(), own.begin(), own.end());
  b.params.push_back(flag("hideInput", "Hide original"));
  b.defaults = std::move(defs);
  b.defaults["input"] = std::string();
  b.defaults["hideInput"] = true;
  b.out = Kind::None;  // takes the kind of its input
  b.build = [f](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::None, err);
    if (!in) return fail("pick an object (" + err + ")");
    Output o = f(*in, n);
    if (o.kind == Kind::Gems) o.owns.clear();
    return o;
  };
  return b;
}
}  // namespace

BuilderDef transformOp() {
  return op("transform", "Move / Rotate / Scale", "Pick an object, then position it exactly",
            {num("x", "Move X", -300, 300, 0.05, "mm"), num("y", "Move Y", -300, 300, 0.05, "mm"), num("z", "Move Z", -300, 300, 0.05, "mm"),
             num("rx", "Rotate X", -180, 180, 1, "°"), num("ry", "Rotate Y", -180, 180, 1, "°"), num("rz", "Rotate Z", -180, 180, 1, "°"),
             num("s", "Scale", 0.05, 20, 0.01, "", "Uniform scale (curves and metal; gems keep their size)")},
            {{"x", 0.0}, {"y", 0.0}, {"z", 0.0}, {"rx", 0.0}, {"ry", 0.0}, {"rz", 0.0}, {"s", 1.0}},
            [](const Output& in, const Node& n) { return transformOutput(in, placement({n.num("x"), n.num("y"), n.num("z")}, n.num("rx"), n.num("ry"), n.num("rz")), n.num("s"), false); });
}
BuilderDef mirrorOp() {
  return op("mirror", "Mirror", "Pick an object: makes its mirror image (earring pairs, symmetric designs)",
            {pick("axis", "Mirror across", {{"x", "X = 0 plane (left ↔ right)"}, {"y", "Y = 0 plane (front ↔ back)"}, {"z", "Z = 0 plane (up ↔ down)"}}), flag("keep", "Keep original")},
            {{"axis", std::string("x")}, {"keep", true}}, [](const Output& in, const Node& n) {
              Output m = reflect(in, n.str("axis") == "y" ? 1 : n.str("axis") == "z" ? 2 : 0);
              return n.flag("keep") ? combine({in, m}) : m;
            });
}
BuilderDef polarArray() {
  return op("polarArray", "Polar Array", "Pick an object: copies around an axis (flowers, clusters, rosettes)",
            {num("count", "Copies", 2, 200, 1), num("angle", "Total angle", 1, 360, 1, "°"), pick("axis", "Axis", {{"z", "Z (Top view)"}, {"y", "Y (Front view)"}, {"x", "X (Right view)"}})},
            {{"count", 6.0}, {"angle", 360.0}, {"axis", std::string("z")}}, [](const Output& in, const Node& n) {
              int k = int(n.num("count"));
              if (auto why = tooManyCopies(k, in); !why.empty()) return fail(why);
              double span = n.num("angle"), step = span >= 359.999 ? span / k : span / std::max(1, k - 1);
              std::vector<Output> parts;
              for (int i = 0; i < k; i++) {
                double a = i * step;
                std::string ax = n.str("axis");
                parts.push_back(transformOutput(in, placement({0, 0, 0}, ax == "x" ? a : 0, ax == "y" ? a : 0, ax == "z" ? a : 0), 1, false));
              }
              return combine(parts);
            });
}
BuilderDef linearArray() {
  return op("linearArray", "Linear Array", "Pick an object: evenly spaced copies in a line",
            {num("count", "Copies", 2, 500, 1), num("dx", "Step X", -100, 100, 0.05, "mm"), num("dy", "Step Y", -100, 100, 0.05, "mm"), num("dz", "Step Z", -100, 100, 0.05, "mm")},
            {{"count", 3.0}, {"dx", 5.0}, {"dy", 0.0}, {"dz", 0.0}}, [](const Output& in, const Node& n) {
              if (auto why = tooManyCopies(size_t(n.num("count")), in); !why.empty()) return fail(why);
              std::vector<Output> parts;
              for (int i = 0; i < int(n.num("count")); i++) parts.push_back(transformOutput(in, Frame{{n.num("dx") * i, n.num("dy") * i, n.num("dz") * i}}, 1, false));
              return combine(parts);
            });
}

namespace {
BuilderDef deform(std::string type, std::string label, std::string prompt, std::vector<ParamDef> own, std::map<std::string, Value> defs,
                  std::function<void(manifold::vec3&, V3 lo, V3 hi, const Node&)> warp) {
  BuilderDef b = op(type, label, prompt, std::move(own), std::move(defs), {});
  b.params.front() = ref("input", "Solid", Kind::Solid);
  b.out = Kind::Solid;
  b.build = [warp](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    if (!in) return fail("pick a solid (" + err + ")");
    V3 lo, hi;
    boundsOf(*in, lo, hi);
    Output o = *in;
    o.solid = fromManifold(toManifold(in->solid).Warp([&](manifold::vec3& p) { warp(p, lo, hi, n); }));
    return o;
  };
  return b;
}
}  // namespace

BuilderDef twistOp() {
  return deform("twist", "Twist", "Pick a solid: twist it around the Z axis (rope bands, twisted shanks)", {num("angle", "Twist angle", -1080, 1080, 1, "°")}, {{"angle", 90.0}},
                [](manifold::vec3& p, V3 lo, V3 hi, const Node& n) {
                  double t = (p.z - lo.z) / std::max(1e-9, hi.z - lo.z), a = n.num("angle") * DEG * t, cx = (lo.x + hi.x) / 2, cy = (lo.y + hi.y) / 2;
                  double x = p.x - cx, y = p.y - cy;
                  p.x = cx + x * std::cos(a) - y * std::sin(a);
                  p.y = cy + x * std::sin(a) + y * std::cos(a);
                });
}
BuilderDef taperOp() {
  return deform("taper", "Taper", "Pick a solid: scale it smoothly from bottom to top (along Z)", {num("top", "Top scale", 0.05, 4, 0.01)}, {{"top", 0.6}},
                [](manifold::vec3& p, V3 lo, V3 hi, const Node& n) {
                  double t = (p.z - lo.z) / std::max(1e-9, hi.z - lo.z), s = lerp(1, n.num("top"), t), cx = (lo.x + hi.x) / 2, cy = (lo.y + hi.y) / 2;
                  p.x = cx + (p.x - cx) * s;
                  p.y = cy + (p.y - cy) * s;
                });
}

BuilderDef shearOp() {
  return deform("shear", "Shear", "Pick a solid: slant it, the top moving sideways while the bottom stays (MatrixGold Shear)",
                {num("angle", "Slant", -75, 75, 0.5, "°"), pick("dir", "Toward", {{"x", "X"}, {"y", "Y"}})}, {{"angle", 20.0}, {"dir", std::string("x")}},
                [](manifold::vec3& p, V3 lo, V3, const Node& n) {
                  const double k = std::tan(n.num("angle") * DEG) * (p.z - lo.z);
                  if (n.str("dir") == "y") p.y += k; else p.x += k;
                });
}

// MatrixGold 4.0 Mirror Cutter: keep one side of a plane, mirror it to the other, so the two halves meet exactly
BuilderDef mirrorCutter() {
  BuilderDef b{"mirrorCutter", "Mirror Cutter", "Cutters", "Pick a solid: cut at a plane, the kept half mirrored onto the other side (perfectly symmetric pieces)"};
  b.params = {ref("input", "Solid", Kind::Solid), pick("axis", "Mirror across", {{"x", "X = 0 (left ↔ right)"}, {"y", "Y = 0 (front ↔ back)"}, {"z", "Z = 0 (up ↔ down)"}}),
              flag("keepPlus", "Keep the + side", "Off: keep the − side"), num("offset", "Plane position", -50, 50, 0.01, "mm"), flag("hideInput", "Hide the original"), metalParam()};
  b.defaults = {{"input", std::string()}, {"axis", std::string("x")}, {"keepPlus", true}, {"offset", 0.0}, {"hideInput", true}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    if (!in) return fail("pick a solid (" + err + ")");
    const std::string ax = n.str("axis");
    const manifold::vec3 normal = ax == "x" ? manifold::vec3{1, 0, 0} : ax == "y" ? manifold::vec3{0, 1, 0} : manifold::vec3{0, 0, 1};
    const double off = n.num("offset");
    manifold::Manifold m = toManifold(in->solid);
    auto halves = m.SplitByPlane(n.flag("keepPlus") ? normal : -normal, n.flag("keepPlus") ? off : -off);
    manifold::Manifold kept = halves.first;
    if (kept.IsEmpty()) return fail("nothing on that side of the plane");
    // mirror the kept half across the plane (move the plane to the origin, mirror, move back)
    manifold::vec3 shift = normal * off;
    manifold::Manifold mirrored = kept.Translate(-shift).Mirror(normal).Translate(shift);
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(kept + mirrored);
    return o;
  };
  return b;
}

// MatrixGold Cut to Ring Rail: everything inside the finger hole is cut away (heads, galleries poking through)
BuilderDef cutToRail() {
  BuilderDef b{"cutToRail", "Cut to Ring Rail", "Cutters", "Pick the solid and the ring rail: whatever pokes into the finger hole is cut away (comfort fit option)"};
  b.params = {ref("input", "Solid", Kind::Solid), ref("rail", "Ring rail", Kind::Curve), num("clear", "Extra clearance", 0, 2, 0.01, "mm"),
              flag("comfort", "Comfort fit", "A gently rounded inside instead of a straight cylinder"), flag("hideInput", "Hide the original"), metalParam()};
  b.defaults = {{"input", std::string()}, {"rail", std::string()}, {"clear", 0.0}, {"comfort", false}, {"hideInput", true}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!in || !rail) return fail("pick the solid and the ring rail (" + err + ")");
    const V3 ctr = rail->curve->centroid;
    const double r = len(rail->curve->at(0) - ctr) + n.num("clear");
    // the finger: a long cylinder along Y (the ring rail stands in the Front view); comfort fit bulges in the middle
    manifold::Manifold finger = n.flag("comfort")
                                    ? manifold::Manifold::Hull({manifold::Manifold::Cylinder(60, r, r, 128, true), manifold::Manifold::Sphere(r * 1.04, 96).Scale({1, 1, 0.12})})
                                    : manifold::Manifold::Cylinder(60, r, r, 128, true);
    finger = finger.Rotate(90, 0, 0).Translate(mv(ctr));
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(toManifold(in->solid) - finger);
    return o;
  };
  return b;
}

// MatrixGold Object on Surface: copies of any object (a prong, a bead, a motif) where you click on the metal
// MatrixGold Pull Push: a smooth dent or bulge where you click; the solid stays one closed piece
BuilderDef pushPull() {
  BuilderDef b{"pushPull", "Pull / Push", "Transform", "Select a solid, then click spots on it: each pulls out (or pushes in) with a smooth falloff"};
  b.params = {ref("input", "Solid", Kind::Solid), ParamDef{"points", "Points (x y z nx ny nz; …)", PKind::Text},
              num("amount", "Amount", -10, 10, 0.05, "mm", "Out from the surface; negative pushes in"), num("radius", "Radius", 0.3, 30, 0.05, "mm", "How far round each spot it reaches"),
              flag("hideInput", "Hide the original")};
  b.defaults = {{"input", std::string()}, {"points", std::string()}, {"amount", 0.8}, {"radius", 3.0}, {"hideInput", true}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    if (!in) return fail("select a solid first (" + err + ")");
    const auto pts = pointsWithNormals(n.str("points"));
    if (pts.empty()) return fail("click on the solid where it pulls or pushes");
    const double R = n.num("radius"), amt = n.num("amount");
    // fine enough near the spots for a smooth shape; the rest of the solid is left as it was
    Manifold m = toManifold(in->solid).RefineToLength(std::max(0.08, R / 10));
    m = m.Warp([&](manifold::vec3& v) {
      V3 q{v.x, v.y, v.z}, move{};
      for (auto& [p, nn] : pts) {
        const double d = len(q - p);
        if (d < R) move = move + nn * (amt * 0.5 * (1 + std::cos(PI * d / R)));  // cosine falloff: full at the spot, nothing at the radius
      }
      v = {q.x + move.x, q.y + move.y, q.z + move.z};
    });
    if (m.Status() != Manifold::Error::NoError || m.IsEmpty()) return fail("the surface folds over itself: use a smaller amount or a larger radius");
    Output o = *in;
    o.solid = fromManifold(m);
    return o;
  };
  return b;
}

BuilderDef objectsOnSurface() {
  BuilderDef b{"objectsOnSurface", "Object on Surface", "Solids", "Pick the object (made at the origin, standing up Z), then click on the metal where copies go"};
  b.params = {ref("object", "Object", Kind::None), ParamDef{"points", "Points (x y z nx ny nz; …)", PKind::Text}, num("scale", "Scale", 0.05, 20, 0.01),
              num("spin", "Spin", -180, 180, 1, "°"), num("sink", "Sink into the surface", -5, 5, 0.01, "mm"), flag("hideInput", "Hide the original")};
  b.defaults = {{"object", std::string()}, {"points", std::string()}, {"scale", 1.0}, {"spin", 0.0}, {"sink", 0.0}, {"hideInput", true}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("object"), Kind::None, err);
    if (!in) return fail("pick the object to place (" + err + ")");
    std::vector<std::pair<V3, V3>> pts;
    {
      std::string t = n.str("points");
      for (auto& ch : t) if (ch == ';') ch = '\n';
      std::stringstream ss(t);
      std::string line;
      while (std::getline(ss, line)) {
        std::stringstream ls(line);
        V3 p, nn{0, 0, 1};
        if (!(ls >> p.x >> p.y >> p.z)) continue;
        if (!(ls >> nn.x >> nn.y >> nn.z)) nn = {0, 0, 1};
        pts.push_back({p, norm(nn)});
      }
    }
    if (pts.empty()) return fail("click on the metal where the copies go");
    if (auto why = tooManyCopies(int(pts.size()), *in); !why.empty()) return fail(why);
    std::vector<Output> parts;
    for (auto& [p, nn] : pts) {
      const V3 x = norm(std::fabs(nn.z) < 0.95 ? cross({0, 0, 1}, nn) : cross({0, 1, 0}, nn));
      Frame f{p - nn * n.num("sink"), x, cross(nn, x), nn};
      parts.push_back(transformOutput(*in, f.spin(n.num("spin")), n.num("scale"), false));
    }
    Output o = combine(parts);
    return o;
  };
  return b;
}

}  // namespace facet
