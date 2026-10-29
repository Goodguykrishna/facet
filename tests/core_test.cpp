// M1 acceptance: replay Gemvision's MatrixGold Quick Start in Facet and check every promise it makes.
//   rail → gem on rail (6 mm, Z 1.5) → head → profile placer ×2 (2.4 / 1.7 mm) → sweep
//   → finger size 9: "the center Gem lifts up to keep the same distance … Head and Profiles adjust"
//   → gem to 8.5 × 6.5 oval: "the head will adjust automatically to properly fit"
#include <cassert>
#include <clocale>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <functional>
#include <numeric>
#include <set>
#include <string>

#include "../src/core/analysis.h"
#include "../src/core/builder_util.h"
#include "../src/core/data.h"
#include "../src/core/exchange.h"
#include "../src/core/graph.h"
#include "miniz.h"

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

  // ---- trust: nothing is called a solid that isn't one; untrusted designs can't run away ----
  {
    auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
      Node n{id, type, id, true, builder(type)->defaults};
      for (auto& [k, v] : over) n.p[k] = v;
      return n;
    };
    using S = std::string;
    Graph eg;
    Result er = eg.evaluate({});
    CHECK(!er.stats.hasMetal && !er.stats.watertight, "an empty design is not a watertight solid");
    Result gemOnly = eg.evaluate({mk("g", "gem", {})});
    CHECK(gemOnly.stats.stones == 1 && !gemOnly.stats.watertight, "stones without metal are not a watertight solid");

    // sanitize: a no-op on everything the app makes itself
    auto untouched = [](std::vector<Node> ns) { for (auto& n : ns) if (sanitize(n)) return false; return true; };
    CHECK(untouched(quickStartScene()), "sanitize leaves the Quick Start alone");
    for (auto& t : templates()) if (t.key != "name") CHECK(untouched(t.make()), ("sanitize leaves template " + t.key + " alone").c_str());
    for (auto& B : builders()) CHECK(untouched({mk("t", B.type, {})}), ("sanitize leaves defaults of " + B.type + " alone").c_str());

    // ... and bounds what a hostile file could ask for
    Node h = mk("h", "gemsOnCurve", {{"curve", S("c")}, {"method", S("count")}, {"count", 1e12}, {"lineRows", 1e9}, {"rows", 1e9}, {"L", std::nan("")},
                                     {"gap", S("wide")}, {"autoSeat", 3.0}, {"_s", 1e9}, {"cx", 1e300}});
    CHECK(sanitize(h) >= 7, "sanitize reports what it changed");
    CHECK(h.num("count") == 2000 && h.num("lineRows") == 12 && h.num("rows") == 32, "stone counts clamped to the UI's range");
    CHECK(h.num("L") == std::get<double>(builder("gemsOnCurve")->defaults.at("L")), "NaN size back to default");
    CHECK(std::holds_alternative<double>(h.p["gap"]) && std::holds_alternative<bool>(h.p["autoSeat"]), "wrong types back to defaults");
    CHECK(h.num("_s") == 1000 && h.num("cx") == 1e5, "scale and coordinates bounded");

    // a long history listed newest-first (as a hostile or hand-edited file might) builds without deep recursion
    std::vector<Node> chain = {mk("s0", "box", {})};
    for (int i = 1; i <= 5000; i++) chain.push_back(mk("s" + std::to_string(i), "transform", {{"input", "s" + std::to_string(i - 1)}, {"x", 0.001}}));
    std::reverse(chain.begin(), chain.end());
    Graph cg;
    Result cr = cg.evaluate(chain);
    report("5000-step history, reversed", cr);
    CHECK(cr.stats.errors.empty() && cr.stats.watertight, "deep history in any order builds");

    // damaged imported-mesh data is refused before anything indexes with it
    Graph mg;
    Result mr = mg.evaluate({mk("m", "importedMesh", {{"data", S("0 0 0 1 0 0 0 1 0|0 1 99")}}), mk("m2", "importedMesh", {{"data", S("0 0 0 1 0|0 1 2")}})});
    CHECK(mr.stats.errors.size() == 2 && mr.stats.errors[0].find("damaged") != std::string::npos, "damaged mesh data refused");

    // every builder declares each parameter key once (a shared key made two settings move together)
    for (auto& B : builders()) {
      std::set<std::string> keys;
      for (auto& pd : B.params) CHECK(keys.insert(pd.key).second, ("duplicate parameter key " + pd.key + " in " + B.type).c_str());
    }

    // Gems on Curve files from before "lineRows": same stone rows, facet rows kept only where they applied
    for (bool detail : {false, true}) {
      Node old{"g", "gemsOnCurve", "g", true, builder("gemsOnCurve")->defaults};
      old.p.erase("lineRows");
      old.p["rows"] = 3.0;
      old.p["detail"] = detail;
      upgrade(old, {"curve", "rows", "detail"});
      CHECK(old.num("lineRows") == 3 && old.num("rows") == (detail ? 3 : 0), "old Gems on Curve rows migrated");
      Node again = old;
      upgrade(again, {"curve", "rows", "detail", "lineRows"});
      CHECK(again.p == old.p, "a migrated node is left alone the next time");
    }
    {
      Graph rg;
      auto line = [&](double lineRows, double facetRows) {
        return rg.evaluate({mk("c", "circle", {{"d", 20.0}}),
                            mk("g", "gemsOnCurve", {{"curve", S("c")}, {"lineRows", lineRows}, {"detail", true}, {"rows", facetRows}, {"cut", S("brilliant")}})});
      };
      Result a = line(1, 12), b = line(3, 12);
      CHECK(b.stats.stones == 3 * a.stats.stones && std::fabs(b.stats.carats - 3 * a.stats.carats) < 1e-6, "stone rows no longer change the stones' facets");
    }

    // data embedded in a project obeys the same limits as the importer, refused before it is parsed
    {
      std::string big = "0 0 0 1 0 0 0 1 0|";
      big.reserve(big.size() + 6 * kMaxMeshTris + 8);
      for (size_t i = 0; i < 3 * kMaxMeshTris + 3; i++) big += "0 ";
      Graph bg;
      auto t0 = std::chrono::steady_clock::now();
      Result br = bg.evaluate({mk("m", "importedMesh", {{"data", big}})});
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      std::printf("over-limit embedded mesh refused in %.0f ms\n", ms);
      CHECK(!br.stats.errors.empty() && br.stats.errors[0].find("million triangles") != std::string::npos, "embedded mesh over the triangle limit refused");
      std::string pts;
      for (size_t i = 0; i <= kMaxPoints; i++) pts += "0 0 0 0 0 1;";
      Result pr2 = bg.evaluate({mk("bx", "box", {}), mk("gs", "gemsOnSurface", {{"points", pts}}), mk("ps", "prongsOnSurface", {{"points", pts}}), mk("dc", "drawnCurve", {{"points", pts}})});
      int overLimit = 0;
      for (auto& e : pr2.stats.errors) overLimit += e.find("more than " + std::to_string(kMaxPoints)) != std::string::npos;
      CHECK(overLimit == 3, "point lists over the limit refused (stones, prongs, curve)");
      setTextOutlines([](const std::string&, const std::string&, double, bool, double) { return std::vector<std::vector<V2>>{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}}; });
      Result tr2 = bg.evaluate({mk("tx", "text", {{"text", std::string(kMaxTextChars + 1, 'a')}})});
      CHECK(!tr2.stats.errors.empty() && tr2.stats.errors[0].find("longer than") != std::string::npos, "text over the limit refused");
      setTextOutlines({});
    }

    // auto pavé over a huge region refuses instead of looping for hours
    Graph pg;
    Result pr = pg.evaluate({mk("dome", "sphere", {{"d", 16.0}}), mk("reg", "circle", {{"d", 1e5}, {"cz", 12.0}}),
                             mk("pv", "autoPave", {{"target", S("dome")}, {"region", S("reg")}, {"L", 0.5}, {"W", 0.5}})});
    CHECK(!pr.stats.errors.empty() && pr.stats.errors[0].find("too large") != std::string::npos, "huge pavé region refused");
  }

  // ---- clash check: catches overlaps, stays fast on dense pavé ----
  {
    auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
      Node n{id, type, id, true, builder(type)->defaults};
      for (auto& [k, v] : over) n.p[k] = v;
      return n;
    };
    using S = std::string;
    Graph g1;
    ClashReport ok = findClashes(g1.evaluate(quickStartScene()));
    CHECK(ok.stones == 1 && ok.metal.empty() && ok.gems.empty(), "Quick Start has no clashes");
    Graph g2;
    ClashReport bad = findClashes(g2.evaluate({mk("a", "gem", {}), mk("b", "gem", {{"x", 1.0}}), mk("far", "gem", {{"x", 80.0}}),
                                               mk("blk", "box", {{"x", 40.0}, {"sx", 3.0}, {"sy", 3.0}, {"sz", 3.0}}), mk("free", "gem", {{"x", 40.0}, {"autoSeat", false}})}));
    std::printf("clash: %zu metal, %zu stone pairs\n", bad.metal.size(), bad.gems.size());
    CHECK(bad.gems.size() == 1 && bad.gems[0].a != "far" && bad.gems[0].b != "far", "overlapping stones found, separate ones not");
    CHECK(bad.metal.size() == 1 && bad.metal[0].a == "free", "only the unseated stone cuts metal");
    // dense pavé: 600 stones touching along a band
    Graph g3;
    Result dense = g3.evaluate({mk("c", "circle", {{"d", 60.0}}), mk("row", "gemsOnCurve", {{"curve", S("c")}, {"L", 1.0}, {"W", 1.0}, {"gap", 0.0}, {"lineRows", 2.0}, {"rowGap", 0.0}})});
    auto t0 = std::chrono::steady_clock::now();
    ClashReport dr = findClashes(dense);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("clash check: %d stones in %.0f ms (%zu touching pairs)\n", dr.stones, ms, dr.gems.size());
    CHECK(dr.stones > 300, "dense row built");
    CHECK(ms < 20000, "dense clash check finishes");
  }

  // ---- production checks: walls measured on shapes of known thickness, each rule violated once ----
  {
    auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
      Node n{id, type, id, true, builder(type)->defaults};
      for (auto& [k, v] : over) n.p[k] = v;
      return n;
    };
    using S = std::string;
    auto metalOf = [&](std::vector<Node> s) { Graph g; return g.evaluate(s); };
    Result plate = metalOf({mk("p", "box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 0.5}})});
    WallReport wp = wallThickness(plate.metalUnion, 0.6);
    std::printf("wall: 0.5 mm plate reads %.3f mm, %.0f of %.0f mm² below 0.6 mm, %zu spot(s)\n", wp.min, wp.thinArea, wp.area, wp.thin.size());
    CHECK(std::fabs(wp.min - 0.5) < 0.01 && std::fabs(wp.thinArea - 200) < 15 && !wp.thin.empty(), "0.5 mm plate measured 0.5 mm over its faces");
    Result block = metalOf({mk("b", "box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 2.0}})});
    WallReport wb = wallThickness(block.metalUnion, 0.6);
    CHECK(std::fabs(wb.min - 2.0) < 0.01 && wb.thin.empty(), "2 mm block passes a 0.6 mm limit");
    Result ball = metalOf({mk("s", "sphere", {{"d", 4.0}})});
    WallReport ws = wallThickness(ball.metalUnion, 0.6);
    std::printf("wall: 4 mm sphere reads %.3f mm\n", ws.min);
    CHECK(ws.min > 3.9 && ws.min < 4.01, "4 mm sphere measures its diameter");

    auto checkNamed = [](const ProductionReport& r, const std::string& name) -> const Check* {
      for (auto& c : r.checks) if (c.name == name) return &c;
      return nullptr;
    };
    ProductionRules rules;
    // the Quick Start ring passes what it should
    Graph qg;
    auto qs = quickStartScene();
    Result q = qg.evaluate(qs);
    auto t0 = std::chrono::steady_clock::now();
    ProductionReport qr = productionCheck(q, qs, rules);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("production check, Quick Start ring (%.0f ms):\n", ms);
    for (auto& c : qr.checks) std::printf("  %s %-22s %s\n", c.level == Check::Pass ? "pass" : c.level == Check::Warn ? "WARN" : "FAIL", c.name.c_str(), c.detail.c_str());
    for (const char* must : {"Closed solid", "Steps", "Stones into metal", "Stones held", "Separate pieces"})
      CHECK(checkNamed(qr, must) && checkNamed(qr, must)->level == Check::Pass, (std::string("Quick Start passes: ") + must).c_str());
    CHECK(!qr.notChecked.empty(), "the report lists what Facet cannot verify");

    // each rule broken once
    Result bad = metalOf({mk("pl", "box", {{"sx", 12.0}, {"sy", 12.0}, {"sz", 0.4}}), mk("far", "box", {{"x", 40.0}}),
                          mk("float", "gem", {{"z", 8.0}}),
                          mk("g1", "gem", {{"x", -20.0}, {"L", 3.0}, {"W", 3.0}}), mk("g2", "gem", {{"x", -16.95}, {"L", 3.0}, {"W", 3.0}}),
                          mk("pp", "prongPlacer", {{"gems", S("g1")}, {"dia", 0.5}})});
    std::vector<Node> badNodes = {mk("pp", "prongPlacer", {{"gems", S("g1")}, {"dia", 0.5}})};
    ProductionReport br = productionCheck(bad, badNodes, rules);
    for (auto& c : br.checks) std::printf("  %s %-22s %s\n", c.level == Check::Pass ? "pass" : c.level == Check::Warn ? "WARN" : "FAIL", c.name.c_str(), c.detail.c_str());
    CHECK(checkNamed(br, "Wall thickness")->level == Check::Fail && !checkNamed(br, "Wall thickness")->where.empty(), "0.4 mm plate fails the wall check, with places");
    CHECK(checkNamed(br, "Prongs and beads")->level == Check::Fail, "0.5 mm prongs fail");
    CHECK(checkNamed(br, "Stones held")->level == Check::Fail, "a stone 8 mm above the metal is not held");
    CHECK(checkNamed(br, "Space between stones")->level == Check::Warn, "stones 0.05 mm apart are flagged");
    CHECK(checkNamed(br, "Separate pieces")->level == Check::Warn, "two unconnected pieces are flagged");
    CHECK(br.fails() >= 3, "the failures are counted");

    // a thin wall is two nearly parallel surfaces; where surfaces meet at an angle, metal is thin only along the edge
    Result ridge = metalOf({mk("tri", "polygon", {{"sides", 3.0}, {"d", 8.0}}), mk("x", "extrude", {{"curve", S("tri")}, {"height", 6.0}})});
    ProductionReport rr = productionCheck(ridge, {}, rules);
    CHECK(checkNamed(rr, "Wall thickness")->level == Check::Pass && checkNamed(rr, "Thin edges and tips")->level == Check::Warn,
          "a 60° prism's corners are edges to review, not thin walls");
    Result fin = metalOf({mk("base", "box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 3.0}}), mk("fin", "box", {{"sx", 8.0}, {"sy", 0.4}, {"sz", 1.2}, {"z", 2.0}})});
    const ProductionReport fr = productionCheck(fin, {}, rules);
    CHECK(checkNamed(fr, "Wall thickness")->level == Check::Fail, "a 0.4 mm fin 1.1 mm tall on a thick base is a thin wall");
    // seat holes in bars of every width leave a full wall beside them or cut cleanly through: never a sliver
    for (double w : {6.0, 3.4, 2.4, 1.9}) {
      Result sb = metalOf({mk("bar", "box", {{"sx", 20.0}, {"sy", w}, {"sz", 3.0}}), mk("g", "gem", {{"L", 6.0}, {"W", 6.0}, {"z", 1.8}})});
      const ProductionReport sr = productionCheck(sb, {}, rules);
      const Check* wc = checkNamed(sr, "Wall thickness");
      std::printf("seat in a %.1f mm bar: %s\n", w, wc->detail.c_str());
      CHECK(wc->level == Check::Pass, ("a 6 mm stone seated in a " + std::to_string(w).substr(0, 3) + " mm bar leaves no thin wall").c_str());
    }

    // a stone whose culet sits where two solids overlap still gets its seat (inside both is still inside)
    {
      Result two = metalOf({mk("a", "box", {{"sx", 20.0}, {"sy", 8.0}, {"sz", 3.0}}), mk("b", "box", {{"sx", 4.0}, {"sy", 4.0}, {"sz", 3.0}, {"z", 1.0}}),
                            mk("g", "gem", {{"L", 6.0}, {"W", 6.0}, {"z", 3.2}})});
      CHECK(findClashes(two).metal.empty(), "a culet inside two overlapping solids is seated: no stone in metal");
    }

    // every template passes under the default cast-gold limits (Halo: micro-pavé rules wait on a jeweller's decision;
    // Name needs the app's font outlines; Blank is empty)
    for (auto& t : templates()) {
      if (t.key == "halo" || t.key == "name" || t.key == "blank") continue;
      Graph tg;
      auto tn = t.make();
      const ProductionReport pr = productionCheck(tg.evaluate(tn), tn, rules);
      std::string why;
      for (auto& c : pr.checks) if (c.level == Check::Fail) why += " " + c.name + ": " + c.detail + ";";
      CHECK(pr.fails() == 0, ("template " + t.key + " passes the production check" + why).c_str());
      if (t.key != "necklace") CHECK(checkNamed(pr, "Separate pieces")->level == Check::Pass, ("template " + t.key + " is one piece").c_str());
    }

    // tapered baguettes (MatrixGold 4.0): one stone, and a row between converging curves, each cut to its gap
    {
      GemSpec tb;
      tb.shape = "taperedBaguette"; tb.cut = resolveCut("diamond", tb.shape); tb.L = 5; tb.W = 2.5; tb.taper = 0.6;
      const GemTemplate& tt = gemTemplate(tb);
      double xTop = 0, xBot = 0;
      for (auto& q : tt.outline) { if (q.y > 2.4) xTop = std::max(xTop, std::fabs(q.x)); if (q.y < -2.4) xBot = std::max(xBot, std::fabs(q.x)); }
      std::printf("  tapered baguette 5 × 2.5 (0.6): %.3f ct, ends %.2f / %.2f mm\n", tt.carat, 2 * xTop, 2 * xBot);
      CHECK(tt.carat > 0.05 && std::fabs(2 * xTop - 2.5) < 0.05 && std::fabs(2 * xBot - 1.5) < 0.05, "a tapered baguette is a step-cut trapezoid with the asked ends");
      auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node n{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) n.p[k] = v;
        return n;
      };
      std::vector<Node> row{mk("a", "drawnCurve", {{"points", std::string("0 0 0; 20 0 0")}, {"style", std::string("poly")}}),
                            mk("b", "drawnCurve", {{"points", std::string("0 6 0; 20 3 0")}, {"style", std::string("poly")}}),
                            mk("g", "gemsBetweenCurves", {{"railA", std::string("a")}, {"railB", std::string("b")}, {"shape", std::string("taperedBaguette")}, {"along", 0.5}})};
      Graph rg;
      Result rr = rg.evaluate(row);
      int count = 0;
      for (auto& p : rr.parts) if (p.role == Part::Gem) count += int(p.frames.size());
      std::printf("  tapered baguettes between converging lines: %d stones\n", count);
      CHECK(count >= 4 && rr.stats.errors.empty(), "tapered baguettes fill the gap between two converging curves");
    }

    // Scanned Gem Converter: a "scan" (a real gem's mesh, tilted and moved) comes back as the same stone
    {
      GemSpec real;
      real.shape = "oval"; real.cut = resolveCut("diamond", "oval"); real.L = 8; real.W = 6; real.depth = 60;
      const GemTemplate& rt = gemTemplate(real);
      const double a = 0.6, b = 0.35;  // tilt it so the axes have to be found
      std::string data;
      for (size_t i = 0; i + 2 < rt.mesh.pos.size(); i += 3) {
        double px = rt.mesh.pos[i], py = rt.mesh.pos[i + 1], pz = rt.mesh.pos[i + 2];
        double y1 = py * std::cos(a) - pz * std::sin(a), z1 = py * std::sin(a) + pz * std::cos(a);
        double x2 = px * std::cos(b) + z1 * std::sin(b), z2 = -px * std::sin(b) + z1 * std::cos(b);
        data += numText(x2 + 10, 7) + " " + numText(y1 - 4, 7) + " " + numText(z2 + 2, 7) + " ";
      }
      data += "|";
      for (auto t : rt.mesh.tri) data += std::to_string(t) + " ";
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      std::vector<Node> scan{mkN("m", "importedMesh", {{"data", data}}), mkN("g", "gemFromScan", {{"mesh", std::string("m")}})};
      Graph sg;
      Result sr = sg.evaluate(scan);
      const Part* gp = nullptr;
      for (auto& p : sr.parts) if (p.role == Part::Gem) gp = &p;
      double L = 0, W = 0, D = 0, cz = 0;
      if (gp) {
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, z0 = 1e9, z1 = -1e9;
        for (size_t i = 0; i + 2 < gp->mesh.pos.size(); i += 3) { x0 = std::min<double>(x0, gp->mesh.pos[i]); x1 = std::max<double>(x1, gp->mesh.pos[i]); y0 = std::min<double>(y0, gp->mesh.pos[i + 1]); y1 = std::max<double>(y1, gp->mesh.pos[i + 1]); z0 = std::min<double>(z0, gp->mesh.pos[i + 2]); z1 = std::max<double>(z1, gp->mesh.pos[i + 2]); }
        L = std::max(x1 - x0, y1 - y0); W = std::min(x1 - x0, y1 - y0); D = z1 - z0;
        cz = gp->frames.empty() ? 0 : dot(gp->frames[0].z, norm(V3{std::cos(a) * std::sin(b), -std::sin(a), std::cos(a) * std::cos(b)}));
      }
      std::printf("  scanned oval 8 × 6 × 3.6: came back %.2f × %.2f × %.2f mm, %.3f ct (real %.3f ct), table axis · true axis %.3f\n", L, W, D, gp ? gp->weight : 0, rt.carat, cz);
      CHECK(gp && std::fabs(L - 8) < 0.15 && std::fabs(W - 6) < 0.15 && std::fabs(D - 3.6) < 0.3, "Scanned Gem: the converted stone has the scan's size and depth");
      CHECK(cz > 0.999, "Scanned Gem: the table faces the way the scan's table did");
    }

    // Gem Springs: crowded stones on a plane push apart to the spacing, staying on it
    {
      std::vector<V3> pts, nrm;
      for (int i = 0; i < 12; i++) { pts.push_back({std::cos(i * 0.9) * 0.6, std::sin(i * 1.3) * 0.6, 0}); nrm.push_back({0, 0, 1}); }
      const int left = facet::bu::springApart(pts, nrm, 1.5 + 0.15, 200);
      double closest = 1e9, maxZ = 0;
      for (size_t i = 0; i < pts.size(); i++) { maxZ = std::max(maxZ, std::fabs(pts[i].z)); for (size_t j = i + 1; j < pts.size(); j++) closest = std::min(closest, len(pts[i] - pts[j])); }
      std::printf("  gem springs: 12 stones of 1.5 mm, closest centres %.3f mm, %d pair(s) left, off the surface %.4f mm\n", closest, left, maxZ);
      CHECK(left == 0 && closest >= 1.65 - 1e-3 && maxZ < 1e-9, "Gem Springs spaces crowded stones to 1.5 + 0.15 mm and keeps them on the surface");
    }

    // Shank styles: plain, cathedral, split, bypass: each one solid piece, cathedral heavier than plain
    {
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      std::map<std::string, double> vol;
      for (std::string style : {"plain", "cathedral", "split", "bypass"}) {
        std::vector<Node> ns{mkN("r", "ringRail", {}), mkN("s", "shank", {{"rail", std::string("r")}, {"style", style}})};
        Graph sg;
        Result sr = sg.evaluate(ns);
        const ProductionReport pr = productionCheck(sr, ns, rules);
        const Check* sep = checkNamed(pr, "Separate pieces");
        vol[style] = sr.stats.metalVolume;
        std::printf("  shank %-10s %.1f mm³, %s, %s\n", style.c_str(), sr.stats.metalVolume, sr.stats.watertight ? "watertight" : "NOT watertight", sep ? sep->detail.c_str() : "?");
        CHECK(sr.stats.errors.empty() && sr.stats.watertight && sep && sep->level == Check::Pass, ("shank style " + style + " is one watertight piece").c_str());
      }
      CHECK(vol["cathedral"] > vol["plain"] * 1.05, "cathedral shoulders add metal");
    }

    // Profile Cap: a sweep on an open curve can end in domes instead of flat cuts
    {
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      double vol[2], reach[2];
      for (int cap = 0; cap < 2; cap++) {
        std::vector<Node> ns{mkN("c", "drawnCurve", {{"points", std::string("0 0 0; 10 0 0; 20 3 0")}}), mkN("p", "profilePlacer", {{"rail", std::string("c")}, {"width", 2.0}, {"height", 2.0}}),
                             mkN("s", "sweep1", {{"rail", std::string("c")}, {"profiles", std::string("p")}, {"cap", cap == 1}})};
        Graph cg;
        Result cr = cg.evaluate(ns);
        vol[cap] = cr.stats.metalVolume;
        reach[cap] = 0;
        for (size_t i = 0; i < cr.metalUnion.pos.size(); i += 3) reach[cap] = std::min<double>(reach[cap], cr.metalUnion.pos[i]);
        CHECK(cr.stats.watertight && cr.stats.errors.empty(), "an open sweep (capped or not) is a watertight solid");
      }
      std::printf("  profile cap: %.1f → %.1f mm³, start end reaches x = %.2f → %.2f\n", vol[0], vol[1], reach[0], reach[1]);
      CHECK(vol[1] > vol[0] && reach[1] < reach[0] - 0.5, "Round the ends adds a dome past each end");
    }

    // Gallery Rail and Under Bezel: metal around the pavilion that never cuts into the stone
    {
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      for (std::string kind : {"galleryRail", "underBezel"}) {
        std::vector<Node> ns{mkN("g", "gem", {{"L", 6.5}, {"W", 6.5}, {"autoSeat", false}}), mkN("m", kind, {{"gem", std::string("g")}, {"rails", 2.0}})};
        Graph kg;
        Result kr = kg.evaluate(ns);
        const auto cl = findClashes(kr);
        std::printf("  %s: %.1f mm³ metal, %zu clash(es)\n", kind.c_str(), kr.stats.metalVolume, cl.metal.size());
        CHECK(kr.stats.errors.empty() && kr.stats.metalVolume > 1 && cl.metal.empty(), (kind + " wraps the pavilion without cutting into the stone").c_str());
      }
    }

    // Bangle Rail and Matching Band: a band beside the halo ring dips under its head and never touches it
    {
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      {
        std::vector<Node> ns{mkN("b", "bangleRail", {}), mkN("s", "shank", {{"rail", std::string("b")}, {"topW", 6.0}, {"botW", 6.0}, {"topH", 2.5}, {"botH", 2.5}})};
        Graph bg;
        Result br = bg.evaluate(ns);
        std::printf("  bangle M: %.2f g in 18K yellow\n", br.stats.metalGrams);
        CHECK(br.stats.watertight && br.stats.metalGrams > 10, "a bangle builds on the Bangle Rail");
      }
      for (auto& t : templates()) {
        if (t.key != "halo") continue;
        auto ns = t.make();
        std::string parts;
        for (auto& nn : ns) if (nn.type == "sweep1" || nn.type == "head" || nn.type == "halo") parts += (parts.empty() ? "" : ",") + nn.id;
        std::vector<Node> plain = ns, matched = ns;
        plain.push_back(mkN("mb", "matchingBand", {{"rail", std::string("n1")}, {"target", std::string("n6")}}));
        matched.push_back(mkN("mb", "matchingBand", {{"rail", std::string("n1")}, {"target", parts}}));
        Graph g1, g2;
        Result r1 = g1.evaluate(plain), r2 = g2.evaluate(matched);
        double v1 = 0, v2 = 0;
        for (auto& p : r1.parts) if (p.nodeId == "mb") v1 = p.volume;
        for (auto& p : r2.parts) if (p.nodeId == "mb") v2 = p.volume;
        for (auto& e : r2.stats.errors) std::printf("  matching band error: %s\n", e.c_str());
        // the band must not touch the ring: union volume = ring + band
        Graph g3;
        Result ringOnly = g3.evaluate(ns);
        std::printf("  matching band beside the halo ring: %.1f mm³ (plain beside the shank %.1f), ring %.1f + band %.1f vs together %.1f\n", v2, v1,
                    ringOnly.stats.metalVolume, v2, r2.stats.metalVolume);
        CHECK(v2 > 1 && v2 < v1 - 0.5, "the matching band is cut around the head");
        CHECK(std::fabs(r2.stats.metalVolume - (ringOnly.stats.metalVolume + v2)) < 0.5, "…and never overlaps the ring");
      }
    }

    // Pavé cutters: scallop, micro-prong, azure, honeycomb remove metal around a row and leave the band in one piece
    {
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      for (std::string style : {"scallop", "microprong", "azure", "honeycomb"}) {
        std::vector<Node> ns{mkN("r", "ringRail", {}), mkN("p", "profilePlacer", {{"rail", std::string("r")}, {"profile", std::string("flat")}, {"width", 3.0}, {"height", 2.2}}),
                             mkN("s", "sweep1", {{"rail", std::string("r")}, {"profiles", std::string("p")}}),
                             mkN("g", "gemsOnCurve", {{"curve", std::string("r")}, {"L", 1.8}, {"W", 1.8}, {"orient", std::string("out")}, {"place", std::string("girdle")}, {"offset", 2.3}, {"gap", 0.2}, {"autoSeat", false}}),
                             mkN("c", "paveCutter", {{"gems", std::string("g")}, {"style", style}}),
                             mkN("b", "boolean", {{"a", std::string("s")}, {"b", std::string("c")}, {"op", std::string("difference")}})};
        Graph cg;
        Result cr = cg.evaluate(ns);
        double band = 0, cutBand = 0;
        Graph g0;
        std::vector<Node> plain(ns.begin(), ns.begin() + 4);
        band = g0.evaluate(plain).stats.metalVolume;
        cutBand = cr.stats.metalVolume;
        const ProductionReport pr = productionCheck(cr, ns, rules);
        const Check* sep = checkNamed(pr, "Separate pieces");
        std::printf("  %-10s cutter: band %.1f → %.1f mm³, %s\n", style.c_str(), band, cutBand, sep ? sep->detail.c_str() : "?");
        CHECK(cr.stats.errors.empty() && cutBand < band - 1 && cr.stats.watertight && sep && sep->level == Check::Pass, (style + " cutter cuts the band and leaves it one piece").c_str());
      }
    }

    // Mesh Repair: a cube broken like a bad export (loose triangles, some flipped, a duplicate, a hole) comes back solid
    {
      Mesh cube = fromManifold(manifold::Manifold::Cube({10, 10, 10}, true));
      Mesh broken;
      for (size_t t = 0; t + 2 < cube.tri.size(); t += 3) {
        if (t / 3 == 5) continue;  // a hole
        uint32_t base = uint32_t(broken.pos.size() / 3);
        for (int k = 0; k < 3; k++) { uint32_t v = cube.tri[t + k]; broken.pos.insert(broken.pos.end(), {cube.pos[v * 3], cube.pos[v * 3 + 1], cube.pos[v * 3 + 2]}); }
        if ((t / 3) % 3 == 1) broken.tri.insert(broken.tri.end(), {base, base + 2, base + 1});  // flipped
        else broken.tri.insert(broken.tri.end(), {base, base + 1, base + 2});
        if (t / 3 == 2) broken.tri.insert(broken.tri.end(), {base, base + 1, base + 2});  // duplicate
      }
      std::string report;
      Mesh fixed = repairMesh(broken, report);
      manifold::Manifold mf = toManifold(fixed);
      std::printf("  mesh repair: %s → %s, %.1f mm³\n", report.c_str(), mf.Status() == manifold::Manifold::Error::NoError ? "solid" : "NOT solid", volume(fixed));
      CHECK(mf.Status() == manifold::Manifold::Error::NoError && std::fabs(volume(fixed) - 1000) < 1, "Mesh Repair closes and orients a broken cube (1000 mm³)");
    }

    // Curve tools: Fillet Corners, Blend, Curve from 2 Views, Project, Change Seam, Rebuild, Flip
    {
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      using S = std::string;
      std::vector<Node> ns{mkN("sq", "rectangle", {{"w", 10.0}, {"h", 10.0}, {"r", 0.0}}), mkN("f", "filletCorners", {{"curve", S("sq")}, {"radius", 1.0}}),
                           mkN("a", "drawnCurve", {{"points", S("0 20 0; 10 20 0")}, {"style", S("poly")}}), mkN("b", "drawnCurve", {{"points", S("20 25 0; 30 25 0")}, {"style", S("poly")}}),
                           mkN("bl", "blendCurves", {{"a", S("a")}, {"b", S("b")}}),
                           mkN("top", "drawnCurve", {{"points", S("0 40 0; 10 40 0")}, {"style", S("poly")}}), mkN("front", "drawnCurve", {{"points", S("0 0 0; 10 0 10")}, {"style", S("poly")}}),
                           mkN("c2", "curveFrom2Views", {{"top", S("top")}, {"front", S("front")}}),
                           mkN("box", "box", {{"sx", 20.0}, {"sy", 20.0}, {"sz", 4.0}, {"z", 50.0}, {"x", 50.0}, {"y", 50.0}}),
                           mkN("ln", "drawnCurve", {{"points", S("45 50 70; 55 50 70")}, {"style", S("poly")}}), mkN("pr", "projectCurve", {{"curve", S("ln")}, {"target", S("box")}}),
                           mkN("seam", "changeSeam", {{"curve", S("sq")}, {"at", 0.5}}), mkN("rb", "rebuildCurve", {{"curve", S("a")}, {"count", 10.0}}), mkN("fl", "flipCurve", {{"curve", S("a")}})};
      Graph cg;
      Result cr = cg.evaluate(ns);
      for (auto& e : cr.stats.errors) std::printf("  curve tool error: %s\n", e.c_str());
      auto L = [&](const char* id) { auto it = cr.curveLength.find(id); return it == cr.curveLength.end() ? -1.0 : it->second; };
      std::printf("  fillet: %.3f mm (exact %.3f) · blend %.2f · 2-views %.2f (exact %.2f) · project %.2f · seam %.2f · rebuild %.2f · flip %.2f\n", L("f"), 32 + 2 * PI,
                  L("bl"), L("c2"), std::sqrt(200.0), L("pr"), L("seam"), L("rb"), L("fl"));
      CHECK(cr.stats.errors.empty(), "every curve tool builds");
      CHECK(std::fabs(L("f") - (32 + 2 * PI)) < 0.05, "Fillet Corners rounds a 10 mm square at r 1: 32 + 2π mm");
      CHECK(L("bl") > 10.5 && L("bl") < 16, "Blend Curves joins the ends smoothly");
      CHECK(std::fabs(L("c2") - std::sqrt(200.0)) < 0.05, "Curve from 2 Views: a flat line and a 45° line make a 3D diagonal");
      CHECK(std::fabs(L("pr") - 10) < 0.05, "Project drops a line onto the metal at the same length");
      CHECK(std::fabs(L("seam") - 40) < 0.05 && std::fabs(L("fl") - 10) < 1e-6, "Change Seam and Flip keep the length");
    }

    // Shear (volume kept), Mirror Cutter (both halves equal), Cut to Ring Rail (nothing left in the finger hole), Object on Surface
    {
      auto mkN = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node nn{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) nn.p[k] = v;
        return nn;
      };
      using S = std::string;
      auto volOf = [](const Result& r, const char* id) { double v = 0; for (auto& p : r.parts) if (p.nodeId == id && p.role == Part::Metal) v += volume(p.mesh); return v; };
      Graph g1;
      Result r1 = g1.evaluate({mkN("b", "box", {{"sx", 10.0}, {"sy", 4.0}, {"sz", 10.0}, {"r", 0.0}, {"z", 5.0}}), mkN("s", "shear", {{"input", S("b")}, {"angle", 30.0}})});
      CHECK(std::fabs(volOf(r1, "s") - 400) < 1, "Shear slants a box and keeps its volume (400 mm³)");
      Graph g2;  // an off-centre box across X = 0: the + side mirrored makes a symmetric piece
      Result r2 = g2.evaluate({mkN("b", "box", {{"sx", 10.0}, {"sy", 4.0}, {"sz", 4.0}, {"r", 0.0}, {"x", 2.0}}), mkN("m", "mirrorCutter", {{"input", S("b")}, {"axis", S("x")}})});
      CHECK(std::fabs(volOf(r2, "m") - 2 * 7 * 16) < 1, "Mirror Cutter keeps the + side (7 mm) and mirrors it: 224 mm³");
      Graph g3;  // a plate right across the finger hole: Cut to Ring Rail leaves only what is outside the finger
      Result r3 = g3.evaluate({mkN("r", "ringRail", {}), mkN("p", "box", {{"sx", 30.0}, {"sy", 2.0}, {"sz", 30.0}, {"r", 0.0}}), mkN("c", "cutToRail", {{"input", S("p")}, {"rail", S("r")}})});
      double minR = 1e9;
      for (auto& p : r3.parts) if (p.nodeId == "c") for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) minR = std::min(minR, std::hypot(double(p.mesh.pos[i]), double(p.mesh.pos[i + 2])));
      std::printf("  shear %.1f · mirror cutter %.1f · cut to rail: nearest metal %.3f mm from the finger axis\n", volOf(r1, "s"), volOf(r2, "m"), minR);
      CHECK(minR > 8.6, "Cut to Ring Rail: no metal left inside the finger hole (US 7: r 8.66 mm)");
      Graph g4;
      Result r4 = g4.evaluate({mkN("o", "sphere", {{"d", 1.0}}), mkN("os", "objectsOnSurface", {{"object", S("o")}, {"points", S("0 0 5 0 0 1; 3 0 5 0 0 1; 6 0 5 1 0 0")}})});
      CHECK(r4.stats.errors.empty() && std::fabs(volOf(r4, "os") - 3 * 4.0 / 3 * PI * 0.125) < 0.05, "Object on Surface places one copy per click");
    }

    // what a designer builds by hand: every stone's setting must be fused to the ring or pendant, never floating
    {
      auto mk = [](std::string id, std::string type, std::map<std::string, Value> over) {
        Node n{id, type, id, true, builder(type)->defaults};
        for (auto& [k, v] : over) n.p[k] = v;
        return n;
      };
      using S = std::string;
      auto ring = [&](double L, double W, std::string shape, double z) {
        return std::vector<Node>{mk("r", "ringRail", {}), mk("g", "gemOnRail", {{"rail", S("r")}, {"L", L}, {"W", W}, {"shape", shape}, {"zOffset", z}}),
                                 mk("pt", "profilePlacer", {{"rail", S("r")}, {"position", 0.04}, {"height", 2.4}, {"width", 2.3}, {"mirror", true}}),
                                 mk("pb", "profilePlacer", {{"rail", S("r")}, {"position", 0.5}, {"height", 1.7}, {"width", 2.0}}),
                                 mk("sh", "sweep1", {{"rail", S("r")}, {"profiles", S("pt,pb")}})};
      };
      struct Case { std::string name; std::vector<Node> nodes; };
      std::vector<Case> cases;
      for (double z : {0.5, 1.5, 3.0, 5.0})
        for (double sz : {4.0, 6.5, 9.0}) {
          auto a = ring(sz, sz, "round", z);
          a.push_back(mk("h", "head", {{"gem", S("g")}}));
          cases.push_back({"ring + " + std::to_string(sz).substr(0, 3) + " mm stone " + std::to_string(z).substr(0, 3) + " mm up + head", a});
        }
      { auto a = ring(8, 6, "oval", 2.0); a.push_back(mk("h", "head", {{"gem", S("g")}, {"prongs", 6.0}, {"baseStyle", S("point")}})); cases.push_back({"oval + 6-prong head, prongs meet", a}); }
      { auto a = ring(7, 5, "emerald", 1.5); a.push_back(mk("b", "bezel", {{"gem", S("g")}})); cases.push_back({"emerald + bezel", a}); }
      { auto a = ring(6.5, 6.5, "round", 1.5); a.push_back(mk("p", "prongPlacer", {{"gems", S("g")}})); cases.push_back({"round + Prong Placer", a}); }
      { auto a = ring(3.0, 3.0, "round", 1.0); a[1].p["count"] = 5.0; a.push_back(mk("h", "head", {{"gem", S("g")}})); cases.push_back({"five stones on the rail + heads", a}); }
      { auto a = ring(6.5, 6.5, "round", 1.5); a.push_back(mk("h", "head", {{"gem", S("g")}})); a.push_back(mk("hl", "halo", {{"gem", S("g")}, {"size", 1.3}})); cases.push_back({"round + head + halo", a}); }
      cases.push_back({"pendant: gem + head + bail", {mk("g", "gem", {{"L", 8.0}, {"W", 8.0}}), mk("h", "head", {{"gem", S("g")}}), mk("b", "bail", {{"target", S("h")}})}});
      for (auto& t : templates()) if (t.key == "halo") cases.push_back({"Halo template", t.make()});
      std::vector<std::string> loose;
      for (auto& t : templates()) if (t.key != "halo" && t.key != "blank" && t.key != "name") cases.push_back({"template " + t.key, t.make()});
      std::vector<std::string> no3dm;
      for (auto& cs : cases) {
        Graph cg;
        const Result cr = cg.evaluate(cs.nodes);
        if (!cr.metalUnion.tri.empty()) {  // the metal opens in Rhino / MatrixGold (openNURBS rejects slivers)
          std::string e3;
          if (write3dm({ExportObject{"Metal", cr.metalUnion, "Metal", 0xD4AF37}}, 1.0, e3).empty()) no3dm.push_back(cs.name + ": " + e3);
        }
        if (cs.name.rfind("template ", 0) == 0) continue;
        const ProductionReport pr = productionCheck(cr, cs.nodes, rules);
        const Check* sep = checkNamed(pr, "Separate pieces");
        std::printf("  %-44s %s\n", cs.name.c_str(), sep ? sep->detail.c_str() : "(no check)");
        if (!(sep && sep->level == Check::Pass)) loose.push_back(cs.name);
      }
      for (auto& l : loose) std::printf("  loose setting: %s\n", l.c_str());
      for (auto& l : no3dm) std::printf("  no .3dm: %s\n", l.c_str());
      CHECK(no3dm.empty(), "every design exports to .3dm for Rhino / MatrixGold");
      CHECK(loose.empty(), "every hand-built setting is fused to the metal (one piece)");
    }

    // speed on the heaviest template
    for (auto& t : templates()) {
      if (t.key != "halo" && t.key != "tennis") continue;
      Graph tg;
      auto tn = t.make();
      Result tr = tg.evaluate(tn);
      auto t1 = std::chrono::steady_clock::now();
      ProductionReport pr = productionCheck(tr, tn, rules);
      std::printf("production check, %s: %.0f ms, %d fail, %d warn, thinnest wall %.2f mm\n", t.label.c_str(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count(), pr.fails(), pr.warnings(), pr.wall.min);
    }
  }

  // ---- 3MF: round trip, units, transforms, and hostile packages ----
  {
    // numbers as text keep a '.' whatever the C locale (Qt sets the user's on macOS / Linux)
    const char* was = std::setlocale(LC_NUMERIC, nullptr);
    const std::string keep = was ? was : "C";
    const bool german = std::setlocale(LC_NUMERIC, "de_DE.UTF-8") || std::setlocale(LC_NUMERIC, "de_DE");
    double back = 0;
    CHECK(numText(1.5) == "1.5" && parseNum("1.5", "1.5" + 3, back) && back == 1.5, "numbers written and read with a '.' in any locale");
    std::printf("3mf: number text checked under %s\n", german ? "a German locale" : "the C locale (no German locale installed)");
    std::setlocale(LC_NUMERIC, keep.c_str());
    double x;
    CHECK(!parseNum("1,5", "1,5" + 3, x) && !parseNum("", "", x) && !parseNum("nan", "nan" + 3, x) && parseNum(" -2.5e-3 ", " -2.5e-3 " + 9, x) && std::fabs(x + 0.0025) < 1e-15,
          "number parsing: rejects commas, empty, nan; reads exponents");

    Graph g3;
    auto qs3 = quickStartScene();
    const Result q3 = g3.evaluate(qs3);
    const Mesh& metal = q3.metalUnion;
    const std::string pkg = write3mf({{"Metal", metal, "18K Yellow", 0xD4AF37}});
    std::string err;
    const Mesh back3 = read3mf(pkg, err, 64 << 20, 2000000);
    double worst = 0;
    for (size_t i = 0; i < metal.pos.size() && i < back3.pos.size(); i++) worst = std::max(worst, double(std::fabs(metal.pos[i] - back3.pos[i])));
    std::printf("3mf: %zu triangles, %zu bytes, largest coordinate change %.2g mm\n", metal.tris(), pkg.size(), worst);
    CHECK(err.empty() && back3.tris() == metal.tris() && back3.pos.size() == metal.pos.size() && worst < 1e-5, "3MF round trip: same triangles, coordinates within 0.01 µm");
    CHECK(toManifold(back3).Status() == manifold::Manifold::Error::NoError, "the re-read mesh is still one closed solid");
    const Mesh big = read3mf(write3mf({{"Metal", metal, "18K Yellow", 0}}, 1.02), err, 64 << 20, 2000000);
    double maxA = 0, maxB = 0;
    for (float c : metal.pos) maxA = std::max(maxA, double(std::fabs(c)));
    for (float c : big.pos) maxB = std::max(maxB, double(std::fabs(c)));
    CHECK(std::fabs(maxB / maxA - 1.02) < 1e-5, "3MF scaled for shrinkage is 2 % larger");

    // packages written by hand: units, a placed build item, and things that must be refused
    auto zipOf = [](const std::string& model, const char* name = "3D/3dmodel.model") {
      mz_zip_archive z{};
      mz_zip_writer_init_heap(&z, 0, 0);
      mz_zip_writer_add_mem(&z, name, model.data(), model.size(), MZ_DEFAULT_LEVEL);
      void* b = nullptr;
      size_t n = 0;
      mz_zip_writer_finalize_heap_archive(&z, &b, &n);
      std::string out(static_cast<const char*>(b), n);
      mz_free(b);
      mz_zip_writer_end(&z);
      return out;
    };
    const std::string tet = "<object id=\"1\" type=\"model\"><mesh><vertices><vertex x=\"0\" y=\"0\" z=\"0\"/><vertex x=\"1\" y=\"0\" z=\"0\"/>"
                            "<vertex x=\"0\" y=\"1\" z=\"0\"/><vertex x=\"0\" y=\"0\" z=\"1\"/></vertices><triangles><triangle v1=\"0\" v2=\"2\" v3=\"1\"/>"
                            "<triangle v1=\"0\" v2=\"1\" v3=\"3\"/><triangle v1=\"0\" v2=\"3\" v3=\"2\"/><triangle v1=\"1\" v2=\"2\" v3=\"3\"/></triangles></mesh></object>";
    auto model = [&](const std::string& unit, const std::string& objects, const std::string& build) {
      return "<?xml version=\"1.0\"?><model unit=\"" + unit + "\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\"><resources>" + objects +
             "</resources><build>" + build + "</build></model>";
    };
    Mesh m3 = read3mf(zipOf(model("inch", tet, "<item objectid=\"1\" transform=\"1 0 0 0 1 0 0 0 1 10 0 0\"/>")), err, 1 << 20, 1000);
    double mx = 0;
    for (size_t i = 0; i < m3.pos.size(); i += 3) mx = std::max(mx, double(m3.pos[i]));
    CHECK(err.empty() && m3.tris() == 4 && std::fabs(mx - (10 + 25.4)) < 1e-4, "inches become millimetres; build transforms are applied");
    std::string bomb(8 << 20, ' ');  // 8 MB of spaces packs into a few kB
    read3mf(zipOf(model("millimeter", tet, "") + bomb), err, 1 << 20, 1000);
    CHECK(err.find("larger than") != std::string::npos, "a model that unpacks past the limit is refused while unpacking");
    read3mf("not a zip at all", err, 1 << 20, 1000);
    CHECK(err.find("not a 3MF") != std::string::npos, "not a zip: refused");
    read3mf(zipOf("<model/>", "other.txt"), err, 1 << 20, 1000);
    CHECK(err.find("no 3D model") != std::string::npos, "no model part: refused");
    std::string badTri = tet;
    badTri.replace(badTri.find("v3=\"1\""), 7, "v3=\"99\"");
    read3mf(zipOf(model("millimeter", badTri, "<item objectid=\"1\"/>")), err, 1 << 20, 1000);
    CHECK(err.find("does not exist") != std::string::npos, "a triangle corner out of range: refused");
    read3mf(zipOf(model("millimeter", "<object id=\"5\"><components><component objectid=\"5\"/></components></object>", "<item objectid=\"5\"/>")), err, 1 << 20, 1000);
    CHECK(err.find("too deep") != std::string::npos, "a component that contains itself: refused");
    read3mf(zipOf(model("millimeter", "<object id=\"5\"><components><component p:path=\"/3D/other.model\" objectid=\"1\"/></components></object>", "<item objectid=\"5\"/>")), err, 1 << 20, 1000);
    CHECK(err.find("Production extension") != std::string::npos, "multi-file (Production extension) packages: refused with the reason");
    read3mf(zipOf(model("millimeter", tet, "<item objectid=\"1\"/>")), err, 1 << 20, 3);
    CHECK(err.find("million triangles") != std::string::npos, "more triangles than allowed: refused");

    // packages written by another implementation: lib3mf, the 3MF Consortium's reference library (tools/make-3mf-fixtures.py)
    struct Fixture { const char* file; double volume; V3 lo, hi; };
    const Fixture fixtures[] = {
        {"turned", 80, {6, 20, 30}, {10, 30, 32}},                // build-item rotation and move
        {"inch", 25.4 * 25.4 * 25.4, {0, 0, 0}, {25.4, 25.4, 25.4}},  // a 1 in cube
        {"components", 32, {0, 0, 0}, {7, 12, 2}},                // one cube, twice in an assembly placed twice
        {"mirror", 80, {-10, 0, 0}, {0, 4, 2}},                   // negative determinant: still outward-facing
        {"micron", 8, {0, 0, 0}, {2, 2, 2}},                      // 1000 µm cube scaled 2 by its transform
    };
    for (const Fixture& f : fixtures) {
      std::FILE* in = std::fopen((std::string(FACET_FIXTURES) + "/3mf/" + f.file + ".3mf").c_str(), "rb");
      std::string bytes;
      if (in) {
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, in)) > 0;) bytes.append(buf, n);
        std::fclose(in);
      }
      const Mesh m = read3mf(bytes, err, 1 << 20, 1000);
      double vol = 0;
      V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
      for (size_t i = 0; i + 2 < m.pos.size(); i += 3) {
        lo = {std::min(lo.x, double(m.pos[i])), std::min(lo.y, double(m.pos[i + 1])), std::min(lo.z, double(m.pos[i + 2]))};
        hi = {std::max(hi.x, double(m.pos[i])), std::max(hi.y, double(m.pos[i + 1])), std::max(hi.z, double(m.pos[i + 2]))};
      }
      for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
        double a[3], b[3], c[3];  // in double: float products cancel badly far from the origin
        for (int k = 0; k < 3; k++) a[k] = m.pos[m.tri[t] * 3 + k], b[k] = m.pos[m.tri[t + 1] * 3 + k], c[k] = m.pos[m.tri[t + 2] * 3 + k];
        vol += (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6.0;
      }
      const bool ok = !m.tri.empty() && std::fabs(vol - f.volume) < 1e-5 * f.volume && len(lo - f.lo) < 1e-4 && len(hi - f.hi) < 1e-4 &&
                      toManifold(m).Status() == manifold::Manifold::Error::NoError;
      if (!ok) std::printf("  %s: %s volume %.6f, bounds (%.4f %.4f %.4f)-(%.4f %.4f %.4f)\n", f.file, err.c_str(), vol, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
      CHECK(ok, (std::string("lib3mf-written ") + f.file + ".3mf reads with the right size, place and orientation").c_str());
    }
  }

  // ---- gems: real facet layout and the angles that come out of the proportions ----
  {
    // facets = groups of triangles not separated by a facet edge; crown (n.z > 0.3) / pavilion (n.z < -0.3)
    auto facets = [](const GemTemplate& t, bool crown) {
      std::set<std::pair<uint32_t, uint32_t>> cuts;
      for (size_t k = 0; k + 1 < t.edges.size(); k += 2) cuts.insert({t.edges[k], t.edges[k + 1]});
      const auto& m = t.mesh;
      auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
      std::vector<int> parent(m.tri.size() / 3);
      std::iota(parent.begin(), parent.end(), 0);
      std::function<int(int)> root = [&](int i) { return parent[i] == i ? i : parent[i] = root(parent[i]); };
      std::map<std::pair<uint32_t, uint32_t>, std::vector<int>> byEdge;
      std::vector<bool> keep(parent.size());
      std::vector<double> area(parent.size());
      for (size_t t3 = 0; t3 < m.tri.size(); t3 += 3) {
        V3 cr = cross(P(m.tri[t3 + 1]) - P(m.tri[t3]), P(m.tri[t3 + 2]) - P(m.tri[t3])), nz = norm(cr);
        area[t3 / 3] = len(cr) / 2;
        keep[t3 / 3] = crown ? nz.z > 0.3 : nz.z < -0.3;
        for (int k = 0; k < 3; k++) {
          uint32_t a = m.tri[t3 + k], b = m.tri[t3 + (k + 1) % 3];
          byEdge[{std::min(a, b), std::max(a, b)}].push_back(int(t3 / 3));
        }
      }
      for (auto& [e, ts] : byEdge)
        if (ts.size() == 2 && keep[ts[0]] && keep[ts[1]] && !cuts.count(e)) parent[root(ts[0])] = root(ts[1]);
      std::map<int, double> facetArea;  // slivers where facets meet the girdle (µm², tilted by the warp) are not facets
      for (size_t i = 0; i < parent.size(); i++) if (keep[i]) facetArea[root(int(i))] += area[i];
      int count = 0;
      for (auto& [r, a] : facetArea) count += a > 1e-3;
      return count;
    };
    auto facetAngles = [](const GemTemplate& t, bool crown) {  // distinct facet tilts from the girdle plane
      std::vector<double> out;
      const auto& m = t.mesh;
      auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
      for (size_t t3 = 0; t3 < m.tri.size(); t3 += 3) {
        V3 n = norm(cross(P(m.tri[t3 + 1]) - P(m.tri[t3]), P(m.tri[t3 + 2]) - P(m.tri[t3])));
        if (crown ? n.z > 0.3 : n.z < -0.3) out.push_back(std::acos(std::fabs(n.z)) / DEG);
      }
      return out;
    };
    auto near = [](const std::vector<double>& v, double a) { for (double x : v) if (std::fabs(x - a) < 0.1) return true; return false; };
    for (const char* shape : {"round", "oval", "pear"}) {
      GemSpec g;
      g.shape = shape; g.L = shape == std::string("round") ? 6.5 : 8; g.W = 6.5;
      const GemTemplate& t = gemTemplate(g);
      int c = facets(t, true), p = facets(t, false);
      std::printf("brilliant %-6s: %d crown + %d pavilion facets, %zu facet edges of %zu triangle edges\n", shape, c, p, t.edges.size() / 2, t.mesh.tri.size() / 2);
      CHECK(c == 33 && p == 24, "brilliant has 33 crown + 24 pavilion facets (57)");
    }
    GemSpec sc;
    sc.cut = "single";
    const GemTemplate& st = gemTemplate(sc);
    CHECK(facets(st, true) == 9 && facets(st, false) == 8, "single cut has 9 + 8 facets (17)");
    const GemTemplate& rb = gemTemplate(GemSpec{});
    std::printf("round brilliant defaults: crown %.2f°, pavilion %.2f°\n", rb.crownAngle, rb.pavilionAngle);
    CHECK(std::fabs(rb.crownAngle - 37.1) < 0.2 && std::fabs(rb.pavilionAngle - 42.0) < 0.2, "default angles as documented in gems.cpp");
    CHECK(near(facetAngles(rb, true), rb.crownAngle) && near(facetAngles(rb, false), rb.pavilionAngle), "reported angles are the mesh's bezel and pavilion-main tilts");
    GemSpec cab;
    cab.cut = "cabochon";
    CHECK(gemTemplate(cab).edges.empty() && gemTemplate(cab).crownAngle == 0, "smooth stones have no facet lines or angles");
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

  {  // Cluster prongs: 7 stones packed in a hexagon; every stone held by 3+, none on a stone, junctions shared
    Graph g;
    auto mk2 = [](std::string id, std::string type, std::map<std::string, Value> over) { Node n{id, type, id, true, builder(type)->defaults}; for (auto& [k, v] : over) n.p[k] = v; return n; };
    Result r = g.evaluate({mk2("c", "gem", {{"L", 2.0}, {"W", 2.0}}), mk2("p", "gem", {{"L", 2.0}, {"W", 2.0}, {"y", 2.25}}), mk2("a", "polarArray", {{"input", std::string("p")}, {"count", 6.0}}),
                           mk2("k", "prongPlacer", {{"gems", std::string("c,a")}, {"layout", std::string("cluster")}, {"dia", 0.6}, {"tip", std::string("claw")}})});
    const Mesh* pm = nullptr;
    std::vector<V3> centres;
    for (auto& part : r.parts) {
      if (part.nodeId == "k") pm = &part.mesh;
      if (part.role == Part::Gem) for (auto& f : part.frames) centres.push_back(f.o);
    }
    CHECK(r.stats.errors.empty() && pm && centres.size() == 7, "cluster: 7 stones and their prongs build");
    std::vector<V3> prongs;
    for (auto& comp : toManifold(*pm).Decompose()) {
      const Mesh cm = fromManifold(comp);
      V3 sum{};
      for (size_t i = 0; i + 2 < cm.pos.size(); i += 3) sum = sum + V3{cm.pos[i], cm.pos[i + 1], 0};
      prongs.push_back(sum * (3.0 / cm.pos.size()));
    }
    int fewest = 99, onStone = 0, shared = 0;
    for (auto& c : centres) {
      int held = 0;
      for (auto& q : prongs) { const double d = std::hypot(q.x - c.x, q.y - c.y); held += d < 1.0 + 0.6; onStone += d < 0.9; }
      fewest = std::min(fewest, held);
    }
    for (auto& q : prongs) { int near = 0; for (auto& c : centres) near += std::hypot(q.x - c.x, q.y - c.y) < 1.6; shared += near >= 2; }
    std::printf("cluster prongs: %zu prongs for 7 stones, each stone held by >= %d, %d shared, %d on a stone\n", prongs.size(), fewest, shared, onStone);
    CHECK(fewest >= 3 && onStone == 0 && shared >= 6, "cluster: every stone held by 3+ prongs, prongs shared where stones meet, none on a stone");
    // Prong Guides: five prongs at the angles typed in
    Result r2 = g.evaluate({mk2("c", "gem", {{"L", 6.0}, {"W", 6.0}}), mk2("k", "prongPlacer", {{"gems", std::string("c")}, {"layout", std::string("custom")}, {"angles", std::string("0, 72, 144, 216, 288")}, {"dia", 0.9}})});
    size_t five = 0;
    for (auto& part : r2.parts) if (part.nodeId == "k") five = toManifold(part.mesh).Decompose().size();
    CHECK(five == 5, "Prong Guides: one prong per angle typed in");
  }
  {  // Sweep 2: the profile spans the gap between the rails
    Graph g;
    auto mk2 = [](std::string id, std::string type, std::map<std::string, Value> over) { Node n{id, type, id, true, builder(type)->defaults}; for (auto& [k, v] : over) n.p[k] = v; return n; };
    auto vol = [&](std::vector<Node> nodes) { Result r = g.evaluate(nodes); return r.stats.errors.empty() ? r.stats.metalVolume : -1.0; };
    const double box = vol({mk2("a", "drawnCurve", {{"points", std::string("-2 0 0; -1 20 0")}, {"style", std::string("poly")}}),
                            mk2("b", "drawnCurve", {{"points", std::string("2 0 0; 1 20 0")}, {"style", std::string("poly")}}),
                            mk2("s", "sweep2", {{"rail", std::string("a")}, {"rail2", std::string("b")}, {"profile", std::string("flat")}, {"height", 1.6}})});
    const double back = vol({mk2("a", "drawnCurve", {{"points", std::string("-2 0 0; -1 20 0")}, {"style", std::string("poly")}}),
                             mk2("b", "drawnCurve", {{"points", std::string("1 20 0; 2 0 0")}, {"style", std::string("poly")}}),
                             mk2("s", "sweep2", {{"rail", std::string("a")}, {"rail2", std::string("b")}, {"profile", std::string("flat")}, {"height", 1.6}})});
    const double ring = vol({mk2("a", "circle", {{"d", 20.0}, {"plane", std::string("top")}}), mk2("b", "circle", {{"d", 24.0}, {"plane", std::string("top")}}),
                             mk2("s", "sweep2", {{"rail", std::string("a")}, {"rail2", std::string("b")}, {"profile", std::string("flat")}, {"height", 1.0}})});
    const double boxWant = 3.0 * 1.6 * 20, ringWant = PI * (12 * 12 - 10 * 10) * 1.0;  // a flat profile fills ~97 % of its box
    std::printf("sweep 2: taper %.1f mm³ (box %.1f), second rail reversed %.1f, washer %.1f (box %.1f)\n", box, boxWant, back, ring, ringWant);
    CHECK(box > boxWant * 0.92 && box < boxWant * 1.001 && std::fabs(back - box) < 0.5 && ring > ringWant * 0.92 && ring < ringWant * 1.001,
          "Sweep 2: width follows the gap between the rails, either rail direction, closed rails too");
  }
  {  // Pull / Push: a smooth bump of exactly the volume the cosine falloff gives, out or in; the original hides
    Graph g;
    auto mk2 = [](std::string id, std::string type, std::map<std::string, Value> over) { Node n{id, type, id, true, builder(type)->defaults}; for (auto& [k, v] : over) n.p[k] = v; return n; };
    auto run = [&](double amt, double& top, int& metalParts) {
      Result r = g.evaluate({mk2("b", "box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 10.0}, {"r", 0.0}}), mk2("p", "pushPull", {{"input", std::string("b")}, {"points", std::string("0 0 5 0 0 1")}, {"amount", amt}, {"radius", 3.0}})});
      top = -1e9;
      metalParts = 0;
      for (auto& part : r.parts) if (part.role == Part::Metal) { metalParts++; for (size_t i = 2; i < part.mesh.pos.size(); i += 3) top = std::max(top, double(part.mesh.pos[i])); }
      return r.stats.errors.empty() ? r.stats.metalVolume : -1.0;
    };
    double topOut = 0, topIn = 0, top0 = 0;
    int partsOut = 0, partsIn = 0, parts0 = 0;
    const double v0 = run(0.0, top0, parts0), vOut = run(1.0, topOut, partsOut), vIn = run(-1.0, topIn, partsIn), bump = PI * 9 * (0.5 - 2 / (PI * PI));
    std::printf("pull/push: cube %.1f, out +%.2f mm³, in -%.2f (bump %.2f), top %.2f mm, parts %d\n", v0, vOut - v0, v0 - vIn, bump, topOut, partsOut);
    CHECK(std::fabs(vOut - v0 - bump) < bump * 0.1 && std::fabs(v0 - vIn - bump) < bump * 0.1 && std::fabs(topOut - top0 - 1) < 0.05 && partsOut == 1 && partsIn == 1,
          "Pull / Push: a smooth bump of the right volume, out or in, replacing the original");
  }
  {  // Smart Flow: a flat 10 x 10 x 1 plate carried onto a 40 mm ball hugs it: bottom on the ball, top 1 mm above
    Graph g;
    auto mk2 = [](std::string id, std::string type, std::map<std::string, Value> over) { Node n{id, type, id, true, builder(type)->defaults}; for (auto& [k, v] : over) n.p[k] = v; return n; };
    Node ball = mk2("s", "sphere", {{"d", 40.0}});
    ball.visible = false;  // the plate alone (touching metal would merge into one piece)
    Result r = g.evaluate({mk2("p", "box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 1.0}, {"r", 0.0}}), ball,
                           mk2("f", "smartFlow", {{"input", std::string("p")}, {"target", std::string("s")}, {"points", std::string("0 0 20 0 0 1")}, {"sink", 0.0}})});
    double rlo = 1e9, rhi = 0, vol = 0;
    for (auto& part : r.parts)
      if (part.nodeId == "f") {
        vol = part.volume;
        for (size_t i = 0; i + 2 < part.mesh.pos.size(); i += 3) { const double rr = std::sqrt(part.mesh.pos[i] * part.mesh.pos[i] + part.mesh.pos[i + 1] * part.mesh.pos[i + 1] + part.mesh.pos[i + 2] * part.mesh.pos[i + 2]); rlo = std::min(rlo, rr); rhi = std::max(rhi, rr); }
      }
    for (auto& e : r.stats.errors) std::printf("  smart flow error: %s\n", e.c_str());
    std::printf("smart flow: plate on a 20 mm-radius ball spans r %.3f..%.3f, volume %.1f mm³ (flat 100)\n", rlo, rhi, vol);
    // the ball is a 1152-triangle mesh: its flat faces sit up to ~0.1 mm inside the true sphere
    CHECK(r.stats.errors.empty() && std::fabs(rlo - 20) < 0.12 && std::fabs(rhi - 21) < 0.06 && vol > 95 && vol < 112, "Smart Flow: the design hugs the surface, its thickness kept");
  }
  {  // Smooth / Subdivide: "round" takes a 10 mm cube towards a rounded block (less volume, many faces); "facets"
     // keeps a flat-faced cube's form (nothing to smooth) and smooths a coarse ball towards the true sphere
    Graph g;
    auto mk2 = [](std::string id, std::string type, std::map<std::string, Value> over) { Node n{id, type, id, true, builder(type)->defaults}; for (auto& [k, v] : over) n.p[k] = v; return n; };
    double corner = 0;  // furthest point from the centre: a cube's corner is 8.66 mm out
    auto run = [&](Node in, std::map<std::string, Value> over, size_t& tris) {
      over["input"] = std::string("c");
      Result r = g.evaluate({in, mk2("m", "meshSmooth", over)});
      for (auto& e : r.stats.errors) std::printf("  smooth error: %s\n", e.c_str());
      for (auto& part : r.parts)
        if (part.nodeId == "m") {
          tris = part.mesh.tris();
          corner = 0;
          for (size_t i = 0; i + 2 < part.mesh.pos.size(); i += 3) corner = std::max(corner, std::sqrt(double(part.mesh.pos[i] * part.mesh.pos[i] + part.mesh.pos[i + 1] * part.mesh.pos[i + 1] + part.mesh.pos[i + 2] * part.mesh.pos[i + 2])));
          return part.volume;
        }
      return 0.0;
    };
    const Node cube = mk2("c", "box", {{"sx", 10.0}, {"sy", 10.0}, {"sz", 10.0}, {"r", 0.0}});
    size_t tRound = 0, tFacets = 0;
    const double rounded = run(cube, {{"mode", std::string("round")}}, tRound);
    const double cornerRound = corner;
    const double facets = run(cube, {{"mode", std::string("facets")}}, tFacets);
    std::printf("smooth: cube 1000 mm³ → round %.0f mm³ (%zu tris, corner %.2f mm out), facets %.0f mm³ (%zu tris, corner %.2f)\n", rounded, tRound, cornerRound, facets, tFacets, corner);
    CHECK(tRound > 500 && std::fabs(rounded - 1000) < 30 && std::fabs(facets - 1000) < 15 && tFacets > 100 && cornerRound < 8.2 && corner > 8.5, "Smooth / Subdivide: Round off rounds the form at its weight; Smooth facets keeps it");
  }
  {  // thickness colour map: a 10 mm ball is 10 mm through everywhere; a 1 mm plate reads 1 mm on its faces
    const auto ball = vertexThickness(fromManifold(manifold::Manifold::Sphere(5, 64)));
    double lo = 1e9, hi = 0;
    for (float t : ball) { lo = std::min(lo, double(t)); hi = std::max(hi, double(t)); }
    if (lo < 9.8 || hi > 10.01) { std::printf("FAIL: ball thickness %.3f..%.3f, want 10\n", lo, hi); return 1; }
    const Mesh plate = fromManifold(manifold::Manifold::Cube({10, 10, 1}).RefineToLength(1));
    const auto pt = vertexThickness(plate);
    int faceVerts = 0, right = 0;
    for (size_t v = 0; v < pt.size(); v++) {
      const double x = plate.pos[v * 3], y = plate.pos[v * 3 + 1];
      if (x < 0.5 || x > 9.5 || y < 0.5 || y > 9.5) continue;  // away from the plate's edges
      faceVerts++;
      right += std::fabs(pt[v] - 1.0) < 0.01;
    }
    if (faceVerts < 50 || right != faceVerts) { std::printf("FAIL: plate thickness right at %d of %d face vertices\n", right, faceVerts); return 1; }
    std::printf("thickness map: ball 10 mm through (%.2f..%.2f), plate 1 mm at all %d face vertices\n", lo, hi, faceVerts);
  }

  std::printf("OK\n");
  return 0;
}
