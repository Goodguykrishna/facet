// Solids (Matrix "Solid"): primitives, pipe, text, live boolean.
#include "builder_util.h"

namespace facet {
using namespace bu;

namespace {
BuilderDef primitive(std::string type, std::string label, std::string prompt, std::vector<ParamDef> own, std::map<std::string, Value> defs,
                     std::function<Manifold(const Node&)> make) {
  BuilderDef b{type, label, "Solids", prompt};
  b.params = std::move(own);
  for (auto& p : placeParams()) b.params.push_back(p);
  b.params.push_back(metalParam());
  b.defaults = std::move(defs);
  for (auto& [k, v] : placeDefaults()) b.defaults[k] = v;
  b.defaults["metal"] = std::string("au18y");
  b.out = Kind::Solid;
  b.build = [make](const Node& n, Ctx&) {
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = transform(fromManifold(make(n)), placeFrom(n));
    return o;
  };
  return b;
}
}  // namespace

BuilderDef sphereSolid() {
  return primitive("sphere", "Sphere / Bead", "Beads, balls, granulation", {num("d", "Diameter", 0.1, 100, 0.05, "mm")}, {{"d", 3.0}},
                   [](const Node& n) { return Manifold::Sphere(n.num("d") / 2, 48); });
}
BuilderDef boxSolid() {
  return primitive("box", "Box", "Bars, plates, rounded blocks",
                   {num("sx", "Size X", 0.1, 200, 0.05, "mm"), num("sy", "Size Y", 0.1, 200, 0.05, "mm"), num("sz", "Size Z", 0.1, 200, 0.05, "mm"), num("r", "Edge radius", 0, 20, 0.05, "mm")},
                   {{"sx", 10.0}, {"sy", 6.0}, {"sz", 1.5}, {"r", 0.3}}, [](const Node& n) {
                     double hx = n.num("sx") / 2, hy = n.num("sy") / 2, hz = n.num("sz") / 2, r = std::min({n.num("r"), hx, hy, hz});
                     if (r <= 0.001) return Manifold::Cube({hx * 2, hy * 2, hz * 2}, true);
                     std::vector<Manifold> s;
                     for (int i = 0; i < 8; i++) s.push_back(Manifold::Sphere(r, 24).Translate({(i & 1 ? 1 : -1) * (hx - r), (i & 2 ? 1 : -1) * (hy - r), (i & 4 ? 1 : -1) * (hz - r)}));
                     return Manifold::Hull(s);
                   });
}
BuilderDef cylinderSolid() {
  return primitive("cylinder", "Cylinder / Cone", "Tubes, posts, cones, discs",
                   {num("d1", "Bottom Ø", 0, 200, 0.05, "mm"), num("d2", "Top Ø", 0, 200, 0.05, "mm"), num("h", "Height", 0.05, 200, 0.05, "mm"), num("hole", "Hole Ø", 0, 199, 0.05, "mm")},
                   {{"d1", 6.0}, {"d2", 6.0}, {"h", 2.0}, {"hole", 0.0}}, [](const Node& n) {
                     Manifold m = Manifold::Cylinder(n.num("h"), n.num("d1") / 2, n.num("d2") / 2, 96);
                     if (n.num("hole") > 0) m = m - Manifold::Cylinder(n.num("h") + 2, n.num("hole") / 2, n.num("hole") / 2, 96).Translate({0, 0, -1});
                     return m;
                   });
}
BuilderDef torusSolid() {
  return primitive("torus", "Torus", "Rings of round wire, hoops, frames",
                   {num("D", "Ring Ø (centre)", 1, 300, 0.05, "mm"), num("d", "Wire Ø", 0.1, 50, 0.05, "mm")}, {{"D", 18.0}, {"d", 1.6}}, [](const Node& n) {
                     std::vector<V2> o;
                     for (int i = 0; i < 128; i++) { double t = 2 * PI * i / 128; o.push_back({n.num("D") / 2 * std::cos(t), n.num("D") / 2 * std::sin(t)}); }
                     return toManifold(loopWire(o, 1, 0, n.num("d") / 2, 128, 20));
                   });
}

BuilderDef pipe() {
  BuilderDef b{"pipe", "Pipe", "Surfaces", "Pick a curve: round wire along it (frames, hoops, wire work, tapered wire)"};
  b.params = {ref("curve", "Curve", Kind::Curve), num("d0", "Start Ø", 0.1, 30, 0.05, "mm"), num("d1", "End Ø", 0.1, 30, 0.05, "mm"), flag("round", "Round ends"), metalParam()};
  b.defaults = {{"curve", std::string()}, {"d0", 1.2}, {"d1", 1.2}, {"round", true}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(pipeAlong(*in->curve, n.num("d0") / 2, n.num("d1") / 2, n.flag("round"), 20));
    return o;
  };
  return b;
}

BuilderDef textSolid() {
  BuilderDef b{"text", "Text", "Solids", "Names, initials, engraving blanks: solid letters in any installed font"};
  b.params = {ParamDef{"text", "Text", PKind::Text},
              pick("font", "Font", {{"Helvetica Neue", "Helvetica"}, {"Avenir Next", "Avenir"}, {"Futura", "Futura"}, {"Didot", "Didot"}, {"Georgia", "Georgia"},
                                    {"Times New Roman", "Times"}, {"Snell Roundhand", "Script (Snell)"}, {"Zapfino", "Calligraphy (Zapfino)"}, {"Brush Script MT", "Brush script"},
                                    {"Copperplate", "Copperplate"}, {"Kohinoor Devanagari", "Devanagari"}}),
              num("size", "Letter height", 1, 100, 0.1, "mm"), num("depth", "Thickness", 0.1, 20, 0.05, "mm"), flag("bold", "Bold"),
              num("spacing", "Letter spacing", -5, 10, 0.05, "mm")};
  for (auto& p : planeParams()) b.params.push_back(p);
  b.params.push_back(metalParam());
  b.defaults = {{"text", std::string("Love")}, {"font", std::string("Snell Roundhand")}, {"size", 10.0}, {"depth", 1.2}, {"bold", true}, {"spacing", 0.0}, {"metal", std::string("au18y")}};
  for (auto& [k, v] : planeDefaults()) b.defaults[k] = v;
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx&) {
    if (!textOutlines()) return fail("text is not available in this build");
    if (n.str("text").size() > kMaxTextChars) return fail("text is longer than " + std::to_string(kMaxTextChars) + " characters");
    auto polys = textOutlines()(n.str("text"), n.str("font"), n.num("size"), n.flag("bold"), n.num("spacing"));
    if (polys.empty()) return fail("type some text");
    manifold::Polygons pp;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : polys) for (auto& q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    for (auto& p : polys) {
      manifold::SimplePolygon sp;
      for (auto& q : p) sp.push_back({q.x - (x0 + x1) / 2, q.y - (y0 + y1) / 2});  // centred on the plane origin
      pp.push_back(sp);
    }
    CrossSection cs(pp, CrossSection::FillRule::NonZero);
    Manifold m = Manifold::Extrude(cs.ToPolygons(), n.num("depth"));
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = transform(fromManifold(m), planeFrom(n));
    return o;
  };
  return b;
}

