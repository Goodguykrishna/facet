#include "gems.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>

#include "data.h"

namespace facet {
using manifold::Manifold;

std::string GemSpec::key() const {
  char b[256];
  std::snprintf(b, sizeof b, "%s|%s|%.3f|%.3f|%.2f|%s|%.2f|%.2f|%.2f|%.0f|%.2f|%s|%.3f", cut.c_str(), shape.c_str(), L, W, depth, stone.c_str(), table, crown, girdle, rows,
                culet, customKey.c_str(), shape == "taperedBaguette" ? taper : 0.0);
  return b;
}

const std::vector<CutStyle_>& cutStyles() {
  static const std::vector<CutStyle_> v = {
      //  key           label                depth table crown girdle rows culet faceted
      {"brilliant", "Brilliant (57)", 61.5, 57, 14.5, 2, 8, 0, true},
      {"single", "Single cut (17)", 58, 55, 13, 3, 8, 0, true},
      {"oldeuro", "Old European", 64, 42, 18, 3, 8, 6, true},
      {"portuguese", "Portuguese (16-fold)", 63, 50, 17, 3, 16, 0, true},
      {"twelve", "12-fold brilliant", 62, 54, 15, 3, 12, 0, true},
      {"step", "Step / emerald", 64, 64, 13, 2, 3, 0, true},
      {"step5", "Step, 5 rows", 66, 60, 14, 2, 5, 0, true},
      {"rose", "Rose cut", 35, 0, 0, 2, 2, 0, true},
      {"checker", "Checkerboard", 45, 0, 0, 2, 4, 0, true},
      {"bufftop", "Buff-top", 62, 0, 30, 3, 8, 0, true},
      {"briolette", "Briolette", 100, 0, 0, 0, 12, 0, true},
      {"cabochon", "Cabochon", 45, 0, 0, 0, 0, 0, false},
      {"cabflat", "Cabochon, flat top", 40, 55, 0, 0, 0, 0, false},
      {"doublecab", "Double cabochon", 60, 0, 0, 0, 0, 0, false},
      {"pearl", "Pearl / bead", 100, 0, 0, 0, 0, 0, false},
  };
  return v;
}
const CutStyle_& cutStyle(const std::string& k) {
  for (auto& c : cutStyles()) if (c.key == k) return c;
  return cutStyles().front();
}
std::string resolveCut(const std::string& cut, const std::string& shape) {
  if (cut.empty() || cut == "diamond") return gemShape(shape).step ? "step" : "brilliant";
  return cut;
}

// ---------- outlines ----------

static std::vector<V2> cutRect(double c) {
  return {{1, -1 + c}, {1, 1 - c}, {1 - c, 1}, {-1 + c, 1}, {-1, 1 - c}, {-1, -1 + c}, {-1 + c, -1}, {1 - c, -1}};
}
static std::vector<V2> fitBox(std::vector<V2> p) {
  double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
  for (auto& q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
  for (auto& q : p) q = {(q.x - (x0 + x1) / 2) / ((x1 - x0) / 2), (q.y - (y0 + y1) / 2) / ((y1 - y0) / 2)};
  return p;
}

std::vector<V2> gemOutline(const std::string& shape, double L, double Wd, int n, double taper) {
  const double a = Wd / 2, b = L / 2;
  std::vector<V2> p;
  if (shape == "marquise") {  // two circular arcs meeting in points at ±Y
    double R = (a * a + b * b) / (2 * a), th = std::asin(std::min(1.0, b / R));
    int m = n / 2;
    for (int i = 0; i < m; i++) { double t = -th + 2 * th * i / m; p.push_back({a - R + R * std::cos(t), R * std::sin(t)}); }
    for (int i = 0; i < m; i++) { double t = -th + 2 * th * i / m; p.push_back({-(a - R + R * std::cos(t)), -R * std::sin(t)}); }
    return p;
  }
  if (shape == "pear") {  // round end (r = W/2) at −Y, point at +Y, cosine flank (convex + tangent)
    double yc = -b + std::min(a, b);
    auto half = [&](double y) { return y <= yc ? std::sqrt(std::max(0.0, a * a - (y - yc) * (y - yc))) : a * std::cos(PI / 2 * (y - yc) / (b - yc)); };
    int m = n / 2;
    for (int i = 0; i <= m; i++) { double y = -b + 2 * b * i / m; p.push_back({half(y), y}); }
    for (int i = m - 1; i > 0; i--) { double y = -b + 2 * b * i / m; p.push_back({-half(y), y}); }
    return p;
  }
  // unit-box shapes, scaled to (a, b)
  if (shape == "princess") p = cutRect(0.06);
  else if (shape == "radiant") p = cutRect(0.24);
  else if (shape == "emerald") p = cutRect(0.36);
  else if (shape == "asscher" || shape == "octagon") p = cutRect(0.586);
  else if (shape == "baguette") p = cutRect(0.0001);
  else if (shape == "taperedBaguette") { const double r = std::clamp(taper, 0.1, 1.0); p = {{r, -1}, {1, 1}, {-1, 1}, {-r, -1}}; }
  else if (shape == "hexagon") p = {{1, -0.5}, {1, 0.5}, {0, 1}, {-1, 0.5}, {-1, -0.5}, {0, -1}};
  else if (shape == "triangle") p = {{1, -1}, {0, 1}, {-1, -1}};
  else if (shape == "kite") p = {{0, -1}, {1, 0.35}, {0, 1}, {-1, 0.35}};
  else if (shape == "shield") p = {{0, -1}, {1, -0.15}, {1, 0.65}, {0.65, 1}, {-0.65, 1}, {-1, 0.65}, {-1, -0.15}};
  else if (shape == "bullet") p = {{1, -1}, {1, 0.35}, {0, 1}, {-1, 0.35}, {-1, -1}};
  else if (shape == "coffin") p = {{0.5, -1}, {1, 0.5}, {0.55, 1}, {-0.55, 1}, {-1, 0.5}, {-0.5, -1}};
  else if (shape == "lozenge") p = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
  else if (shape == "trapezoid") p = {{1, -1}, {0.6, 1}, {-0.6, 1}, {-1, -1}};
  else if (shape == "pentagon") { for (int k = 0; k < 5; k++) { double t = (90 + 72 * k) * DEG; p.push_back({std::cos(t), std::sin(t)}); } p = fitBox(p); }
  else if (shape == "star") { for (int k = 0; k < 10; k++) { double t = (90 + 36 * k) * DEG, r = k % 2 ? 0.45 : 1; p.push_back({r * std::cos(t), r * std::sin(t)}); } p = fitBox(p); }
  else if (shape == "flower") { for (int i = 0; i < n; i++) { double t = 2 * PI * i / n, r = 0.78 + 0.22 * std::cos(6 * t); p.push_back({r * std::cos(t), r * std::sin(t)}); } p = fitBox(p); }
  else if (shape == "epaulette") p = {{1, -1}, {1, 0.2}, {0.25, 1}, {-1, 1}, {-1, -1}};
  else if (shape == "cushion") {
    for (int i = 0; i < n; i++) { double t = 2 * PI * i / n, c = std::cos(t), s = std::sin(t); p.push_back({std::copysign(std::sqrt(std::fabs(c)), c), std::copysign(std::sqrt(std::fabs(s)), s)}); }
  } else if (shape == "heart") {
    for (int i = 0; i < n; i++) {
      double t = 2 * PI * i / n - PI / 2, s = std::sin(t);
      p.push_back({16 * s * s * s, 13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t)});
    }
    p = fitBox(p);
  } else if (shape == "trillion") {
    V2 v[3];
    for (int k = 0; k < 3; k++) { double ang = (90 + 120 * k) * DEG; v[k] = {std::cos(ang), std::sin(ang)}; }
    for (int k = 0; k < 3; k++)
      for (int i = 0; i < 16; i++) {
        double t = i / 16.0, bulge = 0.16 * std::sin(PI * t);
        double x = v[k].x + (v[(k + 1) % 3].x - v[k].x) * t, y = v[k].y + (v[(k + 1) % 3].y - v[k].y) * t, r = std::hypot(x, y);
        p.push_back({x / r * (r + bulge), y / r * (r + bulge)});
      }
    p = fitBox(p);
  } else if (shape == "halfmoon") {
    for (int i = 0; i <= n / 2; i++) { double t = PI * i / (n / 2); p.push_back({std::cos(t), -1 + 2 * std::sin(t)}); }
  } else {  // round, oval
    for (int i = 0; i < n; i++) { double t = 2 * PI * i / n; p.push_back({std::cos(t), std::sin(t)}); }
  }
  for (auto& q : p) q = {q.x * a, q.y * b};
  return p;
}

/** Distance from origin to the outline along direction phi (outline star-shaped about origin). */
static double rayRadius(const std::vector<V2>& o, double phi) {
  double dx = std::cos(phi), dy = std::sin(phi), best = 0;
  for (size_t i = 0; i < o.size(); i++) {
    V2 a = o[i], b = o[(i + 1) % o.size()];
    double ex = b.x - a.x, ey = b.y - a.y, den = dx * ey - dy * ex;
    if (std::fabs(den) < 1e-12) continue;
    double t = (a.x * ey - a.y * ex) / den, s = (a.x * dy - a.y * dx) / den;
    if (t > 0 && s >= -1e-9 && s <= 1 + 1e-9) best = std::max(best, t);
  }
  return best;
}

/** Edges where two facets meet (and open edges): the lines a cutter would draw, not the triangulation.
    Pass a mesh whose facets are planar. */
static std::vector<uint32_t> facetEdges(const Mesh& m, double minDeg) {
  std::map<std::pair<uint32_t, uint32_t>, std::vector<V3>> sides;
  auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
  for (size_t t = 0; t < m.tri.size(); t += 3) {
    const uint32_t v[3] = {m.tri[t], m.tri[t + 1], m.tri[t + 2]};
    const V3 nrm = norm(cross(P(v[1]) - P(v[0]), P(v[2]) - P(v[0])));
    for (int k = 0; k < 3; k++) sides[{std::min(v[k], v[(k + 1) % 3]), std::max(v[k], v[(k + 1) % 3])}].push_back(nrm);
  }
  const double same = std::cos(minDeg * DEG);
  std::vector<uint32_t> out;
  for (auto& [e, ns] : sides)
    if (ns.size() != 2 || dot(ns[0], ns[1]) < same) out.insert(out.end(), {e.first, e.second});
  return out;
}

// ---------- faceted crowns/pavilions from facet planes (unit girdle radius) ----------
// The way a cutter defines a stone: every facet is a plane (angle + index), the stone is their intersection.
// Crown height, girdle and total depth are % of the girdle diameter; table % is measured across the flats
// of the table polygon. The angles follow from those: the brilliant defaults (table 57, crown 14.5, girdle 2,
// depth 61.5) give a crown of about 37.1° and a pavilion of about 42.0°, steeper than the 34.5° / 40.75°
// often quoted as ideal. Those defaults have not been checked against a cutter's reference stones.
struct Faceted { Mesh mesh; double top, bottom, g; double hc, rc, hp; std::vector<uint32_t> edges; };
static Faceted makeFaceted(int fold, double tablePct, double crownPct, double girdlePct, double depthPct, double culetPct, bool single, bool domeTop) {
  const double g = girdlePct / 50, hc = crownPct / 50, hp = std::max(0.2, depthPct / 50 - hc - g);
  const double apo = std::clamp(tablePct / 100, 0.2, 0.9), rc = apo / std::cos(PI / fold);
  const double top = g / 2 + hc, crownA = std::atan2(hc, std::max(0.05, 1 - rc)) / DEG, pavA = std::atan2(hp, 1) / DEG;
  Manifold m = Manifold::Cylinder(4, 1.0005, 1.0005, 128, true);
  auto cut = [&](V3 n, V3 through) { m = m.TrimByPlane(mv(-n), -dot(n, through)); };
  auto facet = [&](double az, double ang, bool up, V3 through) {
    double s = std::sin(ang * DEG), c = std::cos(ang * DEG);
    cut({s * std::cos(az * DEG), s * std::sin(az * DEG), up ? c : -c}, through);
  };
  auto rim = [](double az, double z) { return V3{std::cos(az * DEG), std::sin(az * DEG), z}; };
  const double step = 360.0 / fold;
  if (domeTop) {  // buff-top: smooth dome crown
    std::vector<V3> pts;
    for (int k = 0; k <= 8; k++) {
      double a = PI / 2 * k / 8, r = std::cos(a), z = g / 2 + hc * std::sin(a);
      for (int i = 0; i < 64; i++) pts.push_back({r * std::cos(2 * PI * i / 64), r * std::sin(2 * PI * i / 64), z});
    }
    for (int i = 0; i < 64; i++) pts.push_back({std::cos(2 * PI * i / 64), std::sin(2 * PI * i / 64), -10});
    m = m ^ hull(pts);
  } else {
    cut({0, 0, 1}, {0, 0, top});
    for (int k = 0; k < fold; k++) {
      double az = k * step;
      facet(az, crownA, true, rim(az, g / 2));  // bezel / kite
      if (!single) facet(az + step / 2, crownA * 0.64, true, {apo * std::cos((az + step / 2) * DEG), apo * std::sin((az + step / 2) * DEG), top});  // star
    }
    if (!single)
      for (int k = 0; k < fold * 2; k++) facet(k * step / 2 + step / 4, crownA + 6, true, rim(k * step / 2 + step / 4, g / 2));  // upper girdle
  }
  for (int k = 0; k < fold; k++) facet(k * step, pavA, false, rim(k * step, -g / 2));  // pavilion mains
  if (!single)
    for (int k = 0; k < fold * 2; k++) facet(k * step / 2 + step / 4, pavA + 1.05, false, rim(k * step / 2 + step / 4, -g / 2));  // lower girdle
  double bottom = -g / 2 - hp;
  if (culetPct > 0) { bottom += culetPct / 100 * std::tan(pavA * DEG); cut({0, 0, -1}, {0, 0, bottom}); }
  Mesh mesh = fromManifold(m);
  std::vector<uint32_t> edges = facetEdges(mesh, 0.5);  // every facet is exactly planar here
  return {std::move(mesh), top, bottom, g, hc, rc, hp, std::move(edges)};
}

static double rd(double v, double def) { return v > 0 ? v : def; }

static std::mutex cacheMu;

const GemTemplate& gemTemplate(const GemSpec& s) {
  static std::map<std::string, GemTemplate> cache;
  {
    std::lock_guard<std::mutex> lock(cacheMu);
    if (auto it = cache.find(s.key()); it != cache.end()) return it->second;
  }
  const std::string cut = resolveCut(s.cut, s.shape);
  const CutStyle_& cs = cutStyle(cut);
  GemTemplate t;
  t.outline = s.custom ? *s.custom : gemOutline(s.shape, s.L, s.W, 96, s.taper);
  double Wd = s.W, Ld = s.L;
  if (s.custom) {
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& q : t.outline) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    Wd = x1 - x0; Ld = y1 - y0;
  }
  const double depth = rd(s.depth, cs.depth), D = depth / 100 * Wd;  // Matrix convention: depth % of width
  const double table = rd(s.table, cs.table), crown = rd(s.crown, cs.crown), girdle = rd(s.girdle, cs.girdle), rows = rd(s.rows, cs.rows), culet = s.culet > 0 ? s.culet : cs.culet;
  auto ring = [&](double kx, double ky, double z) {
    std::vector<V3> r;
    for (auto& q : t.outline) r.push_back({q.x * kx, q.y * ky, z});
    return r;
  };
  auto warp = [&](const Faceted& f) {  // unit-circle stone → this outline (radial warp keeps every facet)
    const double zs = D / (f.top - f.bottom);
    Mesh m = f.mesh;
    for (size_t i = 0; i < m.pos.size(); i += 3) {
      double x = f.mesh.pos[i], y = f.mesh.pos[i + 1];
      double r = std::hypot(x, y) < 1e-9 ? 0 : rayRadius(t.outline, std::atan2(y, x));
      m.pos[i] = float(x * r); m.pos[i + 1] = float(y * r); m.pos[i + 2] = float(f.mesh.pos[i + 2] * zs);
    }
    t.girdle = f.g * zs; t.crown = (f.top - f.g / 2) * zs; t.pav = (-f.bottom - f.g / 2) * zs;
    return m;
  };
  static std::map<std::string, Faceted> facetCache;
  auto faceted = [&](int fold, bool single, bool dome) -> const Faceted& {
    char k[160];
    std::snprintf(k, sizeof k, "%d|%.2f|%.2f|%.2f|%.2f|%.2f|%d|%d", fold, table, crown, girdle, depth, culet, single, dome);
    std::lock_guard<std::mutex> lock(cacheMu);
    auto it = facetCache.find(k);
    if (it == facetCache.end()) it = facetCache.emplace(k, makeFaceted(fold, table, crown, girdle, depth, culet, single, dome)).first;
    return it->second;
  };

