// File formats that need no UI: 3MF (a zip of XML), written and read here; numbers as text whatever the locale.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "solid.h"

namespace facet {

/** A number as text with a '.' decimal point in every locale (C formatting follows the user's locale once the app
    has called setlocale: "1,5" in German). Up to `digits` significant digits. */
std::string numText(double v, int digits = 9);
/** Parse such a number; false if `s` is not one. Locale-independent. */
bool parseNum(const char* s, const char* end, double& out);

struct ExportObject {
  std::string name;
  Mesh mesh;
  std::string material;     // shown to slicers as the base material's name
  uint32_t color = 0xD4AF37;  // sRGB
};
/** A 3MF package in millimetres: one object per entry, all placed by the build. scale enlarges about the origin
    (casting shrinkage). */
std::string write3mf(const std::vector<ExportObject>& objects, double scale = 1);

/** Every mesh a 3MF package places (build items, components, their transforms), joined into one. On failure the
    mesh is empty and err says why. Untrusted input: the model may not inflate past maxXmlBytes, nor hold more than
    maxTris triangles, whatever its zip headers claim. */
Mesh read3mf(const std::string& package, std::string& err, size_t maxXmlBytes, size_t maxTris);

/** A Rhino .3dm (openNURBS) in millimetres: one named mesh per entry, on a "Metal" or "Gems" layer. Empty on failure
    (err says why, also when this build has no openNURBS). */
std::string write3dm(const std::vector<ExportObject>& objects, double scale, std::string& err);
/** Every mesh in a .3dm joined into one (surfaces are skipped: Facet reads meshes). Untrusted input, bounded by maxTris. */
Mesh read3dm(const std::string& data, std::string& err, size_t maxTris);

}  // namespace facet
