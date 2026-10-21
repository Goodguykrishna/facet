// Gem geometry. Local frame: girdle centre at origin, table → +Z, length L along +Y, width W along +X.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "solid.h"

namespace facet {

/** Cut styles, like a gem cutter's catalogue. Proportions in % of width; 0 = style default. */
struct CutStyle_ { std::string key, label; double depth, table, crown, girdle, rows, culet; bool faceted; };
const std::vector<CutStyle_>& cutStyles();
const CutStyle_& cutStyle(const std::string& key);
/** "diamond" (legacy) → the shape's natural style. */
std::string resolveCut(const std::string& cut, const std::string& shape);

struct GemSpec {
  std::string cut = "brilliant";  // see cutStyles(); "diamond" = natural style for the shape
  std::string shape = "round";
  double L = 6.5, W = 6.5, depth = 61.5;  // mm, mm, % of W
  std::string stone = "diamond";
  double table = 0, crown = 0, girdle = 0, rows = 0, culet = 0;  // detailed proportions (0 = style default)
  double taper = 0.6;  // tapered baguette: narrow end ÷ wide end
  std::shared_ptr<const std::vector<V2>> custom;                  // custom girdle outline (mm), from a curve
  std::string customKey;
  std::string key() const;
};

struct GemTemplate {
  Mesh mesh;
  double volume = 0, carat = 0;
  double girdle = 0, crown = 0, pav = 0;  // heights (mm)
  std::vector<V2> outline;                // girdle outline (mm), CCW
  std::vector<uint32_t> edges;            // where two facets meet, as vertex pairs (not triangulation; empty = smooth stone)
  double crownAngle = 0, pavilionAngle = 0;  // degrees from the girdle plane: round brilliant family only, else 0
};

/** Cached per spec. */
const GemTemplate& gemTemplate(const GemSpec& s);
/** taper: tapered baguette, narrow (−Y) end ÷ wide (+Y) end. */
std::vector<V2> gemOutline(const std::string& shape, double L, double W, int n = 96, double taper = 0.6);

/**
 * Seat cutter in the gem's local frame.
 * Open: straight wall up from the girdle (stone drops in from above): pavé, flush, channel.
 * Hug:  follows the crown so prong tips can lean over the stone: heads, halos.
 */
enum class CutStyle { Open, Hug };
/** Seat cutter. up: clear space above the girdle; hole: depth of the hole below the culet; clear: scale for clearance;
    holeRatio: hole radius as a fraction of the girdle radius. */
const Mesh& gemCutter(const GemSpec& s, CutStyle style, double up = 3, double hole = 1.5, double clear = 1.03, double holeRatio = 0.42);

}  // namespace facet
