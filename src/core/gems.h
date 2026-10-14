// Gem geometry. Local frame: girdle centre at origin, table → +Z, length L along +Y, width W along +X.
#pragma once
#include <string>
#include <vector>

#include "solid.h"

namespace facet {

struct GemSpec {
  std::string cut = "diamond";  // diamond (faceted) | cabochon | pearl
  std::string shape = "round";
  double L = 6.5, W = 6.5, depth = 61.5;  // mm, mm, % of W
  std::string stone = "diamond";
  std::string key() const;
};

struct GemTemplate {
  Mesh mesh;
  double volume = 0, carat = 0;
  double girdle = 0, crown = 0, pav = 0;  // heights (mm)
  std::vector<V2> outline;                // girdle outline (mm), CCW
};

/** Cached per spec. */
const GemTemplate& gemTemplate(const GemSpec& s);
std::vector<V2> gemOutline(const std::string& shape, double L, double W, int n = 96);

/**
 * Seat cutter in the gem's local frame.
 * Open: straight wall up from the girdle (stone drops in from above): pavé, flush, channel.
 * Hug:  follows the crown so prong tips can lean over the stone: heads, halos.
 */
enum class CutStyle { Open, Hug };
const Mesh& gemCutter(const GemSpec& s, CutStyle style, double up = 3, double hole = 1.5, double clear = 1.03);

}  // namespace facet
