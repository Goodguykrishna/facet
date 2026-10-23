// Checks on an evaluated design (no UI): stones cutting into metal or into each other.
#pragma once
#include <string>
#include <vector>

#include "graph.h"

namespace facet {

struct Clash {
  std::string a, b;  // gem node ids; b is empty when stone a cuts into metal
  V3 at;             // centre of stone a
  double volume = 0; // overlap, mm³
};
struct ClashReport {
  int stones = 0;
  std::vector<Clash> metal, gems;
};

/** Every stone against all printed metal and against every other stone. Only stones whose bounds meet are
    intersected, so dense pavé stays fast. */
ClashReport findClashes(const Result& r, double metalTol = 0.01, double gemTol = 0.001);

// ---- wall thickness ----
struct ThinSpot {
  V3 at;                // thinnest sample of this spot
  double thickness;     // there, mm
  double area = 0;      // thin surface around this spot (mm²)
  double wallArea = 0;  // the part of it where the far side runs nearly parallel (within 30°): a wall. The rest is where
                        // two surfaces meet at an angle: an edge, a tip or a feather, thin only close to where they meet
  double wallMin = 0;   // thinnest of the wall part, mm (0 when it has none)
};
struct WallReport {
  double min = 0;               // thinnest wall found, mm (0 when nothing was measured)
  double area = 0, thinArea = 0;  // surface area, and the part of it thinner than the limit (mm²)
  int samples = 0;
  std::vector<ThinSpot> thin;   // thinnest places below the limit, at least 1 mm apart, thinnest first (≤ 50)
};
/** Wall thickness over the whole surface: area-weighted samples, each measured straight through the metal along the
    inward normal to the opposite wall (deterministic). Needs a closed mesh. samples = 0: about 60 per mm² (at least
    20 000, at most 300 000), so small features are resolved on large pieces too. */
WallReport wallThickness(const Mesh& metal, double limit, int samples = 0);
/** Wall thickness at every vertex (same order as metal.pos / 3): straight through the metal along the vertex's
    inward normal to the opposite wall. Infinity where the ray finds no wall (an open edge). For the colour map. */
std::vector<float> vertexThickness(const Mesh& metal);

// ---- production check ----
/** Limits for one way of making the piece. The defaults are common bench guidelines for lost-wax casting in gold:
    starting points the designer or caster should confirm, not certified values. */
struct ProductionRules {
  std::string process = "Cast gold / platinum";
  double minWall = 0.6;       // mm
  double minProng = 0.8;      // mm, prong Ø (heads, prong placers, halos, prongs on surface)
  double minThinArea = 0.25;  // mm²: a thin wall (parallel sides) at least this big fails; smaller ones, edges and tips are shown to review
  double minBead = 0.45;      // mm, pavé bead Ø
  double minStoneGap = 0.1;   // mm between neighbouring stones
  double maxStoneLift = 0.15; // mm: a stone further than this from all metal is not held
  double shrinkage = 0;       // %, applied when exporting for casting (scale up)
};
std::vector<ProductionRules> productionPresets();

struct Check {
  enum Level { Pass, Warn, Fail };
  std::string name;
  Level level = Pass;
  std::string detail;
  std::vector<V3> where;  // places to look at in the viewport
};
struct ProductionReport {
  std::vector<Check> checks;
  std::vector<std::string> notChecked;  // conditions Facet cannot verify
  WallReport wall;
  int fails() const;
  int warnings() const;
};
/** Everything Facet can verify before a piece goes to a printer or caster. "Pass" never means "print-ready":
    notChecked lists what remains for the bench. */
ProductionReport productionCheck(const Result& r, const std::vector<Node>& nodes, const ProductionRules& rules);

}  // namespace facet
