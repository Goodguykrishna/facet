// MatrixGold's Mesh category (Repair, Reduce) and Manufacturing tools (Sprue, Ring Rail Support).
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <tuple>

#include "builder_util.h"

namespace facet {
using namespace bu;
namespace {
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
Output metalOut(const Node& n, const Mesh& m) {
  Output o;
  o.kind = Kind::Solid;
  o.metal = n.str("metal");
  o.solid = m;
  return o;
}
}  // namespace

/** Weld, drop broken faces, make the winding consistent, close holes. Returns what it did. */
Mesh repairMesh(const Mesh& in, std::string& report) {
  if (in.tri.empty()) { report = "empty mesh"; return in; }
  V3 lo{1e18, 1e18, 1e18}, hi{-1e18, -1e18, -1e18};
  for (size_t i = 0; i + 2 < in.pos.size(); i += 3) {
    lo = {std::min(lo.x, double(in.pos[i])), std::min(lo.y, double(in.pos[i + 1])), std::min(lo.z, double(in.pos[i + 2]))};
    hi = {std::max(hi.x, double(in.pos[i])), std::max(hi.y, double(in.pos[i + 1])), std::max(hi.z, double(in.pos[i + 2]))};
  }
  const double tol = std::max(1e-6, len(hi - lo) * 1e-6);
  // 1. weld vertices that sit on top of each other
  std::map<std::tuple<long long, long long, long long>, uint32_t> at;
  std::vector<uint32_t> remap(in.pos.size() / 3);
  Mesh m;
  for (size_t i = 0; i < remap.size(); i++) {
    auto key = std::make_tuple(std::llround(in.pos[i * 3] / tol), std::llround(in.pos[i * 3 + 1] / tol), std::llround(in.pos[i * 3 + 2] / tol));
    auto it = at.find(key);
    if (it == at.end()) {
      it = at.emplace(key, uint32_t(m.pos.size() / 3)).first;
      m.pos.insert(m.pos.end(), {in.pos[i * 3], in.pos[i * 3 + 1], in.pos[i * 3 + 2]});
    }
    remap[i] = it->second;
  }
  const size_t welded = remap.size() - m.pos.size() / 3;
  // 2. drop degenerate and duplicate triangles
  std::set<std::tuple<uint32_t, uint32_t, uint32_t>> seen;
  size_t dropped = 0;
  for (size_t t = 0; t + 2 < in.tri.size(); t += 3) {
    uint32_t a = remap[in.tri[t]], b = remap[in.tri[t + 1]], c = remap[in.tri[t + 2]];
    if (a == b || b == c || a == c) { dropped++; continue; }
    std::array<uint32_t, 3> k{a, b, c};
    std::sort(k.begin(), k.end());
    if (!seen.insert({k[0], k[1], k[2]}).second) { dropped++; continue; }
    m.tri.insert(m.tri.end(), {a, b, c});
  }
  // 3. consistent winding: walk across shared edges, flipping neighbours that run the same way
  const size_t nt = m.tri.size() / 3;
  std::map<std::pair<uint32_t, uint32_t>, std::vector<size_t>> edgeTris;
  for (size_t t = 0; t < nt; t++)
    for (int k = 0; k < 3; k++) {
      uint32_t a = m.tri[t * 3 + k], b = m.tri[t * 3 + (k + 1) % 3];
      edgeTris[{std::min(a, b), std::max(a, b)}].push_back(t);
    }
  std::vector<int> state(nt, 0);  // 0 unvisited, 1 kept, 2 flipped
  size_t flipped = 0;
  auto dirOf = [&](size_t t, uint32_t a, uint32_t b) {  // +1 if t runs a→b, −1 if b→a
    for (int k = 0; k < 3; k++) {
      uint32_t x = m.tri[t * 3 + k], y = m.tri[t * 3 + (k + 1) % 3];
      if (x == a && y == b) return 1;
      if (x == b && y == a) return -1;
    }
    return 0;
  };
  for (size_t s0 = 0; s0 < nt; s0++) {
    if (state[s0]) continue;
    state[s0] = 1;
    std::vector<size_t> stack{s0};
    while (!stack.empty()) {
      size_t t = stack.back();
      stack.pop_back();
      for (int k = 0; k < 3; k++) {
        uint32_t a = m.tri[t * 3 + k], b = m.tri[t * 3 + (k + 1) % 3];
        auto& list = edgeTris[{std::min(a, b), std::max(a, b)}];
        if (list.size() != 2) continue;  // boundary or non-manifold: no reliable neighbour
        size_t u = list[0] == t ? list[1] : list[0];
        if (state[u]) continue;
        if (dirOf(u, a, b) == dirOf(t, a, b)) { std::swap(m.tri[u * 3 + 1], m.tri[u * 3 + 2]); flipped++; }
        state[u] = 1;
        stack.push_back(u);
      }
    }
  }
  // 4. close holes: each loop of boundary edges gets a fan around its centre
  std::map<uint32_t, uint32_t> next;  // boundary edges, following the hole's own direction (reverse of its triangle)
  for (auto& [e, list] : edgeTris) {
    if (list.size() != 1) continue;
    const size_t t = list[0];
    const int d = dirOf(t, e.first, e.second);
    if (d == 1) next[e.second] = e.first; else next[e.first] = e.second;
  }
  size_t holes = 0;
  while (!next.empty()) {
    std::vector<uint32_t> loop{next.begin()->first};
    uint32_t cur = next.begin()->second;
    next.erase(next.begin());
    while (cur != loop.front() && next.count(cur) && loop.size() < 100000) {
      loop.push_back(cur);
      uint32_t nx = next[cur];
      next.erase(cur);
      cur = nx;
    }
    if (loop.size() < 3 || cur != loop.front()) continue;
    V3 c{0, 0, 0};
    for (auto v : loop) c = c + V3{m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2]};
    c = c * (1.0 / loop.size());
    const uint32_t ci = uint32_t(m.pos.size() / 3);
    m.pos.insert(m.pos.end(), {float(c.x), float(c.y), float(c.z)});
    for (size_t i = 0; i < loop.size(); i++) m.tri.insert(m.tri.end(), {loop[i], loop[(i + 1) % loop.size()], ci});
    holes++;
  }
  // 5. outward: a closed solid has positive volume
  if (volume(m) < 0) for (size_t t = 0; t + 2 < m.tri.size(); t += 3) std::swap(m.tri[t + 1], m.tri[t + 2]);
  report = "welded " + std::to_string(welded) + " points, removed " + std::to_string(dropped) + " broken faces, turned " + std::to_string(flipped) +
           ", closed " + std::to_string(holes) + " hole(s)";
  return m;
}