BuilderDef textOnCurve() {
  BuilderDef b{"textOnCurve", "Text on Curve", "Solids", "Letters that follow a curve: names around a pendant, inscriptions along a band, monograms on an arc"};
  b.params = {ref("curve", "Curve", Kind::Curve), ParamDef{"text", "Text", PKind::Text},
              pick("font", "Font", {{"Helvetica Neue", "Helvetica"}, {"Avenir Next", "Avenir"}, {"Futura", "Futura"}, {"Didot", "Didot"}, {"Georgia", "Georgia"},
                                    {"Times New Roman", "Times"}, {"Snell Roundhand", "Script (Snell)"}, {"Zapfino", "Calligraphy (Zapfino)"}, {"Brush Script MT", "Brush script"},
                                    {"Copperplate", "Copperplate"}, {"Kohinoor Devanagari", "Devanagari"}}),
              num("size", "Letter height", 0.5, 50, 0.1, "mm"), num("depth", "Thickness", 0.1, 10, 0.05, "mm"), flag("bold", "Bold"),
              num("spacing", "Letter spacing", -5, 10, 0.05, "mm"),
              pick("align", "Place", {{"center", "Centred on the curve"}, {"start", "From the start"}, {"end", "To the end"}}),
              num("offset", "Slide along", -200, 200, 0.1, "mm"), num("lift", "Lift off the curve", -20, 20, 0.05, "mm"),
              flag("flip", "Other side of the curve"), metalParam()};
  b.defaults = {{"curve", std::string()}, {"text", std::string("Forever")}, {"font", std::string("Snell Roundhand")}, {"size", 4.0}, {"depth", 0.8}, {"bold", true},
                {"spacing", 0.0}, {"align", std::string("center")}, {"offset", 0.0}, {"lift", 0.0}, {"flip", false}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    if (!textOutlines()) return fail("text is not available in this build");
    if (n.str("text").size() > kMaxTextChars) return fail("text is longer than " + std::to_string(kMaxTextChars) + " characters");
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    auto polys = textOutlines()(n.str("text"), n.str("font"), n.num("size"), n.flag("bold"), n.num("spacing"));
    if (polys.empty()) return fail("type some text");
    double x0 = 1e9, x1 = -1e9, y0 = 1e9;
    for (auto& p : polys) for (auto& q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); }
    const double W = x1 - x0, L = cv.length;
    if (L < 1e-6) return fail("the curve has no length");
    if (!cv.closed && W > L + 1e-6) return fail("the text is longer than the curve (" + std::to_string(int(W + 0.5)) + " mm on " + std::to_string(int(L + 0.5)) + " mm)");
    manifold::Polygons pp;
    for (auto& p : polys) {
      manifold::SimplePolygon sp;
      for (auto& q : p) sp.push_back({q.x - x0, q.y - y0});  // x: along the text from 0, y: up from the baseline
      pp.push_back(sp);
    }
    const double depth = n.num("depth");
    // flat letters, cut fine enough to bend smoothly, then every point carried onto the curve by its distance along it
    Manifold m = Manifold::Extrude(CrossSection(pp, CrossSection::FillRule::NonZero).ToPolygons(), depth)
                     .Translate({0, 0, -depth / 2})
                     .RefineToLength(std::max(0.08, n.num("size") / 14));
    const std::string align = n.str("align");
    const double start = (align == "start" ? 0 : align == "end" ? L - W : (L - W) / 2) + n.num("offset");
    // closed curves default to a coin's lettering (tops outward, reading clockwise seen from above); Other side swaps
    const bool flip = n.flag("flip") != cv.closed;
    const V3 up = cv.normal.value_or(V3{0, 0, 1});
    const double lift = n.num("lift");
    m = m.Warp([&](manifold::vec3& p) {
      const double s = flip ? start + W - p.x : start + p.x;
      const double u = s / L;
      V3 t = cv.tangent(u);
      if (flip) t = -t;
      const V3 side = norm(cross(up, t));  // the letters' up: across the curve, in its plane
      const V3 q = cv.at(u) + side * (p.y + lift) + up * p.z;  // (t, side, up) stays right-handed: letters never mirror
      p = {q.x, q.y, q.z};
    });
    if (m.Status() != Manifold::Error::NoError || m.IsEmpty()) return fail("the letters fold over each other here: use smaller letters or a gentler curve");
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(m);
    return o;
  };
  return b;
}