  if (cut == "pearl") {
    t.mesh = fromManifold(Manifold::Sphere(Wd / 2, 64));
    t.crown = t.pav = Wd / 2;
  } else if (cut == "cabochon" || cut == "cabflat" || cut == "doublecab") {
    std::vector<V3> pts;
    const bool flat = cut == "cabflat", dbl = cut == "doublecab";
    const double H = dbl ? D / 2 : D, cap = flat ? rd(s.table, cs.table) / 100 : 0;
    for (int k = 0; k <= 12; k++) {
      double a = PI / 2 * k / 12, sc = std::cos(a);
      if (flat && sc < cap) sc = cap;
      double z = std::max(1e-3, H * std::sin(std::acos(std::min(1.0, sc))));
      auto r = ring(sc, sc, z);
      pts.insert(pts.end(), r.begin(), r.end());
      if (dbl) { auto b = ring(sc, sc, -z); pts.insert(pts.end(), b.begin(), b.end()); }
    }
    if (!dbl) { auto base = ring(1, 1, 0); pts.insert(pts.end(), base.begin(), base.end()); }
    t.mesh = fromManifold(hull(pts));
    t.crown = H;
    t.pav = dbl ? H : 0;
  } else if (cut == "rose" || cut == "checker") {
    // flat back, faceted dome: rows of facets offset by half a facet (rose: triangles to a point; checker: many rows)
    std::vector<V3> pts;
    const int n = cut == "rose" ? 12 : 16, rws = std::max(1, int(rows));
    for (int i = 0; i < n * 2; i++) { double a = PI * i / n, r = rayRadius(t.outline, a); pts.push_back({std::cos(a) * r, std::sin(a) * r, 0}); }
    for (int k = 1; k <= rws; k++) {
      double f = double(k) / (rws + 1), sc = std::cos(f * PI / 2), z = D * std::sin(f * PI / 2);
      for (int i = 0; i < n; i++) {
        double a = 2 * PI * (i + 0.5 * (k % 2)) / n, r = rayRadius(t.outline, a);
        pts.push_back({std::cos(a) * r * sc, std::sin(a) * r * sc, z});
      }
    }
    pts.push_back({0, 0, D});
    t.mesh = fromManifold(hull(pts));
    t.crown = D;
  } else if (cut == "briolette") {
    // all-round faceted drop, long axis along Y
    std::vector<V3> pts;
    const int n = std::max(6, int(rows)), seg = 9;
    for (int k = 0; k <= seg; k++) {
      double v = double(k) / seg, y = -Ld / 2 + Ld * v, r = Wd / 2 * std::sin(PI * std::pow(v, 0.75)) * (v < 0.999 ? 1 : 0);
      for (int i = 0; i < n; i++) {
        double a = 2 * PI * (i + 0.5 * (k % 2)) / n;
        pts.push_back({r * std::cos(a), y, r * std::sin(a)});
      }
    }
    t.mesh = fromManifold(hull(pts));
    t.crown = t.pav = Wd / 2;
  } else if (cut == "step" || cut == "step5") {
    // step cut on any outline (concave shapes too): rows of parallel facets, lofted ring by ring
    t.girdle = girdle / 100 * Wd;
    t.crown = crown / 100 * Wd;
    t.pav = std::max(0.2, D - t.girdle - t.crown);
    const double gz = t.girdle / 2, kt = std::clamp(table / 100, 0.3, 0.92);
    const int n = std::max(1, int(rows));
    std::vector<std::vector<V3>> rings;
    for (int i = n; i >= 0; i--) {  // table down to girdle
      double f = double(i) / n, k = lerp(1, kt, std::pow(f, 0.85));
      rings.push_back(ring(k, k, gz + t.crown * f));
    }
    rings.push_back(ring(1, 1, -gz));
    const double keelX = Ld >= Wd ? 0.06 : 0.3, keelY = Ld >= Wd ? 0.3 : 0.06;
    for (int i = 1; i <= n; i++) {
      double f = double(i) / n;
      rings.push_back(ring(lerp(1, keelX, std::pow(f, 0.8)), lerp(1, keelY, std::pow(f, 0.8)), -gz - t.pav * f));
    }
    t.mesh = fromManifold(toManifold(loft(rings, false)));
  } else {
    // brilliant family: brilliant, single, old European, Portuguese, 12-fold, buff-top
    int fold = cut == "single" ? 8 : int(rd(s.rows, cs.rows));
    if (fold < 6) fold = 8;
    const Faceted& f = faceted(fold, cut == "single", cut == "bufftop");
    t.mesh = warp(f);
    t.edges = f.edges;  // the warp keeps vertex order, so the facet layout carries over
    if (!s.custom && s.shape == "round" && Ld == Wd) {  // fancy outlines: the angle changes around the stone
      const double zs = D / (f.top - f.bottom), r = Wd / 2;
      if (cut != "bufftop") t.crownAngle = std::atan2(f.hc * zs, (1 - f.rc) * r) / DEG;
      t.pavilionAngle = std::atan2(f.hp * zs, r) / DEG;
    }
  }
  if (t.edges.empty() && cutStyle(cut).faceted) t.edges = facetEdges(t.mesh, cut == "step" || cut == "step5" ? 5 : 1);  // step rings on curved outlines bend slightly
  t.volume = volume(t.mesh);
  t.carat = t.volume / 1000 * stone(s.stone).density / 0.2;
  std::lock_guard<std::mutex> lock(cacheMu);
  return cache.emplace(s.key(), std::move(t)).first->second;
}

