// Reference data: ring sizes, metals, stones, profiles, gem shapes.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "math.h"

namespace facet {

/** Ring size system: size number ↔ inner circumference (mm). */
struct SizeSystem {
  std::string label;
  std::function<double(double)> toCirc, fromCirc;
  double min, max, step;
  std::function<std::string(double)> fmt;  // optional display (UK letters)
};
const std::vector<std::pair<std::string, SizeSystem>>& sizeSystems();
const SizeSystem& sizeSystem(const std::string& key);
double convertSize(double s, const std::string& from, const std::string& to);

struct Metal { std::string label; double density; unsigned color; };
struct Stone { std::string label; double density, ior, disp; unsigned color; };
const std::vector<std::pair<std::string, Metal>>& metals();
const std::vector<std::pair<std::string, Stone>>& stones();
const Metal& metal(const std::string& key);
const Stone& stone(const std::string& key);
constexpr double GRAMS_PER_DWT = 1.55517384;

/** Cross-section, normalised: x across width (−0.5…0.5), y height outward (0…1); CCW from bottom-centre. */
struct Profile { std::string label; std::vector<V2> pts; };
const std::vector<std::pair<std::string, Profile>>& profiles();
const Profile& profile(const std::string& key);

struct GemShape {
  std::string label;
  bool step;      // step cut (emerald family) vs brilliant
  double depth;   // default total depth % of width
  double ratio;   // default L/W
  std::vector<std::pair<double, double>> presets;  // L × W (mm)
};
const std::vector<std::pair<std::string, GemShape>>& gemShapes();
const GemShape& gemShape(const std::string& key);

}  // namespace facet
