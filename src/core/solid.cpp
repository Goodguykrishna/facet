#include "solid.h"

namespace facet {

Mesh fromManifold(const manifold::Manifold& m) {
  manifold::MeshGL g = m.GetMeshGL();
  Mesh out;
  const size_t n = g.numProp, nv = g.vertProperties.size() / n;
  out.pos.resize(nv * 3);
  for (size_t i = 0; i < nv; i++) for (int k = 0; k < 3; k++) out.pos[i * 3 + k] = g.vertProperties[i * n + k];
  out.tri.assign(g.triVerts.begin(), g.triVerts.end());
  return out;
}

manifold::Manifold toManifold(const Mesh& m) {
  manifold::MeshGL g;
  g.numProp = 3;
  g.vertProperties = m.pos;
  g.triVerts = m.tri;
  g.Merge();
  return manifold::Manifold(g);
}

double volume(const Mesh& m) {
  const auto& P = m.pos;
  double v = 0;
  for (size_t t = 0; t < m.tri.size(); t += 3) {
    size_t a = m.tri[t] * 3, b = m.tri[t + 1] * 3, c = m.tri[t + 2] * 3;
    v += P[a] * (double(P[b + 1]) * P[c + 2] - double(P[b + 2]) * P[c + 1]) - P[a + 1] * (double(P[b]) * P[c + 2] - double(P[b + 2]) * P[c]) +
         P[a + 2] * (double(P[b]) * P[c + 1] - double(P[b + 1]) * P[c]);
  }
  return v / 6;
}

Mesh transform(const Mesh& m, const Frame& f) {
  Mesh out{std::vector<float>(m.pos.size()), m.tri};
  for (size_t i = 0; i < m.pos.size(); i += 3) {
    V3 p = f.apply({m.pos[i], m.pos[i + 1], m.pos[i + 2]});
    out.pos[i] = float(p.x); out.pos[i + 1] = float(p.y); out.pos[i + 2] = float(p.z);
  }
  return out;
}

Mesh instances(const Mesh& m, const std::vector<Frame>& frames) {
  Mesh out;
  const size_t nv = m.pos.size() / 3;
  out.pos.reserve(frames.size() * m.pos.size());
  out.tri.reserve(frames.size() * m.tri.size());
  for (size_t i = 0; i < frames.size(); i++) {
    for (size_t v = 0; v < nv; v++) {
      V3 p = frames[i].apply({m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2]});
      out.pos.insert(out.pos.end(), {float(p.x), float(p.y), float(p.z)});
    }
    for (uint32_t k : m.tri) out.tri.push_back(k + uint32_t(i * nv));
  }
  return out;
}

Mesh concat(const std::vector<Mesh>& meshes) {
  Mesh out;
  for (const Mesh& m : meshes) {
    uint32_t base = uint32_t(out.pos.size() / 3);
    out.pos.insert(out.pos.end(), m.pos.begin(), m.pos.end());
    for (uint32_t k : m.tri) out.tri.push_back(k + base);
  }
  return out;
}

manifold::Manifold hull(const std::vector<V3>& pts) {
  std::vector<manifold::vec3> p;
  p.reserve(pts.size());
  for (const V3& v : pts) p.push_back(mv(v));
  return manifold::Manifold::Hull(p);
}

Mesh loft(const std::vector<std::vector<V3>>& rings, bool loop) {
  Mesh out;
  const size_t n = rings.size(), m = rings[0].size();
  for (const auto& r : rings) for (const V3& p : r) out.pos.insert(out.pos.end(), {float(p.x), float(p.y), float(p.z)});
  const size_t last = loop ? n : n - 1;
  for (size_t i = 0; i < last; i++) {
    size_t i2 = (i + 1) % n;
    for (size_t j = 0; j < m; j++) {
      size_t j2 = (j + 1) % m;
      uint32_t a = i * m + j, b = i * m + j2, c = i2 * m + j, d = i2 * m + j2;
      out.tri.insert(out.tri.end(), {a, c, b, b, c, d});
    }
  }
  if (!loop) {
    // fan caps from ring centroids (profiles are star-shaped about their centroid)
    for (int end = 0; end < 2; end++) {
      size_t ri = end ? n - 1 : 0;
      V3 c{};
      for (const V3& p : rings[ri]) c = c + p * (1.0 / m);
      uint32_t ci = uint32_t(out.pos.size() / 3);
      out.pos.insert(out.pos.end(), {float(c.x), float(c.y), float(c.z)});
      for (size_t j = 0; j < m; j++) {
        uint32_t a = ri * m + j, b = ri * m + (j + 1) % m;
        // wound to match the side quads (both caps face the same way as the walls; the final volume check flips all together)
        if (end) out.tri.insert(out.tri.end(), {ci, b, a}); else out.tri.insert(out.tri.end(), {ci, a, b});
      }
    }
  }
  if (volume(out) < 0) for (size_t t = 0; t < out.tri.size(); t += 3) std::swap(out.tri[t + 1], out.tri[t + 2]);
  return out;
}

}  // namespace facet