const Mesh& gemCutter(const GemSpec& s, CutStyle style, double up, double hole, double clear, double holeRatio) {
  static std::map<std::string, Mesh> cache;
  char k[80];
  std::snprintf(k, sizeof k, "|%d|%.3f|%.3f|%.3f|%.3f", int(style), up, hole, clear, holeRatio);
  const std::string key = s.key() + k;
  {
    std::lock_guard<std::mutex> lock(cacheMu);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
  }
  const GemTemplate& t = gemTemplate(s);
  auto ring = [&](double kk, double z) {
    std::vector<V3> r;
    for (auto& q : t.outline) r.push_back({q.x * kk * clear, q.y * kk * clear, z});
    return r;
  };
  const double gz = t.girdle / 2;
  std::vector<V3> pts;
  if (style == CutStyle::Open) {
    for (auto r : {ring(1, up), ring(1, -gz)}) pts.insert(pts.end(), r.begin(), r.end());
  } else {
    for (size_t i = 0; i < t.mesh.pos.size(); i += 3) {
      float z = t.mesh.pos[i + 2];
      pts.push_back({t.mesh.pos[i] * clear, t.mesh.pos[i + 1] * clear, z > 0 ? z * 1.03 : z});
    }
  }
  // the open seat widens toward the culet (room for the culet in the metal below); a hugging cut is the stone itself,
  // so the prongs and walls of a setting are only cut where the stone really is
  if (style == CutStyle::Open && t.pav > 0) { auto cone = ring(0.32, -gz - t.pav * 0.92); pts.insert(pts.end(), cone.begin(), cone.end()); }
  Manifold body = hull(pts);
  if (hole > 0 && t.pav > 0) {
    auto a = ring(holeRatio, -gz - t.pav * 0.5), b = ring(holeRatio, -gz - t.pav - hole);
    a.insert(a.end(), b.begin(), b.end());
    body = body + hull(a);
  }
  Mesh m = fromManifold(body);
  std::lock_guard<std::mutex> lock(cacheMu);
  return cache.emplace(key, std::move(m)).first->second;
}

}  // namespace facet
