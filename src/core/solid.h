// Plain triangle meshes + bridge to Manifold (watertight booleans, hulls, volumes).
#pragma once
#include <manifold/manifold.h>

#include <cstdint>
#include <vector>

#include "math.h"

namespace facet {

/** Plain mesh: safe to cache, copy to the GPU, export. Never holds kernel state. */
struct Mesh {
  std::vector<float> pos;     // xyz…
  std::vector<uint32_t> tri;  // abc…
  bool empty() const { return tri.empty(); }
  size_t tris() const { return tri.size() / 3; }
};

Mesh fromManifold(const manifold::Manifold& m);
manifold::Manifold toManifold(const Mesh& m);
double volume(const Mesh& m);  // mm³ (signed; positive for outward winding)
Mesh transform(const Mesh& m, const Frame& f);
/** Copy one mesh to many frames (cheap; Manifold transforms per call are not). */
Mesh instances(const Mesh& m, const std::vector<Frame>& frames);
Mesh concat(const std::vector<Mesh>& meshes);
manifold::Manifold hull(const std::vector<V3>& pts);
/** Loft equal-length rings into a watertight solid. loop: wrap around; else cap both ends. */
Mesh loft(const std::vector<std::vector<V3>>& rings, bool loop);

inline manifold::vec3 mv(V3 v) { return {v.x, v.y, v.z}; }

}  // namespace facet
