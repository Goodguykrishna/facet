#include "analysis.h"
#include "bvh.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <random>
#include <thread>
#include <tuple>

namespace facet {
using manifold::Manifold;

namespace {

/** f(i) for every i < n on all cores. Each call must only touch its own slot of any output. */
template <class F>
void parallelFor(size_t n, F f) {
  const size_t threads = std::min<size_t>(n, std::max(1u, std::thread::hardware_concurrency()));
  std::atomic<size_t> next{0};
  std::vector<std::thread> pool;
  for (size_t t = 0; t < threads; t++) pool.emplace_back([&] { for (size_t i; (i = next++) < n;) f(i); });
  for (auto& t : pool) t.join();
}

/** Every stone placed in the design, plus the metal near it: the metal is cut once per 4 mm cell around the stones
    there (grown by `margin`), so each stone is compared with a small local piece instead of the whole band, which
    grows with every seat. */
struct Stones {
  struct Stone { const std::string* node; Manifold m; manifold::Box box; V3 o; size_t cell = 0; };
  std::vector<Stone> st;
  Manifold metal;
  std::vector<Manifold> local;  // per cell
  Stones(const Result& r, double margin) {
    for (auto& p : r.parts) {
      if (p.role != Part::Gem) continue;
      Manifold proto = toManifold(p.mesh);  // one template per part, placed by cheap transforms
      for (auto& f : p.frames) {
        Manifold m = proto.Transform(manifold::mat3x4(mv(f.x), mv(f.y), mv(f.z), mv(f.o)));
        st.push_back({&p.nodeId, m, m.BoundingBox(), f.o});  // BoundingBox() also evaluates m: read-only from here on
      }
    }
    metal = toManifold(r.metalUnion);
    if (st.empty() || metal.IsEmpty()) return;
    std::map<std::tuple<int, int, int>, std::vector<size_t>> cells;
    for (size_t i = 0; i < st.size(); i++) {
      const auto c = st[i].box.Center() / 4.0;
      cells[{int(std::floor(c.x)), int(std::floor(c.y)), int(std::floor(c.z))}].push_back(i);
    }
    std::vector<const std::vector<size_t>*> groups;
    for (auto& [k, members] : cells) {
      for (size_t i : members) st[i].cell = groups.size();
      groups.push_back(&members);
    }
    local.resize(groups.size());
    parallelFor(groups.size(), [&](size_t g) {
      manifold::Box b;
      for (size_t i : *groups[g]) b = b.Union(st[i].box);  // Box::Union(Box) returns the union, it doesn't grow b
      const auto pad = manifold::vec3(0.01 + margin), lo = b.min - pad, size = b.Size() + 2.0 * pad;
      local[g] = metal ^ Manifold::Cube(size).Translate(lo);
      local[g].NumTri();  // evaluate now, read-only afterwards
    });
  }
  /** Pairs of stones whose boxes (grown by `gap`) overlap: a sweep along x, not all n² pairs. */
  std::vector<std::pair<size_t, size_t>> neighbours(double gap) const {
    std::vector<size_t> order(st.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return st[a].box.min.x < st[b].box.min.x; });
    std::vector<std::pair<size_t, size_t>> out;
    for (size_t a = 0; a < order.size(); a++) {
      manifold::Box A = st[order[a]].box;
      A.min -= manifold::vec3(gap);
      A.max += manifold::vec3(gap);
      for (size_t b = a + 1; b < order.size() && st[order[b]].box.min.x <= A.max.x; b++)
        if (A.DoesOverlap(st[order[b]].box)) out.push_back({order[a], order[b]});
    }
    return out;
  }
};

}  // namespace

ClashReport findClashes(const Result& r, double metalTol, double gemTol) {
  Stones s(r, 0);
  ClashReport out;
  out.stones = int(s.st.size());
  if (s.st.empty()) return out;
  if (!s.local.empty()) {  // stones into metal (a union of all stones first is slower once stones touch, as pavé does)
    std::vector<double> vol(s.st.size(), 0);
    parallelFor(s.st.size(), [&](size_t i) { vol[i] = (s.st[i].m ^ s.local[s.st[i].cell]).Volume(); });
    for (size_t i = 0; i < s.st.size(); i++)
      if (vol[i] > metalTol) out.metal.push_back({*s.st[i].node, {}, s.st[i].o, vol[i]});
  }
  const auto pairs = s.neighbours(0);  // stone against stone: only pairs whose boxes overlap
  std::vector<double> vol(pairs.size());
  parallelFor(pairs.size(), [&](size_t k) { vol[k] = (s.st[pairs[k].first].m ^ s.st[pairs[k].second].m).Volume(); });
  for (size_t k = 0; k < pairs.size(); k++)
    if (vol[k] > gemTol) out.gems.push_back({*s.st[pairs[k].first].node, *s.st[pairs[k].second].node, s.st[pairs[k].first].o, vol[k]});
  return out;
}

