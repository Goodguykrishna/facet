#include "analysis.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <numeric>
#include <thread>
#include <tuple>

namespace facet {
using manifold::Manifold;

/** f(i) for every i < n on all cores. Each call must only touch its own slot of any output. */
template <class F>
static void parallelFor(size_t n, F f) {
  const size_t threads = std::min<size_t>(n, std::max(1u, std::thread::hardware_concurrency()));
  std::atomic<size_t> next{0};
  std::vector<std::thread> pool;
  for (size_t t = 0; t < threads; t++) pool.emplace_back([&] { for (size_t i; (i = next++) < n;) f(i); });
  for (auto& t : pool) t.join();
}

ClashReport findClashes(const Result& r, double metalTol, double gemTol) {
  struct Stone { const std::string* node; Manifold m; manifold::Box box; V3 o; };
  std::vector<Stone> st;
  for (auto& p : r.parts) {
    if (p.role != Part::Gem) continue;
    Manifold proto = toManifold(p.mesh);  // one template per part, placed by cheap transforms
    for (auto& f : p.frames) {
      Manifold m = proto.Transform(manifold::mat3x4(mv(f.x), mv(f.y), mv(f.z), mv(f.o)));
      st.push_back({&p.nodeId, m, m.BoundingBox(), f.o});  // BoundingBox() also evaluates m: read-only from here on
    }
  }
  ClashReport out;
  out.stones = int(st.size());
  if (st.empty()) return out;

  // stones into metal. Each stone meets metal only inside its own box, so the metal is cut once per 4 mm cell
  // around the stones there and each stone is intersected with that small piece, not the whole band (which
  // grows with every seat). A union of all stones first is slower as soon as stones touch, as pavé does.
  const Manifold metal = toManifold(r.metalUnion);
  if (!metal.IsEmpty()) {
    const auto mb = metal.BoundingBox();
    std::map<std::tuple<int, int, int>, std::vector<size_t>> cells;
    for (size_t i = 0; i < st.size(); i++)
      if (st[i].box.DoesOverlap(mb)) {
        const auto c = st[i].box.Center() / 4.0;
        cells[{int(std::floor(c.x)), int(std::floor(c.y)), int(std::floor(c.z))}].push_back(i);
      }
    std::vector<const std::vector<size_t>*> groups;
    for (auto& [k, members] : cells) groups.push_back(&members);
    std::vector<double> vol(st.size(), 0);
    parallelFor(groups.size(), [&](size_t g) {
      manifold::Box b;
      for (size_t i : *groups[g]) b = b.Union(st[i].box);  // Box::Union(Box) returns the union, it doesn't grow b
      const auto pad = manifold::vec3(0.01), lo = b.min - pad, size = b.Size() + 2.0 * pad;
      const Manifold local = metal ^ Manifold::Cube(size).Translate(lo);
      for (size_t i : *groups[g]) vol[i] = (st[i].m ^ local).Volume();
    });
    for (size_t i = 0; i < st.size(); i++)
      if (vol[i] > metalTol) out.metal.push_back({*st[i].node, {}, st[i].o, vol[i]});
  }

  // stone against stone: sweep along x, so only pairs whose boxes overlap are intersected (not all n² pairs)
  std::vector<size_t> order(st.size());
  std::iota(order.begin(), order.end(), 0);
  std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return st[a].box.min.x < st[b].box.min.x; });
  std::vector<std::pair<size_t, size_t>> pairs;
  for (size_t a = 0; a < order.size(); a++)
    for (size_t b = a + 1; b < order.size() && st[order[b]].box.min.x <= st[order[a]].box.max.x; b++)
      if (st[order[a]].box.DoesOverlap(st[order[b]].box)) pairs.push_back({order[a], order[b]});
  std::vector<double> vol(pairs.size());
  parallelFor(pairs.size(), [&](size_t k) { vol[k] = (st[pairs[k].first].m ^ st[pairs[k].second].m).Volume(); });
  for (size_t k = 0; k < pairs.size(); k++)
    if (vol[k] > gemTol) out.gems.push_back({*st[pairs[k].first].node, *st[pairs[k].second].node, st[pairs[k].first].o, vol[k]});
  return out;
}

}  // namespace facet
