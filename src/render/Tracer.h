// Facet's jewellery renderer: a progressive CPU path tracer built for what jewellery needs.
//  - metals: polished conductors (GGX microfacets, Fresnel tinted by the alloy)
//  - stones: refraction, total internal reflection and dispersion ("fire": each path through a stone picks one of
//    red / green / blue and bends with that colour's index), Beer-law colour for coloured stones
//  - studio lighting: soft boxes and dark cards around the piece; what metal and facets reflect is what makes
//    jewellery read as real
// No UI and no Qt: the app drives passes on a worker thread and shows the image as it sharpens.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/graph.h"

namespace facet::render {

enum class Studio { White, Black, Warm };

struct Settings {
  int width = 1280, height = 960;
  int samples = 256;        // passes to converge to (one sample per pixel per pass)
  double exposure = 0.0;    // stops
  Studio studio = Studio::White;
  V3 eye{0, -60, 20}, target{0, 0, 4}, up{0, 0, 1};
  double fovY = 30.0;       // degrees (the viewport's perspective)
  int maxDepth = 24;        // stones need many bounces
  bool transparent = false; // icons: no backdrop behind the piece (coverage goes to tracePass's alpha)
};

class Scene;
/** The design's metal and stones (curves and cutter tools are not rendered). */
/** Render Studio's materials: empty keys keep what the design says; a roughness >= 0 gives every metal that finish
    (0.035 polished, ~0.2 satin, ~0.35 brushed). */
struct Look {
  std::string metal, stone;
  float metalRoughness = -1;
};
std::shared_ptr<const Scene> buildScene(const Result& result, bool withTools = false, const Look& look = {});  // withTools: cutters as red satin
size_t triangleCount(const Scene& s);

/** One sample per pixel added into accum (w*h*3 floats, linear radiance). Uses every core; returns early (false)
    when cancel is set. pass seeds the noise so passes differ. */
bool tracePass(const Scene& scene, const Settings& s, int pass, std::vector<float>& accum, const std::atomic<bool>& cancel,
               std::vector<float>* coverage = nullptr);  // coverage: per pixel, how many samples hit the piece

/** Average of `passes` passes → 8-bit sRGB (exposure + filmic tone curve). */
void toneMap(const std::vector<float>& accum, int passes, const Settings& s, std::vector<uint8_t>& rgb);

}  // namespace facet::render