// A wall made exactly at the limit reads a few µm under it on a faceted curve: far below any printer or casting resolution.
static constexpr double kTolerance = 0.01;

std::vector<float> vertexThickness(const Mesh& m) {
  const size_t nv = m.pos.size() / 3, n = m.tris();
  std::vector<V3> vn(nv);
  auto P = [&](uint32_t v) { const float* p = &m.pos[size_t(v) * 3]; return V3{p[0], p[1], p[2]}; };
  for (size_t t = 0; t < n; t++) {  // area-weighted vertex normals, outward
    const uint32_t a = m.tri[t * 3], b = m.tri[t * 3 + 1], c = m.tri[t * 3 + 2];
    const V3 f = cross(P(b) - P(a), P(c) - P(a));
    vn[a] = vn[a] + f; vn[b] = vn[b] + f; vn[c] = vn[c] + f;
  }
  std::vector<float> out(nv, std::numeric_limits<float>::infinity());
  if (!n) return out;
  const Bvh bvh(m);
  for (size_t v = 0; v < nv; v++) {
    if (len(vn[v]) < 1e-12) continue;
    const V3 d = -norm(vn[v]), o = P(uint32_t(v)) + d * 1e-4;
    const double t = bvh.ray(o, d, 1e-6);
    if (std::isfinite(t)) out[v] = float(t + 1e-4);
  }
  return out;
}

WallReport wallThickness(const Mesh& m, double limit, int samples) {
  WallReport w;
  const size_t n = m.tris();
  if (!n || samples < 0) return w;
  std::vector<double> cum(n);
  std::vector<V3> nrm(n);
  double total = 0;
  auto P = [&](size_t t, int k) { const float* p = &m.pos[m.tri[t * 3 + k] * 3]; return V3{p[0], p[1], p[2]}; };
  for (size_t t = 0; t < n; t++) {
    const V3 c = cross(P(t, 1) - P(t, 0), P(t, 2) - P(t, 0));
    total += len(c) / 2;
    cum[t] = total;
    nrm[t] = norm(c);  // outward: Manifold meshes wind counter-clockwise seen from outside
  }
  w.area = total;
  if (samples == 0) samples = int(std::clamp(total * 60, 20000.0, 300000.0));
  const Bvh bvh(m);
  std::mt19937 rng(20261016);  // fixed seed: the same design always gives the same report
  std::uniform_real_distribution<double> U(0, 1);
  std::vector<double> thick(size_t(samples), std::numeric_limits<double>::infinity());
  std::vector<V3> at(static_cast<size_t>(samples));
  std::vector<char> parallel(size_t(samples), 0);
  for (int k = 0; k < samples; k++) {
    const size_t t = std::min(n - 1, size_t(std::lower_bound(cum.begin(), cum.end(), U(rng) * total) - cum.begin()));
    double a = U(rng), b = U(rng);
    if (a + b > 1) a = 1 - a, b = 1 - b;
    at[size_t(k)] = P(t, 0) + (P(t, 1) - P(t, 0)) * a + (P(t, 2) - P(t, 0)) * b;
    if (len(nrm[t]) < 0.5) continue;  // degenerate triangle
    const double eps = 1e-4;
    uint32_t far = 0;
    thick[size_t(k)] = bvh.ray(at[size_t(k)] - nrm[t] * eps, -nrm[t], 1e-6, &far) + eps;  // straight through to the opposite wall
    if (std::isfinite(thick[size_t(k)])) parallel[size_t(k)] = dot(nrm[far], nrm[t]) < -0.866;  // far side faces back within 30°
  }
  w.samples = samples;
  std::vector<size_t> thinIdx;
  double minT = std::numeric_limits<double>::infinity();
  for (size_t k = 0; k < size_t(samples); k++) {
    if (!std::isfinite(thick[k])) continue;
    minT = std::min(minT, thick[k]);
    if (thick[k] < limit - kTolerance) thinIdx.push_back(k);
  }
  w.min = std::isfinite(minT) ? minT : 0;
  w.thinArea = total * double(thinIdx.size()) / samples;
  std::sort(thinIdx.begin(), thinIdx.end(), [&](size_t a, size_t b) { return thick[a] < thick[b]; });
  for (size_t k : thinIdx) {
    bool near = false;
    for (auto& s : w.thin) near = near || len(s.at - at[k]) < 1.0;
    if (!near) w.thin.push_back({at[k], thick[k]});
    if (w.thin.size() >= 50) break;
  }
  const double perSample = total / samples;  // each thin sample stands for this much surface; give it to its nearest spot
  for (size_t k : thinIdx) {
    ThinSpot* best = nullptr;
    double bd = 1.5;
    for (auto& s : w.thin) if (double dd = len(s.at - at[k]); dd < bd) { bd = dd; best = &s; }
    if (!best) continue;
    best->area += perSample;
    if (parallel[k]) best->wallMin = best->wallArea > 0 ? std::min(best->wallMin, thick[k]) : thick[k], best->wallArea += perSample;
  }
  return w;
}

