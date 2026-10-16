// Findings: bail, jump ring, earring post, chain. These make pendants, necklaces and earrings possible.
#include "builder_util.h"

namespace facet {
using namespace bu;

BuilderDef bail() {
  BuilderDef b{"bail", "Bail", "Findings", "Pick the pendant part to hang: the bail sits on its top edge (+Y in Top view)"};
  b.params = {ref("target", "Hang from", Kind::None),
              num("innerW", "Opening width", 1, 12, 0.05, "mm", "Room for the chain to pass"),
              num("innerH", "Opening height", 1, 15, 0.05, "mm"),
              num("wire", "Wire Ø", 0.4, 3, 0.05, "mm"),
              pick("style", "Style", {{"loop", "Wire loop"}, {"band", "Flat band"}}),
              when(num("bandW", "Band width", 0.8, 8, 0.05, "mm"), "style=band"),
              num("overlap", "Overlap", 0, 3, 0.05, "mm", "How far the bail sinks into the pendant"),
              num("x", "Shift X", -50, 50, 0.05, "mm"),
              metalParam()};
  b.defaults = {{"target", std::string()}, {"innerW", 3.0}, {"innerH", 4.5}, {"wire", 1.0}, {"style", std::string("loop")}, {"bandW", 2.5}, {"overlap", 0.6}, {"x", 0.0}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    V3 lo{-5, -5, -1}, hi{5, 5, 1};
    if (!n.str("target").empty()) {
      auto t = c.input(n.str("target"), Kind::None, err);
      if (!t) return fail("hang-from object is broken (" + err + ")");
      boundsOf(*t, lo, hi);
    }
    const double w = n.num("wire"), a = n.num("innerH") / 2 + w / 2, bb = n.num("innerW") / 2 + w / 2;
    V3 centre{(lo.x + hi.x) / 2 + n.num("x"), hi.y + a - n.num("overlap"), (lo.z + hi.z) / 2};
    std::vector<V3> loop;  // ellipse in the YZ plane (chain runs along X)
    for (int i = 0; i < 240; i++) { double t = 2 * PI * i / 240; loop.push_back(centre + V3{0, a * std::cos(t), bb * std::sin(t)}); }
    Curve cv(loop, true, V3{1, 0, 0});
    Manifold m;
    if (n.str("style") == "band") {
      std::vector<std::vector<V3>> rings;
      double hw = n.num("bandW") / 2;
      for (int i = 0; i < 240; i++) {
        Frame f = cv.frame(i / 240.0);
        rings.push_back({f.o + f.y * hw - f.z * (w / 2), f.o + f.y * hw + f.z * (w / 2), f.o - f.y * hw + f.z * (w / 2), f.o - f.y * hw - f.z * (w / 2)});
      }
      m = toManifold(loft(rings, true));
    } else {
      m = pipeAlong(cv, w / 2, w / 2, false, 20);
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(m);
    return o;
  };
  return b;
}

BuilderDef jumpRing() {
  BuilderDef b{"jumpRing", "Jump Ring", "Findings", "A round or oval ring of wire"};
  b.params = {num("innerD", "Inner Ø", 1, 30, 0.05, "mm"), num("stretch", "Oval stretch", 1, 2.5, 0.01), num("wire", "Wire Ø", 0.3, 4, 0.05, "mm")};
  for (auto& p : placeParams()) b.params.push_back(p);
  b.params.push_back(metalParam());
  b.defaults = {{"innerD", 4.0}, {"stretch", 1.0}, {"wire", 0.8}, {"metal", std::string("au18y")}};
  for (auto& [k, v] : placeDefaults()) b.defaults[k] = v;
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx&) {
    double r = (n.num("innerD") + n.num("wire")) / 2;
    std::vector<V2> o;
    for (int i = 0; i < 96; i++) { double t = 2 * PI * i / 96; o.push_back({r * std::cos(t) * n.num("stretch"), r * std::sin(t)}); }
    Output out;
    out.kind = Kind::Solid;
    out.metal = n.str("metal");
    out.solid = transform(loopWire(o, 1, 0, n.num("wire") / 2, 96, 16), placeFrom(n));
    return out;
  };
  return b;
}

BuilderDef earringPost() {
  BuilderDef b{"earringPost", "Earring Post", "Findings", "Pick the gem or part to put a post behind (stud earrings)"};
  b.params = {ref("target", "Attach to", Kind::None), num("length", "Post length", 4, 16, 0.1, "mm"), num("dia", "Post Ø", 0.6, 1.3, 0.05, "mm"),
              num("pad", "Base pad Ø", 0, 6, 0.05, "mm", "Disc where the post joins the piece (0 = none)"), num("sink", "Sink into piece", 0, 2, 0.05, "mm"), metalParam()};
  b.defaults = {{"target", std::string()}, {"length", 10.0}, {"dia", 0.9}, {"pad", 2.2}, {"sink", 0.3}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto t = c.input(n.str("target"), Kind::None, err);
    if (!t) return fail("pick what the post attaches to (" + err + ")");
    std::vector<Frame> at;
    // behind a stone the post starts just clear of the culet (and runs down through its setting); behind a part it
    // sinks into the part's underside
    const double clear = 0.4 + std::max(n.num("pad") / 2 * 0.25, n.num("dia") / 2);  // the pad (a flattened disc) and the post's round end too
    if (!t->gems.empty())
      for (auto& g : t->gems) { const GemTemplate& tt = gemTemplate(g.spec); Frame f = g.frame; f.o = f.o - f.z * (tt.girdle / 2 + std::max(tt.pav, g.rest) + clear); at.push_back(f); }
    else { V3 lo, hi; boundsOf(*t, lo, hi); at.push_back({{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}); }
    const double sink = t->gems.empty() ? n.num("sink") : 0;
    std::vector<Manifold> parts;
    for (auto& f : at) {
      V3 base = f.o + f.z * sink, tip = f.o - f.z * n.num("length");
      parts.push_back(Manifold::Hull({Manifold::Sphere(n.num("dia") / 2, 20).Translate(mv(base)), Manifold::Sphere(n.num("dia") / 2, 20).Translate(mv(tip))}));
      if (n.num("pad") > 0) parts.push_back(Manifold::Hull({Manifold::Sphere(n.num("pad") / 2, 32).Scale({1, 1, 0.25}).Translate(mv(f.o))}));
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = fromManifold(Manifold::BatchBoolean(parts, manifold::OpType::Add));
    return o;
  };
  return b;
}

BuilderDef chain() {
  BuilderDef b{"chain", "Chain", "Findings", "Pick a curve: interlocking links along it (necklaces, bracelets)"};
  b.params = {ref("curve", "Curve", Kind::Curve), pick("type", "Link type", {{"cable", "Cable (oval)"}, {"rolo", "Rolo (round)"}, {"box", "Box (square)"}}),
              num("innerL", "Link inner length", 1, 20, 0.05, "mm"), num("innerW", "Link inner width", 0.6, 12, 0.05, "mm"), num("wire", "Wire Ø", 0.3, 3, 0.05, "mm"), metalParam()};
  b.defaults = {{"curve", std::string()}, {"type", std::string("cable")}, {"innerL", 3.2}, {"innerW", 1.8}, {"wire", 0.7}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("curve"), Kind::Curve, err);
    if (!in) return fail("pick a curve (" + err + ")");
    const Curve& cv = *in->curve;
    const std::string type = n.str("type");
    double L = n.num("innerL"), Wd = type == "rolo" ? L : n.num("innerW"), w = n.num("wire");
    // link centre line (inner size + wire), stadium / circle / rounded square
    std::vector<V2> shape;
    double a = (L + w) / 2, bb = (Wd + w) / 2;
    for (int i = 0; i < 64; i++) {
      double t = 2 * PI * i / 64, cx = std::cos(t), sy = std::sin(t);
      if (type == "box") shape.push_back({a * std::copysign(std::pow(std::fabs(cx), 0.3), cx), bb * std::copysign(std::pow(std::fabs(sy), 0.3), sy)});
      else if (type == "rolo") shape.push_back({a * cx, a * sy});
      else shape.push_back({std::max(-a, std::min(a, (a - bb) * std::copysign(1.0, cx) + bb * cx)), bb * sy});
    }
    Mesh link = loopWire(shape, 1, 0, w / 2, 64, 10);
    int count = std::max(2, int(std::floor(cv.length / L)));
    std::vector<Frame> frames;
    for (int i = 0; i < count; i++) {
      Frame f = cv.frame(cv.closed ? double(i) / count : (i + 0.5) / count);
      // links lie along the curve, alternating 90° about the tangent
      frames.push_back(i % 2 ? Frame{f.o, f.x, f.z, cross(f.x, f.z)} : Frame{f.o, f.x, f.y, cross(f.x, f.y)});
    }
    Output o;
    o.kind = Kind::Solid;
    o.metal = n.str("metal");
    o.solid = instances(link, frames);
    return o;
  };
  return b;
}

}  // namespace facet
