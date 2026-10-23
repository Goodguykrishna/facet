#include "render/Tracer.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <thread>

#include "core/data.h"

namespace facet::render {

// ---------------------------------------------------------------- small float vector maths

namespace {
struct F3 {
  float x = 0, y = 0, z = 0;
  F3() = default;
  F3(float a, float b, float c) : x(a), y(b), z(c) {}
  F3 operator+(F3 o) const { return {x + o.x, y + o.y, z + o.z}; }
  F3 operator-(F3 o) const { return {x - o.x, y - o.y, z - o.z}; }
  F3 operator*(float k) const { return {x * k, y * k, z * k}; }
  F3 operator*(F3 o) const { return {x * o.x, y * o.y, z * o.z}; }
  F3 operator-() const { return {-x, -y, -z}; }
  float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
inline float dot(F3 a, F3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline F3 cross(F3 a, F3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline F3 normalize(F3 a) { float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1 / l) : F3{0, 0, 1}; }
inline F3 fmin3(F3 a, F3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline F3 fmax3(F3 a, F3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline F3 f3(const V3& v) { return {float(v.x), float(v.y), float(v.z)}; }
inline F3 reflect(F3 d, F3 n) { return d - n * (2 * dot(d, n)); }
inline F3 lin(unsigned rgb) {  // sRGB byte colour → linear
  auto c = [](unsigned v) { float s = v / 255.f; return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f); };
  return {c((rgb >> 16) & 255), c((rgb >> 8) & 255), c(rgb & 255)};
}

struct Rng {  // PCG32
  uint64_t state;
  explicit Rng(uint64_t seed) : state(seed * 6364136223846793005ULL + 1442695040888963407ULL) { next(); }
  uint32_t next() {
    uint64_t old = state;
    state = old * 6364136223846793005ULL + 1442695040888963407ULL;
    uint32_t xs = uint32_t(((old >> 18u) ^ old) >> 27u), rot = uint32_t(old >> 59u);
    return (xs >> rot) | (xs << ((-rot) & 31));
  }
  float uni() { return (next() >> 8) * (1.f / 16777216.f); }
};
}  // namespace

// ---------------------------------------------------------------- scene: triangles, materials, BVH

struct Material {
  enum Kind { Metal, Stone } kind;
  F3 color;            // metal: F0 (reflectance at normal incidence); stone: transmitted colour per reference length
  float roughness = 0.035f;
  float ior = 1.5f, dispersion = 0;  // stone (dispersion = n(B line) − n(G line), e.g. diamond 0.044)
  bool absorbs = false;
};
struct Tri {
  F3 v0, e1, e2;  // vertex 0 and the two edges
  F3 n0, n1, n2;  // shading normals (metal: smoothed within a crease angle; stones: flat facets)
  uint32_t mat;
};
struct Node {
  F3 lo, hi;
  uint32_t left;   // inner: first child (second = left + 1); leaf: first triangle
  uint32_t count;  // 0 = inner
};

class Scene {
 public:
  std::vector<Tri> tris;
  std::vector<Material> mats;
  std::vector<Node> nodes;
  F3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
};

size_t triangleCount(const Scene& s) { return s.tris.size(); }

// smooth normals across a crease angle, matched by position (meshes repeat vertices along seams)
static std::vector<F3> creaseNormals(const std::vector<F3>& p, const std::vector<uint32_t>& t, float creaseDeg) {
  const size_t nt = t.size() / 3;
  std::vector<F3> fn(nt);
  for (size_t i = 0; i < nt; i++) fn[i] = normalize(cross(p[t[3 * i + 1]] - p[t[3 * i]], p[t[3 * i + 2]] - p[t[3 * i]]));
  auto key = [](F3 v) { return std::make_tuple(std::lround(v.x * 1e4f), std::lround(v.y * 1e4f), std::lround(v.z * 1e4f)); };
  std::map<std::tuple<long, long, long>, std::vector<uint32_t>> at;  // position → faces touching it
  for (size_t i = 0; i < nt; i++) for (int k = 0; k < 3; k++) at[key(p[t[3 * i + k]])].push_back(uint32_t(i));
  const float cosC = std::cos(creaseDeg * 3.14159265f / 180);
  std::vector<F3> out(t.size());
  for (size_t i = 0; i < nt; i++)
    for (int k = 0; k < 3; k++) {
      F3 sum{0, 0, 0};
      for (uint32_t f : at[key(p[t[3 * i + k]])]) if (dot(fn[f], fn[i]) >= cosC) sum = sum + fn[f];
      out[3 * i + k] = normalize(sum);
    }
  return out;
}

static void addMesh(Scene& sc, const Mesh& m, const Frame& f, uint32_t mat, bool smooth) {
  std::vector<F3> p(m.pos.size() / 3);
  for (size_t i = 0; i < p.size(); i++) p[i] = f3(f.apply({m.pos[3 * i], m.pos[3 * i + 1], m.pos[3 * i + 2]}));
  std::vector<F3> n;
  if (smooth) n = creaseNormals(p, m.tri, 34);
  for (size_t i = 0; i + 2 < m.tri.size(); i += 3) {
    F3 a = p[m.tri[i]], b = p[m.tri[i + 1]], c = p[m.tri[i + 2]];
    F3 fnrm = normalize(cross(b - a, c - a));
    Tri t{a, b - a, c - a, smooth ? n[i] : fnrm, smooth ? n[i + 1] : fnrm, smooth ? n[i + 2] : fnrm, mat};
    sc.tris.push_back(t);
    sc.lo = fmin3(sc.lo, fmin3(a, fmin3(b, c)));
    sc.hi = fmax3(sc.hi, fmax3(a, fmax3(b, c)));
  }
}

static void buildBvh(Scene& sc) {
  const size_t n = sc.tris.size();
  std::vector<F3> cen(n), blo(n), bhi(n);
  for (size_t i = 0; i < n; i++) {
    const Tri& t = sc.tris[i];
    F3 a = t.v0, b = t.v0 + t.e1, c = t.v0 + t.e2;
    blo[i] = fmin3(a, fmin3(b, c));
    bhi[i] = fmax3(a, fmax3(b, c));
    cen[i] = (blo[i] + bhi[i]) * 0.5f;
  }
  std::vector<uint32_t> idx(n);
  for (size_t i = 0; i < n; i++) idx[i] = uint32_t(i);
  sc.nodes.clear();
  sc.nodes.reserve(2 * n + 1);
  sc.nodes.push_back({});
  struct Job { uint32_t node, first, count; };
  std::vector<Job> stack{{0, 0, uint32_t(n)}};
  while (!stack.empty()) {
    Job j = stack.back();
    stack.pop_back();
    F3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f}, clo = lo, chi = hi;
    for (uint32_t i = j.first; i < j.first + j.count; i++) {
      lo = fmin3(lo, blo[idx[i]]); hi = fmax3(hi, bhi[idx[i]]);
      clo = fmin3(clo, cen[idx[i]]); chi = fmax3(chi, cen[idx[i]]);
    }
    Node& nd = sc.nodes[j.node];
    nd.lo = lo;
    nd.hi = hi;
    if (j.count <= 4) { nd.left = j.first; nd.count = j.count; continue; }
    // binned SAH over the widest centroid axis
    int axis = 0;
    F3 ext = chi - clo;
    if (ext.y > ext.x) axis = 1;
    if (ext.z > ext[axis]) axis = 2;
    const float a0 = clo[axis], span = ext[axis];
    uint32_t mid = j.first + j.count / 2;
    if (span > 1e-9f) {
      constexpr int B = 12;
      struct Bin { F3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f}; uint32_t n = 0; } bins[B];
      for (uint32_t i = j.first; i < j.first + j.count; i++) {
        int b = std::min(B - 1, int((cen[idx[i]][axis] - a0) / span * B));
        bins[b].n++;
        bins[b].lo = fmin3(bins[b].lo, blo[idx[i]]);
        bins[b].hi = fmax3(bins[b].hi, bhi[idx[i]]);
      }
      auto area = [](F3 l, F3 h) { F3 d = h - l; return d.x < 0 ? 0.f : 2 * (d.x * d.y + d.y * d.z + d.z * d.x); };
      float best = 1e30f;
      int split = -1;
      for (int s = 1; s < B; s++) {
        F3 l1{1e30f, 1e30f, 1e30f}, h1{-1e30f, -1e30f, -1e30f}, l2 = l1, h2 = h1;
        uint32_t n1 = 0, n2 = 0;
        for (int b = 0; b < s; b++) if (bins[b].n) { l1 = fmin3(l1, bins[b].lo); h1 = fmax3(h1, bins[b].hi); n1 += bins[b].n; }
        for (int b = s; b < B; b++) if (bins[b].n) { l2 = fmin3(l2, bins[b].lo); h2 = fmax3(h2, bins[b].hi); n2 += bins[b].n; }
        if (!n1 || !n2) continue;
        float cost = area(l1, h1) * n1 + area(l2, h2) * n2;
        if (cost < best) { best = cost; split = s; }
      }
      if (split > 0) {
        auto it = std::partition(idx.begin() + j.first, idx.begin() + j.first + j.count, [&](uint32_t t) {
          return std::min(B - 1, int((cen[t][axis] - a0) / span * B)) < split;
        });
        mid = uint32_t(it - idx.begin());
      }
    }
    if (mid == j.first || mid == j.first + j.count) {  // degenerate: split by index along the axis
      std::nth_element(idx.begin() + j.first, idx.begin() + j.first + j.count / 2, idx.begin() + j.first + j.count,
                       [&](uint32_t a, uint32_t b) { return cen[a][axis] < cen[b][axis]; });
      mid = j.first + j.count / 2;
    }
    const uint32_t l = uint32_t(sc.nodes.size());
    sc.nodes.push_back({});
    sc.nodes.push_back({});
    sc.nodes[j.node].left = l;
    sc.nodes[j.node].count = 0;
    stack.push_back({l, j.first, mid - j.first});
    stack.push_back({l + 1, mid, j.first + j.count - mid});
  }
  std::vector<Tri> ordered(n);
  for (size_t i = 0; i < n; i++) ordered[i] = sc.tris[idx[i]];
  sc.tris.swap(ordered);
}

std::shared_ptr<const Scene> buildScene(const Result& r, bool withTools, const Look& look) {
  auto sc = std::make_shared<Scene>();
  std::map<std::string, uint32_t> matOf;
  auto material = [&](const Part& p) {
    const std::string key = (p.role == Part::Gem ? "s:" : p.role == Part::Tool ? "t:" : "m:") + p.material;
    if (auto it = matOf.find(key); it != matOf.end()) return it->second;
    Material m{};
    if (p.role == Part::Gem) {
      const Stone& s = stone(look.stone.empty() ? p.material : look.stone);
      m.kind = Material::Stone;
      m.ior = float(s.ior);
      m.dispersion = float(s.disp);
      m.color = lin(s.color);
      m.absorbs = (s.color & 0xffffff) != 0xffffff;  // colourless stones (diamond, moissanite, CZ…) stay clear
    } else if (p.role == Part::Tool) {
      m.kind = Material::Metal;
      m.color = F3{0.8f, 0.14f, 0.1f};
      m.roughness = 0.18f;
    } else {
      m.kind = Material::Metal;
      const std::string mk = look.metal.empty() || p.material == "wax" ? p.material : look.metal;
      m.color = lin(metal(mk).color);
      m.roughness = mk == "wax" ? 0.45f : look.metalRoughness >= 0 ? look.metalRoughness : 0.035f;
    }
    sc->mats.push_back(m);
    return matOf[key] = uint32_t(sc->mats.size() - 1);
  };
  for (const Part& p : r.parts) {
    if (p.role == Part::Metal || (withTools && p.role == Part::Tool)) addMesh(*sc, p.mesh, Frame{}, material(p), true);
    else if (p.role == Part::Gem) for (const Frame& f : p.frames) addMesh(*sc, p.mesh, f, material(p), false);
  }
  if (!sc->tris.empty()) buildBvh(*sc);
  return sc;
}

// ---------------------------------------------------------------- ray / scene intersection

struct Hit { float t = 1e30f, u = 0, v = 0; uint32_t tri = ~0u; };

static bool hitBox(const Node& n, F3 o, F3 inv, float tmax) {
  float t0 = 0, t1 = tmax;
  for (int a = 0; a < 3; a++) {
    float lo = (n.lo[a] - o[a]) * inv[a], hi = (n.hi[a] - o[a]) * inv[a];
    if (lo > hi) std::swap(lo, hi);
    t0 = std::max(t0, lo);
    t1 = std::min(t1, hi);
    if (t0 > t1) return false;
  }
  return true;
}

static Hit intersect(const Scene& sc, F3 o, F3 d) {
  Hit h;
  if (sc.nodes.empty()) return h;
  const F3 inv{1 / (std::fabs(d.x) > 1e-12f ? d.x : 1e-12f), 1 / (std::fabs(d.y) > 1e-12f ? d.y : 1e-12f), 1 / (std::fabs(d.z) > 1e-12f ? d.z : 1e-12f)};
  uint32_t stack[64];
  int sp = 0;
  stack[sp++] = 0;
  while (sp) {
    const Node& n = sc.nodes[stack[--sp]];
    if (!hitBox(n, o, inv, h.t)) continue;
    if (n.count) {
      for (uint32_t i = n.left; i < n.left + n.count; i++) {  // Möller–Trumbore
        const Tri& t = sc.tris[i];
        F3 p = cross(d, t.e2);
        float det = dot(t.e1, p);
        if (std::fabs(det) < 1e-12f) continue;
        float id = 1 / det;
        F3 s = o - t.v0;
        float u = dot(s, p) * id;
        if (u < 0 || u > 1) continue;
        F3 q = cross(s, t.e1);
        float v = dot(d, q) * id;
        if (v < 0 || u + v > 1) continue;
        float tt = dot(t.e2, q) * id;
        if (tt > 1e-5f && tt < h.t) { h.t = tt; h.u = u; h.v = v; h.tri = i; }
      }
    } else if (sp < 62) {
      stack[sp++] = n.left;
      stack[sp++] = n.left + 1;
    }
  }
  return h;
}

// ---------------------------------------------------------------- studio lighting

// A soft box: a bright rectangle on the sphere around the piece, given by its direction and angular half-size.
struct Box { F3 dir; float halfA, halfB, radiance; F3 tint; };

static F3 environment(F3 d, Studio st) {
  // base: a gentle vertical gradient (ceiling brighter than floor) and dark cards that give metal and facets contrast
  float up = d.z * 0.5f + 0.5f;
  F3 base;
  if (st == Studio::Black) base = F3{0.006f, 0.006f, 0.007f} + F3{0.02f, 0.02f, 0.022f} * up;
  else if (st == Studio::Warm) base = F3{0.035f, 0.028f, 0.022f} + F3{0.10f, 0.085f, 0.07f} * up * up;
  else base = F3{0.025f, 0.025f, 0.028f} + F3{0.09f, 0.09f, 0.095f} * up * up;  // dark surroundings = contrast in metal and facets
  static const Box white[] = {{normalize({0.0f, -0.3f, 1.0f}), 0.55f, 0.42f, 9.0f, {1, 1, 1}},       // overhead
                              {normalize({-1.0f, -0.4f, 0.35f}), 0.16f, 0.6f, 7.0f, {1, 1, 1}},      // left strip
                              {normalize({1.0f, -0.25f, 0.30f}), 0.16f, 0.6f, 6.0f, {1, 1, 1}},      // right strip
                              {normalize({0.15f, -1.0f, 0.15f}), 0.40f, 0.20f, 3.5f, {1, 1, 1}},     // front fill
                              {normalize({-0.4f, 1.0f, 0.55f}), 0.30f, 0.25f, 5.0f, {1, 1, 1}}};     // back rim
  static const Box warm[] = {{normalize({0.0f, -0.3f, 1.0f}), 0.55f, 0.42f, 8.0f, {1.0f, 0.93f, 0.82f}},
                             {normalize({-1.0f, -0.4f, 0.35f}), 0.16f, 0.6f, 6.0f, {1.0f, 0.88f, 0.72f}},
                             {normalize({1.0f, -0.25f, 0.30f}), 0.16f, 0.6f, 5.0f, {0.95f, 0.95f, 1.0f}},
                             {normalize({-0.4f, 1.0f, 0.55f}), 0.30f, 0.25f, 4.0f, {1.0f, 0.9f, 0.8f}}};
  const Box* boxes = st == Studio::Warm ? warm : white;
  const int nb = st == Studio::Warm ? 4 : 5;
  F3 l = base;
  for (int i = 0; i < nb; i++) {
    const Box& b = boxes[i];
    F3 ax = normalize(cross(std::fabs(b.dir.z) > 0.9f ? F3{1, 0, 0} : F3{0, 0, 1}, b.dir)), ay = cross(b.dir, ax);
    float c = dot(d, b.dir);
    if (c <= 0) continue;
    float a = std::atan2(dot(d, ax), c), bb = std::atan2(dot(d, ay), c);
    // soft edges: full inside the box, falling off over a few degrees
    auto edge = [](float v, float h) { float e = 0.06f; return std::clamp((h - std::fabs(v)) / e + 0.5f, 0.f, 1.f); };
    float w = edge(a, b.halfA) * edge(bb, b.halfB);
    if (w > 0) l = l + b.tint * (b.radiance * (st == Studio::Black ? 1.6f : 1.0f) * w);
  }
  return l;
}

static F3 background(F3 d, Studio st) {  // what the camera sees behind the piece (a sweep), not what lights it
  float up = std::clamp(d.z * 0.5f + 0.5f, 0.f, 1.f);
  if (st == Studio::Black) return F3{0.004f, 0.004f, 0.005f} + F3{0.012f, 0.012f, 0.014f} * up;
  if (st == Studio::Warm) return F3{0.42f, 0.36f, 0.30f} + F3{0.20f, 0.17f, 0.14f} * up;
  return F3{0.78f, 0.78f, 0.79f} + F3{0.14f, 0.14f, 0.14f} * up;
}

// ---------------------------------------------------------------- materials

static float fresnelDielectric(float cosI, float eta) {  // eta = n_i / n_t
  float sin2T = eta * eta * std::max(0.f, 1 - cosI * cosI);
  if (sin2T >= 1) return 1;
  float cosT = std::sqrt(1 - sin2T);
  float rs = (eta * cosI - cosT) / (eta * cosI + cosT), rp = (cosI - eta * cosT) / (cosI + eta * cosT);
  return 0.5f * (rs * rs + rp * rp);
}

static F3 radiance(const Scene& sc, F3 o, F3 d, const Settings& s, Rng& rng, bool* hitPiece = nullptr) {
  F3 L{0, 0, 0}, T{1, 1, 1};
  int channel = -1;          // after the first dispersive stone: this path carries one colour (×3 to stay unbiased)
  bool insideStone = false;
  for (int depth = 0; depth < s.maxDepth; depth++) {
    Hit h = intersect(sc, o, d);
    if (h.tri == ~0u) {
      if (depth == 0 && s.transparent) break;  // icons: nothing behind the piece
      L = L + T * (depth == 0 ? background(d, s.studio) : environment(d, s.studio));
      break;
    }
    if (depth == 0 && hitPiece) *hitPiece = true;
    const Tri& t = sc.tris[h.tri];
    const Material& m = sc.mats[t.mat];
    F3 p = o + d * h.t;
    F3 ng = normalize(cross(t.e1, t.e2));
    F3 ns = normalize(t.n0 * (1 - h.u - h.v) + t.n1 * h.u + t.n2 * h.v);
    if (dot(ns, ng) < 0) ns = -ns;
    if (m.kind == Material::Metal) {
      if (dot(d, ng) > 0) { ng = -ng; ns = -ns; }  // seen from inside (thin parts, cut seats)
      F3 wo = -d;
      // GGX microfacet normal around the shading normal
      float a = m.roughness * m.roughness, u1 = rng.uni(), u2 = rng.uni();
      float cosT = std::sqrt((1 - u1) / (1 + (a * a - 1) * u1)), sinT = std::sqrt(std::max(0.f, 1 - cosT * cosT)), ph = 6.2831853f * u2;
      F3 tx = normalize(cross(std::fabs(ns.z) > 0.9f ? F3{1, 0, 0} : F3{0, 0, 1}, ns)), ty = cross(ns, tx);
      F3 hm = normalize(tx * (sinT * std::cos(ph)) + ty * (sinT * std::sin(ph)) + ns * cosT);
      F3 wi = reflect(d, hm);
      float ni = dot(ns, wi), no = dot(ns, wo), nh = dot(ns, hm), ih = dot(wi, hm);
      if (ni <= 0 || dot(wi, ng) <= 0) break;
      auto g1 = [a](float c) { float k = a / 2; return c / (c * (1 - k) + k); };
      float G = g1(ni) * g1(std::max(no, 1e-4f));
      F3 F = m.color + (F3{1, 1, 1} - m.color) * std::pow(1 - std::max(0.f, ih), 5.f);
      T = T * F * std::min(4.f, G * ih / std::max(1e-4f, ni * nh));
      o = p + ng * 1e-4f;
      d = wi;
    } else {
      // dispersion: the first time a path meets a stone it commits to one colour channel
      float ior = m.ior;
      if (m.dispersion > 0) {
        if (channel < 0) {
          channel = std::min(2, int(rng.uni() * 3));
          T = F3{channel == 0 ? T.x * 3 : 0, channel == 1 ? T.y * 3 : 0, channel == 2 ? T.z * 3 : 0};
        }
        // Cauchy fit through the stone's index and its B−G dispersion: red bends least, blue most
        const float B = m.dispersion / (1 / (0.4308f * 0.4308f) - 1 / (0.6867f * 0.6867f)), A = m.ior - B / (0.5893f * 0.5893f);
        const float lambda = channel == 0 ? 0.61f : channel == 1 ? 0.55f : 0.465f;
        ior = A + B / (lambda * lambda);
      }
      const bool entering = dot(d, ng) < 0;
      F3 n = entering ? ng : -ng;
      if (insideStone && m.absorbs) {  // Beer–Lambert: colour deepens with the path length inside the stone
        F3 k{-std::log(std::max(m.color.x, 0.02f)), -std::log(std::max(m.color.y, 0.02f)), -std::log(std::max(m.color.z, 0.02f))};
        float dist = h.t / 2.0f;  // reference length 2 mm
        T = T * F3{std::exp(-k.x * dist), std::exp(-k.y * dist), std::exp(-k.z * dist)};
      }
      float eta = entering ? 1 / ior : ior, cosI = -dot(d, n);
      float F = fresnelDielectric(cosI, eta);
      if (rng.uni() < F) {
        d = reflect(d, n);
        o = p + n * 1e-4f;
      } else {
        float k = 1 - eta * eta * (1 - cosI * cosI);
        d = normalize(d * eta + n * (eta * cosI - std::sqrt(std::max(0.f, k))));
        o = p - n * 1e-4f;
        insideStone = entering;
      }
    }
    if (depth > 6) {  // Russian roulette keeps deep paths unbiased and cheap
      float q = std::min(0.95f, std::max(T.x, std::max(T.y, T.z)));
      if (rng.uni() > q) break;
      T = T * (1 / q);
    }
  }
  return L;
}

bool tracePass(const Scene& sc, const Settings& s, int pass, std::vector<float>& accum, const std::atomic<bool>& cancel, std::vector<float>* coverage) {
  const int W = s.width, H = s.height;
  if (int(accum.size()) != W * H * 3) accum.assign(size_t(W) * H * 3, 0.f);
  if (coverage && int(coverage->size()) != W * H) coverage->assign(size_t(W) * H, 0.f);
  const F3 eye = f3(s.eye), fwd = normalize(f3(s.target) - eye);
  const F3 right = normalize(cross(fwd, f3(s.up))), up = cross(right, fwd);
  const float th = std::tan(float(s.fovY) * 3.14159265f / 360), tw = th * W / float(H);
  std::atomic<int> nextRow{0};
  auto work = [&] {
    for (int y; (y = nextRow.fetch_add(1)) < H;) {
      if (cancel.load(std::memory_order_relaxed)) return;
      Rng rng(uint64_t(pass) * 0x9E3779B97F4A7C15ULL + uint64_t(y) * 1315423911ULL + 7);
      for (int x = 0; x < W; x++) {
        float px = (2 * (x + rng.uni()) / W - 1) * tw, py = (1 - 2 * (y + rng.uni()) / H) * th;
        F3 d = normalize(fwd + right * px + up * py);
        bool hit = false;
        F3 c = radiance(sc, eye, d, s, rng, &hit);
        if (coverage && hit) (*coverage)[size_t(y) * W + x] += 1;
        if (!std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z)) continue;  // never let one bad sample poison a pixel
        float* a = &accum[(size_t(y) * W + x) * 3];
        a[0] += std::min(c.x, 50.f); a[1] += std::min(c.y, 50.f); a[2] += std::min(c.z, 50.f);  // clamp fireflies
      }
    }
  };
  const unsigned nt = std::max(1u, std::thread::hardware_concurrency());
  std::vector<std::thread> pool;
  for (unsigned i = 0; i < nt; i++) pool.emplace_back(work);
  for (auto& t : pool) t.join();
  return !cancel.load();
}

void toneMap(const std::vector<float>& accum, int passes, const Settings& s, std::vector<uint8_t>& rgb) {
  const size_t n = accum.size() / 3;
  rgb.resize(n * 3);
  const float k = std::pow(2.f, float(s.exposure)) / std::max(1, passes);
  auto aces = [](float x) { return std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.f, 1.f); };
  auto srgb = [](float v) { return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f; };
  for (size_t i = 0; i < n * 3; i++) rgb[i] = uint8_t(std::clamp(srgb(aces(accum[i] * k)) * 255.f + 0.5f, 0.f, 255.f));
}

}  // namespace facet::render