BuilderDef meshRepair() {
  BuilderDef b{"meshRepair", "Mesh Repair", "Mesh", "Pick a mesh (an import or scan): welded, broken faces removed, winding fixed, holes closed: ready to print"};
  b.params = {ref("input", "Mesh", Kind::Solid), flag("hideInput", "Hide the original"), metalParam()};
  b.defaults = {{"input", std::string()}, {"hideInput", true}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    if (!in) return fail("pick a mesh (" + err + ")");
    std::string report;
    Mesh fixed = repairMesh(in->solid, report);
    manifold::Manifold mf = toManifold(fixed);
    if (mf.Status() != manifold::Manifold::Error::NoError || mf.IsEmpty()) return fail("still not a closed solid after repair (" + report + ")");
    Output o = metalOut(n, fromManifold(mf));
    if (n.flag("hideInput")) o.owns.insert(n.str("input"));
    return o;
  };
  return b;
}

BuilderDef meshReduce() {
  BuilderDef b{"meshReduce", "Reduce Mesh", "Mesh", "Pick a solid: fewer triangles within a tolerance (smaller files, faster views)"};
  b.params = {ref("input", "Solid", Kind::Solid), num("tolerance", "Tolerance", 0.001, 0.5, 0.001, "mm", "How far the surface may move"), flag("hideInput", "Hide the original"), metalParam()};
  b.defaults = {{"input", std::string()}, {"tolerance", 0.01}, {"hideInput", true}, {"metal", std::string("au18y")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto in = c.input(n.str("input"), Kind::Solid, err);
    if (!in) return fail("pick a solid (" + err + ")");
    manifold::Manifold m = toManifold(in->solid);
    if (m.Status() != manifold::Manifold::Error::NoError) return fail("not a closed solid: run Mesh Repair first");
    Output o = metalOut(n, fromManifold(m.Simplify(n.num("tolerance"))));
    if (n.flag("hideInput")) o.owns.insert(n.str("input"));
    return o;
  };
  return b;
}

// Manufacturing: wax / resin sprues where you click, flared where they meet the piece
BuilderDef sprue() {
  BuilderDef b{"sprue", "Sprue", "Manufacturing", "Click on the metal where each sprue goes (Enter to finish): casting sprues, flared at the piece"};
  b.params = {ParamDef{"points", "Points (x y z nx ny nz; …)", PKind::Text}, num("dia", "Diameter", 0.5, 8, 0.05, "mm"), num("length", "Length", 1, 60, 0.5, "mm"),
              num("flare", "Flare at the piece", 1, 3, 0.05, "", "Base diameter ÷ sprue diameter"), num("sink", "Sink into the piece", 0, 2, 0.05, "mm"), metalParam()};
  b.defaults = {{"points", std::string()}, {"dia", 2.5}, {"length", 12.0}, {"flare", 1.6}, {"sink", 0.3}, {"metal", std::string("wax")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx&) {
    const auto pts = pointsWithNormals(n.str("points"));
    if (pts.empty()) return fail("click on the metal where the sprue goes");
    std::vector<manifold::Manifold> parts;
    const double r = n.num("dia") / 2, L = n.num("length"), rf = r * n.num("flare"), sink = n.num("sink");
    for (auto& [p, nn] : pts) {
      const V3 base = p - nn * sink, neck = p + nn * std::max(r, (rf - r) * 1.5), end = p + nn * L;
      parts.push_back(manifold::Manifold::Hull({manifold::Manifold::Sphere(rf, 32).Scale({1, 1, 0.3}).Translate(mv(base)), manifold::Manifold::Sphere(r, 32).Translate(mv(neck))}));
      parts.push_back(manifold::Manifold::Hull({manifold::Manifold::Sphere(r, 32).Translate(mv(neck)), manifold::Manifold::Sphere(r, 32).Translate(mv(end))}));
    }
    return metalOut(n, fromManifold(manifold::Manifold::BatchBoolean(parts, manifold::OpType::Add)));
  };
  return b;
}

// Manufacturing: spokes across the finger hole so a printed ring keeps its shape (cut off after printing)
BuilderDef ringSupport() {
  BuilderDef b{"ringSupport", "Ring Rail Support", "Manufacturing", "Pick the ring rail: spokes across the finger hole that keep a printed ring round"};
  b.params = {ref("rail", "Ring rail", Kind::Curve), num("spokes", "Spokes", 1, 6, 1), num("dia", "Spoke Ø", 0.4, 4, 0.05, "mm"), num("rot", "Rotation", 0, 180, 1, "°"),
              num("inset", "Into the shank", 0, 2, 0.05, "mm"), metalParam()};
  b.defaults = {{"rail", std::string()}, {"spokes", 2.0}, {"dia", 1.0}, {"rot", 45.0}, {"inset", 0.5}, {"metal", std::string("wax")}};
  b.out = Kind::Solid;
  b.build = [](const Node& n, Ctx& c) {
    std::string err;
    auto rail = c.input(n.str("rail"), Kind::Curve, err);
    if (!rail) return fail("pick a ring rail (" + err + ")");
    const Curve& cv = *rail->curve;
    const V3 ctr = cv.centroid;
    const double r = len(cv.at(0) - ctr) + n.num("inset"), rad = n.num("dia") / 2;
    const int k = int(n.num("spokes"));
    std::vector<manifold::Manifold> parts;
    for (int i = 0; i < k; i++) {
      const double u = n.num("rot") / 360.0 + 0.5 * i / k;  // spokes go right across: k spokes = 2k ends
      const V3 a = cv.at(u - std::floor(u)), dir = norm(a - ctr);
      parts.push_back(manifold::Manifold::Hull({manifold::Manifold::Sphere(rad, 20).Translate(mv(ctr + dir * r)), manifold::Manifold::Sphere(rad, 20).Translate(mv(ctr - dir * r))}));
    }
    parts.push_back(manifold::Manifold::Sphere(rad * 2, 24).Translate(mv(ctr)));  // hub
    return metalOut(n, fromManifold(manifold::Manifold::BatchBoolean(parts, manifold::OpType::Add)));
  };
  return b;
}

}  // namespace facet
