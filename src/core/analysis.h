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

}  // namespace facet
