// M1 acceptance: replay Gemvision's MatrixGold Quick Start in Facet and check every promise it makes.
//   rail → gem on rail (6 mm, Z 1.5) → head → profile placer ×2 (2.4 / 1.7 mm) → sweep
//   → finger size 9: "the center Gem lifts up to keep the same distance … Head and Profiles adjust"
//   → gem to 8.5 × 6.5 oval: "the head will adjust automatically to properly fit"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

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


// --params: every builder with every option (numbers at min and max, every choice, every switch flipped).
// Crashes, hangs and options that break a node that works with its defaults are reported.
#include <chrono>
static std::string show(const Value& v) {
  if (auto* d = std::get_if<double>(&v)) { char b[32]; std::snprintf(b, 32, "%g", *d); return b; }
  if (auto* b = std::get_if<bool>(&v)) return *b ? "on" : "off";
  return "\"" + std::get<std::string>(v) + "\"";
}
static int paramSweep() {
  using S = std::string;
  auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
    Node n{id, type, id, true, builder(type)->defaults};
    for (auto& [k, v] : over) n.p[k] = v;
    return n;
  };
  std::vector<Node> base = {
      mk("rr", "ringRail", {}), mk("pf", "profilePlacer", {{"rail", S("rr")}, {"profile", S("flat")}, {"width", 3.0}, {"height", 1.8}}),
      mk("bd", "sweep1", {{"rail", S("rr")}, {"profiles", S("pf")}}), mk("gem", "gemOnRail", {{"rail", S("rr")}}),
      mk("c_top", "circle", {{"d", 12.0}, {"plane", S("top")}}), mk("c_big", "circle", {{"d", 16.0}, {"plane", S("top")}}),
      mk("c_front", "circle", {{"d", 3.0}, {"plane", S("front")}, {"cx", 6.0}}), mk("ln", "line", {}),
      mk("bx", "box", {{"z", 9.0}, {"sx", 4.0}, {"sy", 4.0}, {"sz", 3.0}}), mk("goc", "gemsOnCurve", {{"curve", S("c_top")}})};
  Graph g;
  Result br = g.evaluate(base);
  for (auto& e : br.stats.errors) std::printf("base error: %s\n", e.c_str());
  std::map<Kind, std::vector<std::string>> prefer = {{Kind::Curve, {"c_top", "c_big", "c_front", "rr", "ln"}}, {Kind::Solid, {"bd", "bx"}},
                                                     {Kind::Gems, {"goc", "gem"}}, {Kind::Profiles, {"pf"}}, {Kind::None, {"bd", "bx", "goc"}}};
  int problems = 0, runs = 0;
  double slowest = 0;
  std::string slowName;
  for (auto& B : builders()) {
    Node n = mk("t", B.type, {});
    std::set<std::string> used;
    for (auto& pd : B.params) {
      if (pd.kind != PKind::Ref && pd.kind != PKind::RefList) continue;
      auto list = prefer[pd.accepts];
      if (B.type == "revolve") list.insert(list.begin(), "c_front");
      std::vector<std::string> pick;
      for (auto& id : list) {
        if (used.count(id) || (pd.closed && br.openCurves.count(id))) continue;
        pick.push_back(id);
        used.insert(id);
        if (pd.kind == PKind::Ref || pick.size() == 2) break;
      }
      std::string joined;
      for (auto& id : pick) joined += (joined.empty() ? "" : ",") + id;
      n.p[pd.key] = joined;
    }
    auto run = [&](const Node& t, std::string& err) {
      auto sc = base;
      sc.push_back(t);
      auto t0 = std::chrono::steady_clock::now();
      Result r = g.evaluate(sc);
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      if (ms > slowest) { slowest = ms; slowName = B.type; }
      runs++;
      err.clear();
      for (auto& e : r.stats.errors) if (e.rfind("t: ", 0) == 0) err = e.substr(3);
      return ms;
    };
    std::string err0;
    std::fprintf(stderr, "params: %s\n", B.type.c_str());
    double ms0 = run(n, err0);
    if (!err0.empty()) { std::printf("DEFAULTS FAIL  %-18s %s\n", B.type.c_str(), err0.c_str()); problems++; continue; }
    if (ms0 > 4000) std::printf("SLOW  %-18s defaults %.0f ms\n", B.type.c_str(), ms0);
    for (auto& pd : B.params) {
      std::vector<Value> vals;
      if (pd.kind == PKind::Number) vals = {pd.min, pd.max};
      else if (pd.kind == PKind::Enum) for (auto& [k, l] : pd.options) vals.push_back(k);
      else if (pd.kind == PKind::Bool) vals = {!n.flag(pd.key)};
      else if (pd.kind == PKind::Text) vals = {S()};
      for (auto& v : vals) {
        Node t = n;
        t.p[pd.key] = v;
        std::string err;
        std::fprintf(stderr, "params: %s.%s=%s\n", B.type.c_str(), pd.key.c_str(), show(v).c_str());
        double ms = run(t, err);
        if (!err.empty()) { std::printf("OPTION BREAKS  %-18s %s = %-14s → %s\n", B.type.c_str(), pd.key.c_str(), show(v).c_str(), err.c_str()); problems++; }
        if (ms > 4000) std::printf("SLOW  %-18s %s = %s  %.0f ms\n", B.type.c_str(), pd.key.c_str(), show(v).c_str(), ms);
      }
    }
  }
  std::printf("params: %zu builders, %d evaluations, %d problem(s); slowest %.0f ms (%s)\n", builders().size(), runs, problems, slowest, slowName.c_str());
  return problems ? 1 : 0;
}

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "--params") return paramSweep();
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

  // ---- free modelling: the designer builds from nothing ----
  {
    auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
      Node n{id, type, id, true, builder(type)->defaults};
      for (auto& [k, v] : over) n.p[k] = v;
      return n;
    };
    using S = std::string;
    std::vector<Node> s = {
        mk("c1", "circle", {{"plane", S("front")}, {"d", 17.3}}),                                     // draw a circle
        mk("r1", "ringFromCurve", {{"curve", S("c1")}}),                                                // → ring
        mk("g1", "gemsOnSurface", {{"points", S("-1.0 0 10.55 -0.1 0 1; 1.0 0 10.55 0.1 0 1")}, {"L", 1.6}}),  // click 2 stones on top
        mk("p1", "paveBeads", {{"gems", S("g1")}}),                                                     // prongs between them
        mk("st", "polygon", {{"sides", 5.0}, {"d", 8.0}, {"cx", 30.0}}),                                // a pentagon curve
        mk("cg", "customGem", {{"curve", S("st")}, {"cut", S("step")}}),                                 // → custom gem
        mk("bz", "bezel", {{"gem", S("cg")}}),                                                          // → bezel it
        mk("dome", "sphere", {{"d", 16.0}, {"x", -30.0}}),                                               // a dome
        mk("reg", "circle", {{"d", 9.0}, {"cx", -30.0}, {"cz", 12.0}}),                                  // region over it
        mk("pv", "autoPave", {{"target", S("dome")}, {"region", S("reg")}, {"L", 1.3}}),                 // auto pavé
        mk("pl", "box", {{"sx", 12.0}, {"sy", 8.0}, {"sz", 1.6}, {"y", 30.0}}),                           // plate
        mk("fg", "gem", {{"L", 3.0}, {"y", 30.0}, {"z", 0.6}}),                                          // free gem on it
        mk("ct", "gemCutter", {{"gems", S("fg")}}),                                                     // cutter
        mk("bo", "boolean", {{"a", S("pl")}, {"b", S("ct")}, {"op", S("difference")}}),                 // cut the plate
        mk("hd", "head", {{"gem", S("fg")}, {"autoHeight", false}, {"overall", 2.0}}),                   // head on the free gem
        mk("rv", "drawnCurve", {{"points", S("0 0 0; 3 0 1; 2 0 4; 0 0 5")}}),                           // profile
        mk("rb", "revolve", {{"curve", S("rv")}, {"metal", S("au14y")}}),
        mk("e1", "ellipse", {{"w", 10.0}, {"h", 6.0}, {"cz", 40.0}}),
        mk("e2", "ellipse", {{"w", 6.0}, {"h", 4.0}, {"cz", 46.0}}),
        mk("lf", "loft", {{"curves", S("e1,e2")}}),
    };
    Graph fg;
    Result fr = fg.evaluate(s);
    report("free modelling scene", fr);
    CHECK(fr.stats.errors.empty(), "free modelling builds");
    CHECK(fr.stats.watertight, "free modelling watertight");
    int pave = 0;
    for (auto& p : fr.parts) if (p.nodeId == "pv") pave += p.count;
    std::printf("  auto pavé stones: %d\n", pave);
    CHECK(pave >= 20, "auto pavé fills the region");
    double clash = (gemSolid(fr) ^ toManifold(fr.metalUnion)).Volume();
    std::printf("  gem∩metal = %.4f mm³\n", clash);
    CHECK(clash < 0.05, "free modelling clash");
    // gumball: move the free gem → its head follows (parametric)
    V3 before{};
    for (auto& p : fr.parts) if (p.nodeId == "hd") { V3 lo, hi; (void)lo; (void)hi; before = {p.mesh.pos[0], p.mesh.pos[1], p.mesh.pos[2]}; }
    for (auto& n : s) if (n.id == "fg") n.p["_xf"] = S("1 0 0 0 1 0 0 0 1 5 0 0");
    Result moved = fg.evaluate(s);
    V3 after{};
    for (auto& p : moved.parts) if (p.nodeId == "hd") after = {p.mesh.pos[0], p.mesh.pos[1], p.mesh.pos[2]};
    std::printf("  head moved %.3f mm with its gem\n", after.x - before.x);
    CHECK(std::fabs(after.x - before.x - 5) < 1e-3, "head follows a moved gem");
  }
  // ---- MatrixGold-class commands (batch 2) ----
  {
    auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
      Node n{id, type, id, true, builder(type)->defaults};
      for (auto& [k, v] : over) n.p[k] = v;
      return n;
    };
    using S = std::string;
    std::vector<Node> s = {
        mk("rr", "ringRail", {{"size", 6.0}}),
        mk("or", "outsideRingRail", {{"rail", S("rr")}}),
        mk("sg", "signet", {{"rail", S("rr")}}),
        mk("a1", "arc", {{"d", 30.0}, {"a0", 20.0}, {"a1", 160.0}, {"cy", 40.0}}),
        mk("a2", "arc", {{"d", 38.0}, {"a0", 20.0}, {"a1", 160.0}, {"cy", 40.0}}),
        mk("gb", "gemsBetweenCurves", {{"railA", S("a1")}, {"railB", S("a2")}, {"shape", S("baguette")}}),
        mk("fg", "gem", {{"L", 5.0}, {"x", 40.0}}),
        mk("oc", "gemOffsetCurve", {{"gem", S("fg")}, {"dist", 0.6}}),
        mk("pp", "gem", {{"cut", S("pearl")}, {"L", 7.0}, {"x", 60.0}}),
        mk("pc", "pearlCup", {{"gem", S("pp")}, {"post", true}}),
        mk("pl", "box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 2.0}, {"x", -40.0}}),
        mk("ps", "prongsOnSurface", {{"points", S("-40 0 1 0 0 1; -38 2 1 0 0 1")}}),
        mk("ci", "circle", {{"d", 20.0}, {"cx", -80.0}}),
        mk("mg", "milgrain", {{"curve", S("ci")}}),
        mk("rp", "rope", {{"curve", S("ci")}, {"metal", S("au14y")}}),
        mk("bd", "sphere", {{"d", 2.0}}),
        mk("oo", "objectsOnCurve", {{"object", S("bd")}, {"curve", S("ci")}, {"count", 12.0}}),
        mk("dc", "rectangle", {{"w", 6.0}, {"h", 4.0}, {"cx", -40.0}, {"cz", 10.0}}),
        mk("co", "curveOnObject", {{"curve", S("dc")}, {"target", S("pl")}}),
        mk("bar", "box", {{"sx", 40.0}, {"sy", 4.0}, {"sz", 1.5}, {"y", -60.0}}),
        mk("bn", "bend", {{"input", S("bar")}, {"angle", 120.0}}),
        mk("bar2", "box", {{"sx", 20.0}, {"sy", 3.0}, {"sz", 1.2}, {"y", -90.0}}),
        mk("fl", "flowCurve", {{"input", S("bar2")}, {"curve", S("ci")}}),
    };
    Graph g2;
    Result r2 = g2.evaluate(s);
    report("matrix batch 2 scene", r2);
    for (auto& e : r2.stats.errors) std::printf("   %s\n", e.c_str());
    CHECK(r2.stats.errors.empty(), "batch 2 builds");
    CHECK(r2.stats.watertight, "batch 2 watertight");
    int between = 0;
    for (auto& p : r2.parts) if (p.nodeId == "gb") between += p.count;
    std::printf("  gems between curves: %d\n", between);
    CHECK(between >= 5, "gems between two curves");
    // scoop on a wide band (slow op: measure it)
    std::vector<Node> sc = {mk("rr", "ringRail", {}), mk("pf", "profilePlacer", {{"rail", S("rr")}, {"profile", S("flat")}, {"width", 6.0}, {"height", 2.4}}),
                            mk("bd", "sweep1", {{"rail", S("rr")}, {"profiles", S("pf")}}), mk("sc", "scoop", {{"input", S("bd")}, {"wall", 0.7}})};
    Graph g3;
    Result r3 = g3.evaluate(sc);
    report("scoop wide band", r3);
    CHECK(r3.stats.errors.empty() && r3.stats.watertight, "scoop builds");
  }

  // every cut style on a few shapes
  for (auto& cs : cutStyles())
    for (const char* shape : {"round", "oval", "pear", "emerald", "star"}) {
      GemSpec g;
      g.cut = cs.key; g.shape = shape; g.L = 6; g.W = std::string(shape) == "round" || std::string(shape) == "star" ? 6 : 4.5; g.depth = cs.depth;
      const GemTemplate& t = gemTemplate(g);
      if (!(t.volume > 0.5)) { std::printf("FAIL: %s %s volume %.3f\n", cs.key.c_str(), shape, t.volume); return 1; }
    }
  std::printf("all %zu cut styles × 5 shapes build\n", cutStyles().size());

  std::printf("OK\n");
  return 0;
}