std::vector<ProductionRules> productionPresets() {
  ProductionRules gold;  // the defaults
  ProductionRules silver = gold;
  silver.process = "Cast silver";
  silver.minWall = 0.8;
  silver.minProng = 0.9;
  silver.minBead = 0.5;
  ProductionRules dmls = gold;
  dmls.process = "Direct metal print";
  dmls.minWall = 0.4;
  dmls.minProng = 0.6;
  dmls.minBead = 0.4;
  return {gold, silver, dmls};
}

int ProductionReport::fails() const { return int(std::count_if(checks.begin(), checks.end(), [](auto& c) { return c.level == Check::Fail; })); }
int ProductionReport::warnings() const { return int(std::count_if(checks.begin(), checks.end(), [](auto& c) { return c.level == Check::Warn; })); }

static std::string mm(double v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.2f mm", v);
  return b;
}

ProductionReport productionCheck(const Result& r, const std::vector<Node>& nodes, const ProductionRules& R) {
  ProductionReport rep;
  auto add = [&](std::string name, Check::Level level, std::string detail, std::vector<V3> where = {}) {
    rep.checks.push_back({std::move(name), level, std::move(detail), std::move(where)});
  };
  std::map<std::string, std::string> nameOf;
  for (auto& n : nodes) nameOf[n.id] = n.name;
  auto label = [&](const std::string& id) { auto it = nameOf.find(id); return it != nameOf.end() && !it->second.empty() ? it->second : id; };

  // the metal itself
  if (!r.stats.hasMetal) add("Metal", Check::Fail, "there is no metal to make");
  else if (!r.stats.watertight) add("Closed solid", Check::Fail, "the metal is not one closed (watertight) solid");
  else add("Closed solid", Check::Pass, "the metal is a closed, valid solid");
  if (!r.stats.errors.empty())
    add("Steps", Check::Fail, std::to_string(r.stats.errors.size()) + " step(s) failed and are missing: " + r.stats.errors.front());
  else add("Steps", Check::Pass, "every step built");

  // walls: two nearly parallel surfaces too close together over a real area. Where surfaces meet at an angle the metal
  // is only thin near where they meet: an edge, tip or feather (prong notch sides, seat rims): worth a look, not a failure.
  if (r.stats.hasMetal) {
    rep.wall = wallThickness(r.metalUnion, R.minWall);
    std::vector<V3> walls, edges;
    double wallArea = 0, wallMin = 1e9;
    for (auto& s : rep.wall.thin) {
      if (s.wallArea >= R.minThinArea) { walls.push_back(s.at); wallArea += s.wallArea; wallMin = std::min(wallMin, s.wallMin); }
      else edges.push_back(s.at);
    }
    char b[240];
    if (walls.empty()) {
      std::snprintf(b, sizeof b, "no wall thinner than %.2f mm over %.2f mm² or more", R.minWall, R.minThinArea);
      add("Wall thickness", Check::Pass, b);
    } else {
      std::snprintf(b, sizeof b, "%zu thin wall(s) below %.2f mm, %.1f mm² in all; thinnest %.2f mm", walls.size(), R.minWall, wallArea, wallMin);
      add("Wall thickness", Check::Fail, b, walls);
    }
    if (edges.empty()) add("Thin edges and tips", Check::Pass, "no thin edges or tips");
    else {
      std::snprintf(b, sizeof b, "%zu place(s) thinner than %.2f mm where surfaces meet at an angle, or too small to count as a wall (notch sides, "
                    "rims, tips): check each is intended", edges.size(), R.minWall);
      add("Thin edges and tips", Check::Warn, b, edges);
    }
  }

  // prongs and beads, from the steps that make them (scaled with the step's own gumball scale)
  {
    std::vector<std::string> thin;
    for (auto& n : nodes) {
      if (!r.kinds.count(n.id) || !n.visible) continue;
      const double sc = n.p.count("_s") ? n.num("_s") : 1.0;
      auto test = [&](const char* key, double limit, const char* what) {
        if (n.p.count(key) && n.num(key) * sc < limit - 1e-9) thin.push_back(n.name + ": " + what + " " + mm(n.num(key) * sc) + " < " + mm(limit));
      };
      if (n.type == "head") { test("tip", R.minProng, "prong tip Ø"); test("base", R.minProng, "prong base Ø"); }
      else if (n.type == "prongPlacer" || n.type == "prongsOnSurface") test("dia", R.minProng, "prong Ø");
      else if (n.type == "halo") test("prongDia", R.minProng, "prong Ø");
      else if (n.type == "paveBeads") test("dia", R.minBead, "bead Ø");
    }
    std::string detail;
    for (auto& t : thin) detail += (detail.empty() ? "" : "; ") + t;
    add("Prongs and beads", thin.empty() ? Check::Pass : Check::Fail, thin.empty() ? "every prong and bead is at or above the minimum" : detail);
  }

  // stones: collisions, held by metal, distance between neighbours
  {
    Stones s(r, R.maxStoneLift + 0.5);
    if (!s.st.empty()) {
      std::vector<double> into(s.st.size(), 0), gap(s.st.size(), 0);
      const double search = R.maxStoneLift + 0.5;
      parallelFor(s.st.size(), [&](size_t i) {
        if (s.local.empty()) { gap[i] = search; return; }
        const Manifold& near = s.local[s.st[i].cell];
        into[i] = (s.st[i].m ^ near).Volume();
        gap[i] = near.IsEmpty() ? search : s.st[i].m.MinGap(near, search);
      });
      std::vector<V3> clash, loose;
      std::set<std::string> clashNodes, looseNodes;
      for (size_t i = 0; i < s.st.size(); i++) {
        if (into[i] > 0.01) { clash.push_back(s.st[i].o); clashNodes.insert(label(*s.st[i].node)); }
        else if (gap[i] > R.maxStoneLift) { loose.push_back(s.st[i].o); looseNodes.insert(label(*s.st[i].node)); }
      }
      auto names = [](const std::set<std::string>& n) { std::string out; for (auto& x : n) out += (out.empty() ? "" : ", ") + x; return out; };
      add("Stones into metal", clash.empty() ? Check::Pass : Check::Fail,
          clash.empty() ? "no stone cuts into the metal" : std::to_string(clash.size()) + " stone(s) cut into metal (" + names(clashNodes) + ")", clash);
      add("Stones held", loose.empty() ? Check::Pass : Check::Fail,
          loose.empty() ? "every stone touches metal (within " + mm(R.maxStoneLift) + ")"
                        : std::to_string(loose.size()) + " stone(s) further than " + mm(R.maxStoneLift) + " from any metal (" + names(looseNodes) + ")",
          loose);
      const auto pairs = s.neighbours(R.minStoneGap);
      std::vector<double> vol(pairs.size()), apart(pairs.size());
      parallelFor(pairs.size(), [&](size_t k) {
        const auto& a = s.st[pairs[k].first].m;
        const auto& b = s.st[pairs[k].second].m;
        vol[k] = (a ^ b).Volume();
        apart[k] = vol[k] > 1e-3 ? 0 : a.MinGap(b, R.minStoneGap);
      });
      std::vector<V3> overlap, close;
      for (size_t k = 0; k < pairs.size(); k++) {
        if (vol[k] > 1e-3) overlap.push_back(s.st[pairs[k].first].o);
        else if (apart[k] < R.minStoneGap - 1e-6) close.push_back(s.st[pairs[k].first].o);
      }
      add("Stones overlap", overlap.empty() ? Check::Pass : Check::Fail,
          overlap.empty() ? "no two stones overlap" : std::to_string(overlap.size()) + " pair(s) of stones overlap", overlap);
      add("Space between stones", close.empty() ? Check::Pass : Check::Warn,
          close.empty() ? "neighbouring stones are at least " + mm(R.minStoneGap) + " apart"
                        : std::to_string(close.size()) + " pair(s) closer than " + mm(R.minStoneGap) + ": tight for setting and polishing",
          close);
    }
  }

  // separate pieces
  if (r.stats.hasMetal) {
    const size_t pieces = toManifold(r.metalUnion).Decompose().size();
    add("Separate pieces", pieces <= 1 ? Check::Pass : Check::Warn,
        pieces <= 1 ? "the metal is one piece"
                    : std::to_string(pieces) + " separate metal pieces: right for chains and pairs, wrong for a part that should be attached");
  }

  // casting shrinkage
  add("Shrinkage", Check::Pass,
      R.shrinkage > 0 ? "export is scaled up " + std::to_string(R.shrinkage).substr(0, 4) + " % for " + R.process
                      : "no shrinkage compensation is applied on export (set it, or confirm your caster applies their own)");

  rep.notChecked = {"Prong strength and how well each prong grips its stone",
                    "Stone seat depth and bearing fit to the actual stones",
                    "Casting: sprue placement, porosity, metal flow into thin areas",
                    "Printer-specific supports, orientation and resolution",
                    "Stones that cannot take the heat of casting in place",
                    "Surface finish, engraving and milgrain resolution after polishing",
                    "Fit and comfort on the wearer"};
  return rep;
}

}  // namespace facet
