// Viewport Control Handles: which parameters can be dragged on the model, and where the handles sit.
// Positions come from the built output, so they follow the gumball and every upstream change.
#include <cmath>
#include <tuple>

#include "data.h"
#include "gems.h"
#include "graph.h"

namespace facet {

std::vector<CtrlHandle> handlesFor(const Node& n, const Output& o) {
  std::vector<CtrlHandle> h;
  auto has = [&](const char* k) { return n.p.count(k) > 0; };
  auto lin = [](double k) { return [k](double v0, double mm) { return v0 + mm * k; }; };
  const std::string& t = n.type;

  // ring size: drag the top of the rail up/down, the inner circumference follows
  if (t == "ringRail" && o.curve) {
    const std::string region = n.str("region");
    V3 top = o.curve->pts[0];
    for (auto& q : o.curve->pts) if (q.z > top.z) top = q;
    h.push_back({"size", top, {0, 0, 1}, [region](double v0, double mm) {
                   const SizeSystem& s = sizeSystem(region);
                   return s.fromCirc(s.toCirc(v0) + 2 * PI * mm);
                 }});
    return h;
  }
  // stones: length / width at the girdle, lift above the rail
  if (!o.gems.empty() && has("L")) {
    const GemInst& g = o.gems.front();
    const Frame& f = g.frame;
    h.push_back({"L", f.o + f.y * (g.spec.L / 2), f.y, lin(2)});
    if (g.spec.W != g.spec.L) h.push_back({"W", f.o + f.x * (g.spec.W / 2), f.x, lin(2)});
    if (has("zOffset")) h.push_back({"zOffset", f.o + f.z * (g.spec.L * 0.45), f.z, lin(1)});
    return h;
  }
  // profile placer: height outward and width across the rail, at the profile's position
  if (t == "profilePlacer" && o.curve) {
    Frame f = o.curve->frame(n.num("position"));
    h.push_back({"height", f.o + f.z * n.num("height"), f.z, lin(1)});
    h.push_back({"width", f.o + f.y * (n.num("width") / 2), f.y, lin(2)});
    return h;
  }
  // ring from curve: width and thickness at the top and bottom of the band
  if (t == "ringFromCurve" && o.curve) {
    const Curve& cv = *o.curve;
    V3 up = std::fabs(cv.normal.value_or(V3{0, 0, 1}).z) > 0.9 ? V3{0, 1, 0} : V3{0, 0, 1};
    double top = 0, best = -1e18;
    for (int i = 0; i < 720; i++) if (double hh = dot(cv.at(i / 720.0), up); hh > best) { best = hh; top = i / 720.0; }
    top += n.num("topU");
    const double sgn = n.flag("inward") ? -1 : 1;
    for (auto [u, W, T] : {std::tuple{top, "topW", "topT"}, std::tuple{top + 0.5, "botW", "botT"}}) {
      Frame f = cv.frame(u - std::floor(u));
      h.push_back({T, f.o + f.z * (sgn * n.num(T)), f.z * sgn, lin(1)});
      h.push_back({W, f.o + f.y * (n.num(W) / 2), f.y, lin(2)});
    }
    return h;
  }
  // flat curves with a diameter (circle) or size
  if (o.curve && o.kind == Kind::Curve && has("d")) {
    V3 c = o.curve->centroid, far = o.curve->pts[0];
    for (auto& q : o.curve->pts) if (len(q - c) > len(far - c)) far = q;
    h.push_back({"d", far, norm(far - c), lin(2)});
    return h;
  }
  // solids: handles on the bounding box for their size parameters
  if (o.kind == Kind::Solid && !o.solid.pos.empty()) {
    V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
    for (size_t i = 0; i < o.solid.pos.size(); i += 3) {
      V3 q{o.solid.pos[i], o.solid.pos[i + 1], o.solid.pos[i + 2]};
      lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)};
      hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
    }
    const V3 c = (lo + hi) * 0.5;
    auto px = [&](const char* k, double per) { if (has(k)) h.push_back({k, {hi.x, c.y, c.z}, {1, 0, 0}, lin(per)}); };
    auto py = [&](const char* k, double per) { if (has(k)) h.push_back({k, {c.x, hi.y, c.z}, {0, 1, 0}, lin(per)}); };
    auto pz = [&](const char* k, double per) { if (has(k)) h.push_back({k, {c.x, c.y, hi.z}, {0, 0, 1}, lin(per)}); };
    if (t == "sphere") px("d", 2);
    else if (t == "box") { px("sx", 2); py("sy", 2); pz("sz", 2); }
    else if (t == "cylinder") { pz("h", 1); px("d1", 2); }
    else if (t == "torus") px("D", 2);
    else if (t == "extrude") pz("height", n.flag("both") ? 2 : 1);
    else if (t == "head") pz("aboveGirdle", 1);
    else if (t == "bezel") pz("height", 1);
    else if (t == "bail" || t == "jumpRing") px("innerD", 2);
    else if (t == "earringPost") pz("length", 1);
  }
  return h;
}

}  // namespace facet
