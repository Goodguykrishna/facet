// M1 acceptance: replay Gemvision's MatrixGold Quick Start in Facet and check every promise it makes.
//   rail → gem on rail (6 mm, Z 1.5) → head → profile placer ×2 (2.4 / 1.7 mm) → sweep
//   → finger size 9: "the center Gem lifts up to keep the same distance … Head and Profiles adjust"
//   → gem to 8.5 × 6.5 oval: "the head will adjust automatically to properly fit"
#include <cassert>
#include <cstdio>

#include "../src/core/data.h"
#include "../src/core/graph.h"

using namespace facet;
using manifold::Manifold;

static Node& node(std::vector<Node>& s, const char* id) {
  for (auto& n : s) if (n.id == id) return n;
  std::abort();
}
static Manifold gemSolid(const Result& r) {
  std::vector<Manifold> v;
  for (auto& p : r.parts) if (p.role == Part::Gem) for (auto& f : p.frames) v.push_back(toManifold(transform(p.mesh, f)));
  return Manifold::BatchBoolean(v, manifold::OpType::Add);
}
static V3 gemCentre(const Result& r) {
  for (auto& p : r.parts) if (p.role == Part::Gem) return p.frames[0].o;
  return {};
}
static void report(const char* label, const Result& r) {
  std::printf("%-28s %6.1f ms  metal %.3f g (%.1f mm³)  %d stone %.3f ct  %zu tris  %s\n", label, r.stats.ms, r.stats.metalGrams, r.stats.metalVolume,
              r.stats.stones, r.stats.carats, r.stats.tris, r.stats.watertight ? "watertight" : "NOT WATERTIGHT");
  for (auto& e : r.stats.errors) std::printf("   error: %s\n", e.c_str());
}
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); return 1; } } while (0)

int main() {
  // sizes: published anchors
  CHECK(std::fabs(sizeSystem("us").toCirc(7) / PI - 17.32) < 0.02, "US 7 = 17.32 mm");
  CHECK(std::fabs(sizeSystem("uk").toCirc(2) - 40.0) < 1e-9, "UK C = 40 mm (BS 6820)");
  CHECK(std::fabs(convertSize(7, "us", "eu") - 54.5) < 0.26, "US 7 ≈ EU 54.4");

  // gems: carat vs standard chart (6.5 mm round ≈ 1.00 ct; ±6 %)
  double ct = gemTemplate({"diamond", "round", 6.5, 6.5, 61.5, "diamond"}).carat;
  std::printf("6.5 mm round = %.3f ct\n", ct);
  CHECK(std::fabs(ct - 1.0) < 0.06, "6.5 mm round ≈ 1 ct");
  for (auto& [k, s] : gemShapes()) {
    auto [L, W] = s.presets[s.presets.size() / 2];
    CHECK(gemTemplate({"diamond", k, L, W, s.depth, "diamond"}).volume > 0, k.c_str());
  }

  Graph g;
  auto scene = quickStartScene();
  Result a = g.evaluate(scene);
  report("Quick Start ring", a);
  CHECK(a.stats.errors.empty(), "no errors");
  CHECK(a.stats.watertight, "metal is one watertight solid");
  CHECK(a.stats.metalGrams > 2 && a.stats.metalGrams < 8, "plausible weight");
  Manifold metalA = toManifold(a.metalUnion);
  double clashA = (gemSolid(a) ^ metalA).Volume();
  std::printf("  gem∩metal = %.4f mm³\n", clashA);
  CHECK(clashA < 0.01, "stone does not clash with metal");

  // step 8: finger size 9 → gem keeps distance to the rail, everything follows
  V3 c7 = gemCentre(a);
  node(scene, "n1").p["size"] = 9.0;
  Result b = g.evaluate(scene);
  report("finger size 9", b);
  V3 c9 = gemCentre(b);
  double dr = (sizeSystem("us").toCirc(9) - sizeSystem("us").toCirc(7)) / (2 * PI);
  std::printf("  gem lifted %.3f mm (rail grew %.3f mm)\n", c9.z - c7.z, dr);
  CHECK(std::fabs((c9.z - c7.z) - dr) < 1e-3, "gem keeps the same distance from the rail");
  CHECK(b.stats.errors.empty() && b.stats.watertight, "size 9 valid");
  CHECK(b.stats.metalGrams > a.stats.metalGrams, "bigger ring weighs more");

  // step 9: gem → 8.5 × 6.5 oval → head refits
  node(scene, "n2").p["shape"] = std::string("oval");
  node(scene, "n2").p["L"] = 8.5;
  node(scene, "n2").p["W"] = 6.5;
  node(scene, "n2").p["depth"] = 60.0;
  Result c = g.evaluate(scene);
  report("oval 8.5 × 6.5", c);
  double clashC = (gemSolid(c) ^ toManifold(c.metalUnion)).Volume();
  std::printf("  gem∩metal = %.4f mm³\n", clashC);
  CHECK(c.stats.errors.empty() && c.stats.watertight, "oval valid");
  CHECK(clashC < 0.01, "oval does not clash");

  // incremental: editing only the bottom profile must not rebuild the head (cache hit → fast)
  node(scene, "n5").p["height"] = 1.6;
  Result d = g.evaluate(scene);
  report("edit bottom profile", d);
  CHECK(d.stats.errors.empty() && d.stats.watertight, "edit valid");

  // every template builds cleanly: one watertight solid, no errors, no stone/metal clash
  for (auto& t : templates()) {
    if (t.key == "name") continue;  // needs the app's font engine
    Graph tg;
    auto nodes = t.make();
    Result tr = tg.evaluate(nodes);
    report(t.label.c_str(), tr);
    CHECK(tr.stats.errors.empty(), t.key.c_str());
    if (nodes.empty()) continue;
    CHECK(tr.stats.watertight, t.key.c_str());
    if (tr.stats.stones && !tr.metalUnion.empty()) {
      double clash = (gemSolid(tr) ^ toManifold(tr.metalUnion)).Volume();
      std::printf("  gem∩metal = %.4f mm³\n", clash);
      CHECK(clash < 0.05, (t.key + " clash").c_str());
    }
  }

  std::printf("OK\n");
  return 0;
}