BuilderDef booleanOp() {
  BuilderDef b{"boolean", "Boolean", "Cutters", "Join, cut or intersect solids, and it stays live (edit the inputs any time)"};
  b.params = {ref("a", "Main solid", Kind::Solid), ref("b", "Tool solids", Kind::Solid, true),
              pick("op", "Operation", {{"union", "Union (join)"}, {"difference", "Difference (cut)"}, {"intersection", "Intersection"}}), flag("hideInputs", "Hide inputs")};
  b.defaults = {{"a", std::string()}, {"b", std::string()}, {"op", std::string("difference")}, {"hideInputs", true}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto a = c.input(n.str("a"), Kind::Solid, err);
    if (!a) return fail("pick the main solid (" + err + ")");
    Manifold m = toManifold(a->solid);
    Output o;
    o.kind = Kind::Solid;
    o.metal = a->metal;
    o.owns = a->owns;
    for (auto& id : n.list("b")) {
      auto t = c.input(id, Kind::Solid, err);
      if (!t) return fail("a tool solid is broken (" + err + ")");
      Manifold tm = toManifold(t->solid);
      const std::string op = n.str("op");
      m = op == "union" ? m + tm : op == "intersection" ? m ^ tm : m - tm;
      o.owns.insert(t->owns.begin(), t->owns.end());
    }
    o.solid = fromManifold(m);
    return o;
  };
  return b;
}

}  // namespace facet
