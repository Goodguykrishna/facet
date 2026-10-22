// MatrixGold's Dimension category: linear, angle, radius / diameter dimensions and text notes. They are steps like any
// other (saved, F5 to edit, hidden with H); a radius follows its circle when the circle changes.
#include <cmath>
#include <cstdio>
#include <sstream>

#include "builder_util.h"

namespace facet {
using namespace bu;
namespace {
std::vector<V3> pointsOf(const std::string& txt) {
  std::vector<V3> out;
  std::string t = txt;
  for (auto& ch : t) if (ch == ';') ch = '\n';
  std::stringstream ss(t);
  std::string line;
  while (std::getline(ss, line)) {
    std::stringstream ls(line);
    V3 p;
    if (ls >> p.x >> p.y >> p.z) out.push_back(p);
  }
  return out;
}
std::string mm(double v, int dec) {
  char b[48];
  std::snprintf(b, sizeof b, "%.*f", dec, v);
  return b;
}
void seg(std::vector<float>& l, V3 a, V3 b) { l.insert(l.end(), {float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)}); }
}  // namespace

BuilderDef dimension() {
  BuilderDef b{"dimension", "Dimension", "Dimension", "Linear: click two points then where the line goes · Angle: point, corner, point · Radius / Diameter: pick a circle · Text: click where"};
  b.params = {pick("kind", "Kind", {{"linear", "Linear"}, {"angle", "Angle"}, {"radius", "Radius"}, {"diameter", "Diameter"}, {"text", "Text note"}}),
              when(ParamDef{"points", "Points (x y z; …)", PKind::Text}, "kind=linear|angle|text"),
              when(ref("curve", "Circle", Kind::Curve), "kind=radius|diameter"),
              when(ParamDef{"text", "Text", PKind::Text}, "kind=text"),
              num("decimals", "Decimals", 0, 4, 1), num("tick", "Arrow size", 0.1, 5, 0.05, "mm")};
  b.defaults = {{"kind", std::string("linear")}, {"points", std::string()}, {"curve", std::string()}, {"text", std::string("Note")}, {"decimals", 2.0}, {"tick", 0.6}};
  b.out = Kind::None;
  b.build = [](const Node& n, Ctx& c) {
    const std::string kind = n.str("kind");
    const auto P = pointsOf(n.str("points"));
    const int dec = int(n.num("decimals"));
    const double tick = n.num("tick");
    Output o;
    o.kind = Kind::None;
    if (kind == "linear") {
      if (P.size() < 2) return fail("click the two points to measure");
      const V3 a = P[0], b2 = P[1], dir = norm(b2 - a);
      const V3 place = P.size() > 2 ? P[2] : a + V3{0, 0, 0};
      V3 off = (place - a) - dir * dot(place - a, dir);  // the dimension line sits where the third click was
      const V3 a2 = a + off, b3 = b2 + off, side = len(off) > 1e-9 ? norm(off) : V3{0, 0, 0};
      seg(o.lines, a, a2 + side * (tick * 0.6));       // extension lines, a little past the dimension line
      seg(o.lines, b2, b3 + side * (tick * 0.6));
      seg(o.lines, a2, b3);                            // the dimension line
      const V3 slash = norm(dir + side) * tick;        // architectural ticks at both ends
      seg(o.lines, a2 - slash, a2 + slash);
      seg(o.lines, b3 - slash, b3 + slash);
      o.labels.push_back({(a2 + b3) * 0.5 + side * (tick * 1.4), mm(len(b2 - a), dec) + " mm"});
    } else if (kind == "angle") {
      if (P.size() < 3) return fail("click a point, the corner, then a point on the other side");
      const V3 v = P[1], da = norm(P[0] - v), db = norm(P[2] - v);
      const double ang = std::acos(std::clamp(dot(da, db), -1.0, 1.0));
      const double r = std::max(0.5, 0.6 * std::min(len(P[0] - v), len(P[2] - v)));
      seg(o.lines, v, P[0]);
      seg(o.lines, v, P[2]);
      V3 axis = cross(da, db);
      if (len(axis) < 1e-9) axis = V3{0, 0, 1};
      axis = norm(axis);
      const V3 perp = cross(axis, da);
      V3 prev = v + da * r;
      for (int i = 1; i <= 32; i++) {  // the arc between the arms
        const double t = ang * i / 32;
        const V3 q = v + (da * std::cos(t) + perp * std::sin(t)) * r;
        seg(o.lines, prev, q);
        prev = q;
      }
      o.labels.push_back({v + (da * std::cos(ang / 2) + perp * std::sin(ang / 2)) * (r + tick * 2), mm(ang / DEG, std::max(0, dec - 1)) + "°"});
    } else if (kind == "radius" || kind == "diameter") {
      std::string err;
      auto in = c.input(n.str("curve"), Kind::Curve, err);
      if (!in || !in->curve) return fail("pick a circle or arc (" + err + ")");
      const Curve& cv = *in->curve;
      V3 ctr = cv.centroid;
      double r = 0;
      for (auto& p : cv.pts) r += len(p - ctr);
      r /= std::max<size_t>(1, cv.pts.size());
      const V3 rim = cv.at(0.125), d = norm(rim - ctr);
      if (kind == "radius") seg(o.lines, ctr, rim);
      else seg(o.lines, ctr - d * r, ctr + d * r);
      seg(o.lines, rim, rim + d * (tick * 2.5));  // leader past the rim to the text
      o.labels.push_back({rim + d * (tick * 4), (kind == "radius" ? "R " : "Ø ") + mm(kind == "radius" ? r : 2 * r, dec) + " mm"});
    } else if (kind == "text") {
      if (P.empty()) return fail("click where the note goes");
      o.labels.push_back({P[0], n.str("text").empty() ? std::string("Note") : n.str("text")});
      seg(o.lines, P[0] - V3{tick, 0, 0}, P[0] + V3{tick, 0, 0});
    } else return fail("unknown kind");
    return o;
  };
  return b;
}

}  // namespace facet
