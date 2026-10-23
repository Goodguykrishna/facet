// Facet's command icons: each one is a small scene built by Facet's own builders (a real head on a real gem, a real
// shank on a ring rail…) and rendered by Facet's own path tracer with a transparent background. Run
//   Facet --icons src/app/icons3d
// to regenerate them after a builder's look changes. Curves are shown as thin gold wire, cutters as red tools.
#include <QDir>
#include <QImage>
#include <QPainter>
#include <atomic>
#include <cmath>
#include <cstdio>

#include "core/graph.h"
#include "render/Tracer.h"

using namespace facet;

namespace {
using S = std::string;
Node mk(S id, S type, std::map<S, Value> over = {}) {
  Node n{id, type, id, true, builder(type)->defaults};
  for (auto& [k, v] : over) n.p[k] = v;
  return n;
}
struct Icon {
  S key;
  std::vector<Node> nodes;
  bool tools = false;
  V3 view{1.0, -1.35, 0.95};  // where the camera looks from
};

QImage renderIcon(const Icon& ic, int size, int passes) {
  Graph g;
  const Result r = g.evaluate(ic.nodes);
  // satin, not mirror polish: a polished piece in a white studio breaks into bright specks at button size
  auto scene = render::buildScene(r, ic.tools, {"", "", 0.3f});
  if (render::triangleCount(*scene) == 0) return {};
  // frame everything that is drawn (metal, stones, tools)
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  auto grow = [&](V3 p) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; };
  for (auto& p : r.parts) {
    if (p.role == Part::Line || (p.role == Part::Tool && !ic.tools)) continue;
    for (auto& f : p.role == Part::Gem ? p.frames : std::vector<Frame>{Frame{}})
      for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) grow(f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}));
  }
  const V3 c = (lo + hi) * 0.5;
  const double radius = std::max(0.5, len(hi - lo) / 2);
  render::Settings s;
  s.width = s.height = size;
  s.samples = passes;
  s.transparent = true;
  s.studio = render::Studio::White;
  s.fovY = 26;
  s.exposure = 0.9;  // icons sit on a dark ribbon: brighter than a product shot
  s.eye = c + norm(ic.view) * (radius / std::sin(s.fovY * PI / 360) * 1.04);
  s.target = c;
  std::vector<float> acc, cov;
  std::atomic<bool> cancel{false};
  for (int p = 0; p < passes; p++) render::tracePass(*scene, s, p, acc, cancel, &cov);
  QImage img(size, size, QImage::Format_ARGB32);
  const float k = std::pow(2.f, float(s.exposure));
  auto aces = [](float x) { return std::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.f, 1.f); };
  auto srgb = [](float v) { return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f; };
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      const size_t i = size_t(y) * size + x;
      const float hits = cov[i];
      if (hits <= 0) { img.setPixel(x, y, 0); continue; }
      // average over the samples that hit the piece (the miss samples carry no light), then its coverage as alpha
      auto ch = [&](int c3) { return int(std::clamp(srgb(aces(acc[i * 3 + c3] / hits * k)) * 255.f + 0.5f, 0.f, 255.f)); };
      const int a = int(std::clamp(hits / passes * 255.f + 0.5f, 0.f, 255.f));
      img.setPixel(x, y, qRgba(ch(0), ch(1), ch(2), a));
    }
  return img;
}

std::vector<Icon> icons() {
  auto wire = [](S curve, double d = 1.7) { return mk("w", "pipe", {{"curve", curve}, {"d0", d}, {"d1", d}}); };  // thick enough to read at 24 px
  const S top = "top";
  std::vector<Icon> v;
  // ---- curves: thin gold wire in the shape the tool draws
  v.push_back({"line", {mk("c", "drawnCurve", {{"points", S("0 0 0; 14 8 0")}, {"style", S("poly")}}), wire("c")}});
  v.push_back({"polyline", {mk("c", "drawnCurve", {{"points", S("0 0 0; 5 9 0; 10 2 0; 15 10 0")}, {"style", S("poly")}}), wire("c")}});
  v.push_back({"drawnCurve", {mk("c", "drawnCurve", {{"points", S("0 0 0; 5 8 0; 10 1 0; 15 9 0")}}), wire("c")}});
  v.push_back({"circle", {mk("c", "circle", {{"d", 14.0}}), wire("c")}, false, {0.15, -1.0, 1.5}});
  v.push_back({"arc", {mk("c", "arc", {{"d", 14.0}, {"a0", 0.0}, {"a1", 220.0}}), wire("c")}, false, {0.15, -1.0, 1.5}});
  v.push_back({"ellipse", {mk("c", "ellipse", {{"w", 16.0}, {"h", 10.0}}), wire("c")}, false, {0.15, -1.0, 1.5}});
  v.push_back({"rectangle", {mk("c", "rectangle", {{"w", 15.0}, {"h", 10.0}, {"r", 1.5}}), wire("c")}, false, {0.15, -1.0, 1.5}});
  v.push_back({"polygon", {mk("c", "polygon", {{"sides", 6.0}, {"d", 14.0}}), wire("c")}, false, {0.15, -1.0, 1.5}});
  v.push_back({"offsetCurve", {mk("c", "circle", {{"d", 10.0}}), mk("o", "offsetCurve", {{"curve", S("c")}, {"dist", 2.5}}), wire("c", 1.4), mk("w2", "pipe", {{"curve", S("o")}, {"d0", 1.4}, {"d1", 1.4}})}, false, {0.15, -1.0, 1.5}});
  v.push_back({"curveOnObject", {mk("s", "sphere", {{"d", 12.0}, {"metal", S("au18w")}}), mk("c", "drawnCurve", {{"points", S("-5 -3 4.5; 0 -1 6; 5 -3 4.5")}}), wire("c", 1.2)}});
  // ---- surfaces and solids
  v.push_back({"extrude", {mk("c", "polygon", {{"sides", 5.0}, {"d", 12.0}}), mk("e", "extrude", {{"curve", S("c")}, {"height", 4.0}})}});
  v.push_back({"revolve", {mk("c", "drawnCurve", {{"points", S("0 0 0; 4 0 1; 5 0 5; 3 0 8; 3.5 0 10")}, {"plane", S("front")}}), mk("e", "revolve", {{"curve", S("c")}, {"axis", S("z")}})}});
  v.push_back({"loft", {mk("a", "circle", {{"d", 10.0}}), mk("b", "rectangle", {{"w", 6.0}, {"h", 6.0}, {"cz", 8.0}}), mk("l", "loft", {{"curves", S("a,b")}})}});
  v.push_back({"sphere", {mk("s", "sphere", {{"d", 10.0}})}});
  v.push_back({"box", {mk("s", "box", {{"sx", 9.0}, {"sy", 9.0}, {"sz", 9.0}, {"r", 0.8}})}});
  v.push_back({"cylinder", {mk("s", "cylinder", {{"d1", 9.0}, {"d2", 9.0}, {"h", 10.0}})}});
  v.push_back({"torus", {mk("s", "torus", {{"D", 14.0}, {"d", 3.5}})}, false, {0.6, -1.0, 1.3}});
  v.push_back({"pipe", {mk("c", "drawnCurve", {{"points", S("0 0 0; 5 8 2; 10 1 0; 15 9 2")}}), wire("c", 2.2)}});
  v.push_back({"milgrain", {mk("c", "arc", {{"d", 18.0}, {"a0", 20.0}, {"a1", 160.0}}), mk("m", "milgrain", {{"curve", S("c")}, {"dia", 1.4}, {"gap", 0.1}})}, false, {0.2, -1.0, 1.4}});
  v.push_back({"rope", {mk("c", "drawnCurve", {{"points", S("0 0 0; 16 0 0")}, {"style", S("poly")}}), mk("r", "rope", {{"curve", S("c")}, {"dia", 3.0}})}});
  v.push_back({"objectsOnCurve", {mk("c", "arc", {{"d", 18.0}, {"a0", 20.0}, {"a1", 160.0}}), mk("o", "sphere", {{"d", 2.5}}), mk("a", "objectsOnCurve", {{"object", S("o")}, {"curve", S("c")}, {"count", 6.0}})}, false, {0.2, -1.0, 1.4}});
  v.push_back({"text", {mk("t", "text", {{"text", S("Aa")}, {"size", 10.0}, {"depth", 2.0}})}, false, {0.3, -1.0, 1.4}});
  v.push_back({"textOnCurve", {mk("c", "circle", {{"d", 18.0}, {"plane", top}}), mk("t", "textOnCurve", {{"curve", S("c")}, {"text", S("ABCDE")}, {"font", S("Futura")}, {"size", 4.5}, {"depth", 1.6}})}, false, {0.15, -0.6, 1.4}});
  auto booleanIcon = [&](S key, S op) {
    v.push_back({key, {mk("a", "sphere", {{"d", 10.0}, {"x", -2.6}}), mk("b", "sphere", {{"d", 10.0}, {"x", 2.6}, {"metal", S("au18w")}}),
                       mk("u", "boolean", {{"a", S("a")}, {"b", S("b")}, {"op", op}})}});
  };
  booleanIcon("union", "union");
  booleanIcon("difference", "difference");
  booleanIcon("intersection", "intersection");
  // ---- rings
  v.push_back({"ringRail", {mk("r", "ringRail"), wire("r", 1.0)}, false, {0.3, -1.6, 0.6}});
  v.push_back({"outsideRail", {mk("r", "ringRail"), mk("o", "outsideRingRail", {{"rail", S("r")}}), wire("r", 1.4), mk("w2", "pipe", {{"curve", S("o")}, {"d0", 1.4}, {"d1", 1.4}})}, false, {0.3, -1.6, 0.6}});
  v.push_back({"bangleRail", {mk("r", "bangleRail"), wire("r", 2.5)}, false, {0.3, -1.6, 0.6}});
  v.push_back({"pushPull", {mk("b", "box", {{"sx", 12.0}, {"sy", 12.0}, {"sz", 4.0}, {"r", 0.6}}), mk("p", "pushPull", {{"input", S("b")}, {"points", S("0 0 2 0 0 1")}, {"amount", 3.0}, {"radius", 5.0}})}, false, {0.6, -1.2, 0.9}});
  v.push_back({"sweep2", {mk("a", "drawnCurve", {{"points", S("-4 -9 0; -1.2 0 0; -3 9 0")}, {"style", S("curve")}}), mk("b", "drawnCurve", {{"points", S("4 -9 0; 1.2 0 0; 3 9 0")}, {"style", S("curve")}}),
                          mk("s", "sweep2", {{"rail", S("a")}, {"rail2", S("b")}, {"profile", S("comfort")}, {"height", 2.0}})}, false, {0.5, -1.0, 1.3}});
  v.push_back({"sweep1", {mk("r", "ringRail"), mk("s", "shank", {{"rail", S("r")}})}, false, {0.6, -1.5, 0.6}});
  v.push_back({"profilePlacer", {mk("r", "ringRail"), mk("p", "profilePlacer", {{"rail", S("r")}, {"width", 3.0}, {"height", 2.4}}), mk("s", "sweep1", {{"rail", S("r")}, {"profiles", S("p")}})}, false, {0.6, -1.5, 0.6}});
  v.push_back({"shank", {mk("r", "ringRail"), mk("s", "shank", {{"rail", S("r")}, {"style", S("cathedral")}, {"rise", 3.0}})}, false, {0.6, -1.5, 0.6}});
  v.push_back({"ringFromCurve", {mk("c", "ellipse", {{"w", 18.0}, {"h", 16.0}, {"plane", S("front")}}), mk("s", "ringFromCurve", {{"curve", S("c")}})}, false, {0.6, -1.5, 0.6}});
  v.push_back({"signet", {mk("r", "ringRail"), mk("s", "signet", {{"rail", S("r")}})}, false, {0.6, -1.5, 0.9}});
  v.push_back({"scoop", {mk("r", "ringRail"), mk("s", "signet", {{"rail", S("r")}}), mk("h", "scoop", {{"input", S("s")}})}, false, {0.4, 1.4, -0.8}});
  v.push_back({"eternity", {mk("r", "ringRail", {{"size", 6.5}}), mk("p", "profilePlacer", {{"rail", S("r")}, {"profile", S("flat")}, {"width", 2.5}, {"height", 1.7}}),
                            mk("b", "sweep1", {{"rail", S("r")}, {"profiles", S("p")}, {"metal", S("au18y")}}),
                            mk("g", "gemsOnCurve", {{"curve", S("r")}, {"L", 2.2}, {"W", 2.2}, {"orient", S("out")}, {"offset", 1.85}, {"gap", 0.26}}),
                            mk("k", "prongPlacer", {{"gems", S("g")}, {"dia", 0.8}, {"above", 0.35}, {"below", 1.3}})}, false, {0.35, -1.5, 0.7}});
  v.push_back({"matchingBand", {mk("r", "ringRail"), mk("s", "shank", {{"rail", S("r")}}), mk("m", "matchingBand", {{"rail", S("r")}, {"target", S("s")}, {"metal", S("au18w")}})}, false, {0.6, -1.5, 0.6}});
  // ---- stones
  v.push_back({"gem", {mk("g", "gem", {{"L", 6.5}, {"W", 6.5}})}, false, {0.5, -1.2, 0.8}});
  v.push_back({"library", {mk("a", "gem", {{"shape", S("oval")}, {"L", 7.0}, {"W", 5.0}, {"x", -4.5}}), mk("b", "gem", {{"shape", S("pear")}, {"L", 7.0}, {"W", 5.0}, {"x", 1.0}}),
                           mk("c", "gem", {{"shape", S("emerald")}, {"L", 6.0}, {"W", 4.5}, {"x", 6.5}})}, false, {0.3, -1.2, 1.0}});
  v.push_back({"customGem", {mk("c", "drawnCurve", {{"points", S("0 -4 0; 4 0 0; 2.5 3.5 0; 0 2 0; -2.5 3.5 0; -4 0 0")}, {"closed", true}}), mk("g", "customGem", {{"curve", S("c")}})}, false, {0.3, -1.0, 1.2}});
  v.push_back({"gemsOnCurve", {mk("c", "arc", {{"d", 22.0}, {"a0", 25.0}, {"a1", 155.0}}), mk("g", "gemsOnCurve", {{"curve", S("c")}, {"L", 2.8}, {"W", 2.8}}), wire("c", 0.5)}, false, {0.2, -1.0, 1.4}});
  v.push_back({"gemsOnSurface", {mk("b", "box", {{"sx", 14.0}, {"sy", 10.0}, {"sz", 2.0}, {"r", 0.5}}), mk("g", "gemsOnSurface", {{"points", S("-4 -2 1 0 0 1; 0 -2 1 0 0 1; 4 -2 1 0 0 1; -2 2 1 0 0 1; 2 2 1 0 0 1")}, {"L", 3.0}, {"W", 3.0}})}});
  v.push_back({"gemsBetweenCurves", {mk("a", "drawnCurve", {{"points", S("0 0 0; 20 0 0")}, {"style", S("poly")}}), mk("b", "drawnCurve", {{"points", S("0 6 0; 20 3 0")}, {"style", S("poly")}}),
                                     mk("g", "gemsBetweenCurves", {{"railA", S("a")}, {"railB", S("b")}, {"shape", S("taperedBaguette")}, {"along", 0.5}})}, false, {0.2, -1.0, 1.6}});
  v.push_back({"gemOnRail", {mk("r", "ringRail"), mk("g", "gemOnRail", {{"rail", S("r")}}), wire("r", 1.2)}, false, {0.6, -1.5, 0.7}});
  v.push_back({"halo", {mk("g", "gem", {{"shape", S("oval")}, {"L", 8.0}, {"W", 6.0}}), mk("h", "halo", {{"gem", S("g")}, {"size", 1.2}})}, false, {0.3, -1.0, 1.3}});
  v.push_back({"autoPave", {mk("b", "box", {{"sx", 14.0}, {"sy", 10.0}, {"sz", 2.0}, {"r", 0.6}}), mk("c", "ellipse", {{"w", 12.0}, {"h", 8.0}, {"cz", 3.0}}),
                            mk("p", "autoPave", {{"target", S("b")}, {"region", S("c")}, {"L", 1.6}, {"W", 1.6}})}, false, {0.3, -1.0, 1.4}});
  v.push_back({"gemOffsetCurve", {mk("g", "gem", {{"shape", S("pear")}, {"L", 8.0}, {"W", 6.0}}), mk("o", "gemOffsetCurve", {{"gem", S("g")}, {"dist", 1.2}}), wire("o", 0.6)}, false, {0.3, -1.0, 1.3}});
  // ---- settings
  v.push_back({"head", {mk("g", "gem", {{"L", 6.5}, {"W", 6.5}}), mk("h", "head", {{"gem", S("g")}, {"autoHeight", false}})}, false, {0.6, -1.3, 0.55}});
  v.push_back({"prongPlacer", {mk("c", "drawnCurve", {{"points", S("0 0 0; 14 0 0")}, {"style", S("poly")}}), mk("g", "gemsOnCurve", {{"curve", S("c")}, {"L", 3.0}, {"W", 3.0}}),
                               mk("p", "prongPlacer", {{"gems", S("g")}})}, false, {0.4, -1.2, 0.9}});
  v.push_back({"prongsOnSurface", {mk("b", "box", {{"sx", 12.0}, {"sy", 8.0}, {"sz", 2.0}, {"r", 0.5}}), mk("p", "prongsOnSurface", {{"points", S("-4 -2 1 0 0 1; 0 -2 1 0 0 1; 4 -2 1 0 0 1; -2 2 1 0 0 1; 2 2 1 0 0 1")}, {"dia", 1.0}, {"height", 1.6}})}});
  v.push_back({"paveBeads", {mk("b", "box", {{"sx", 14.0}, {"sy", 10.0}, {"sz", 2.0}, {"r", 0.6}}), mk("c", "ellipse", {{"w", 12.0}, {"h", 8.0}, {"cz", 3.0}}),
                             mk("g", "autoPave", {{"target", S("b")}, {"region", S("c")}, {"L", 1.8}, {"W", 1.8}}), mk("p", "paveBeads", {{"gems", S("g")}})}, false, {0.3, -1.0, 1.4}});
  v.push_back({"bezel", {mk("g", "gem", {{"shape", S("pear")}, {"L", 8.0}, {"W", 6.0}}), mk("b", "bezel", {{"gem", S("g")}})}, false, {0.4, -1.2, 0.9}});
  v.push_back({"underBezel", {mk("g", "gem", {{"L", 6.5}, {"W", 6.5}}), mk("b", "underBezel", {{"gem", S("g")}})}, false, {0.6, -1.3, 0.45}});
  v.push_back({"galleryRail", {mk("g", "gem", {{"L", 6.5}, {"W", 6.5}}), mk("b", "galleryRail", {{"gem", S("g")}, {"rails", 2.0}})}, false, {0.6, -1.3, 0.45}});
  v.push_back({"pearlCup", {mk("g", "gem", {{"cut", S("pearl")}, {"L", 7.0}, {"W", 7.0}}), mk("p", "pearlCup", {{"gem", S("g")}})}, false, {0.6, -1.3, 0.35}});
  v.push_back({"bail", {mk("g", "gem", {{"shape", S("pear")}, {"L", 10.0}, {"W", 7.0}, {"rz", 180.0}}), mk("b", "bezel", {{"gem", S("g")}}), mk("l", "bail", {{"target", S("b")}})}, false, {0.3, -1.0, 1.2}});
  // ---- cutters (red tools)
  v.push_back({"gemCutter", {mk("g", "gem", {{"L", 6.5}, {"W", 6.5}}), mk("c", "gemCutter", {{"gems", S("g")}})}, true, {0.6, -1.3, 0.6}});
  v.push_back({"channelCutter", {mk("c", "drawnCurve", {{"points", S("0 0 0; 14 0 0")}, {"style", S("poly")}}), mk("g", "gemsOnCurve", {{"curve", S("c")}, {"L", 3.0}, {"W", 3.0}}),
                                 mk("t", "channelCutter", {{"gems", S("g")}})}, true, {0.4, -1.2, 0.9}});
  v.push_back({"paveCutter", {mk("c", "drawnCurve", {{"points", S("0 0 0; 14 0 0")}, {"style", S("poly")}}), mk("g", "gemsOnCurve", {{"curve", S("c")}, {"L", 3.0}, {"W", 3.0}}),
                              mk("t", "paveCutter", {{"gems", S("g")}, {"style", S("azure")}})}, true, {0.4, -1.2, -0.5}});
  // ---- transforms (a small bar or charm, then the effect)
  auto bar = [] { return mk("b", "box", {{"sx", 3.0}, {"sy", 3.0}, {"sz", 14.0}, {"r", 0.6}, {"z", 7.0}}); };
  v.push_back({"twist", {bar(), mk("t", "twist", {{"input", S("b")}, {"angle", 180.0}})}});
  v.push_back({"taper", {bar(), mk("t", "taper", {{"input", S("b")}, {"top", 0.3}})}});
  v.push_back({"bend", {bar(), mk("t", "bend", {{"input", S("b")}, {"angle", 90.0}})}});
  v.push_back({"mirror", {mk("a", "gem", {{"shape", S("pear")}, {"L", 7.0}, {"W", 5.0}, {"x", 4.0}, {"rz", 90.0}}), mk("m", "mirror", {{"input", S("a")}, {"axis", S("x")}, {"keep", true}})}, false, {0.3, -1.0, 1.3}});
  v.push_back({"polarArray", {mk("a", "gem", {{"shape", S("marquise")}, {"L", 6.0}, {"W", 3.0}, {"y", 5.0}}), mk("p", "polarArray", {{"input", S("a")}, {"count", 6.0}})}, false, {0.3, -1.0, 1.5}});
  v.push_back({"dimensions", {mk("a", "sphere", {{"d", 4.0}}), mk("p", "linearArray", {{"input", S("a")}, {"count", 4.0}, {"dx", 5.0}})}});
  v.push_back({"wave-sine", {mk("c", "drawnCurve", {{"points", S("0 0 0; 4 3 0; 8 -3 0; 12 3 0; 16 0 0")}}), wire("c", 2.0)}});
  // ---- findings
  v.push_back({"jumpRing", {mk("j", "jumpRing", {{"innerD", 6.0}, {"wire", 1.2}})}, false, {0.5, -1.4, 0.8}});
  v.push_back({"chain", {mk("c", "drawnCurve", {{"points", S("0 0 0; 30 0 0")}, {"style", S("poly")}}), mk("h", "chain", {{"curve", S("c")}})}, false, {0.3, -1.0, 1.0}});
  v.push_back({"earringPost", {mk("g", "gem", {{"L", 5.0}, {"W", 5.0}}), mk("h", "head", {{"gem", S("g")}, {"autoHeight", false}, {"overall", 3.0}, {"baseStyle", S("point")}}),
                               mk("p", "earringPost", {{"target", S("g")}})}, false, {1.0, -1.2, 0.2}});
  return v;
}
}  // namespace

// a dark rim around the piece (its silhouette grown by 3 px at 128): the shape stays readable on any panel colour
static QImage withEdge(const QImage& src) {
  const int pad = 4, n = 128;
  QImage out(n, n, QImage::Format_ARGB32);
  out.fill(Qt::transparent);
  const int ox = (n - src.width()) / 2, oy = (n - src.height()) / 2;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      int a = 0;
      for (int dy = -pad + 1; dy < pad; dy++)
        for (int dx = -pad + 1; dx < pad; dx++) {
          if (dx * dx + dy * dy > (pad - 1) * (pad - 1)) continue;
          const int sx = x - ox + dx, sy = y - oy + dy;
          if (sx >= 0 && sy >= 0 && sx < src.width() && sy < src.height()) a = std::max(a, qAlpha(src.pixel(sx, sy)));
        }
      out.setPixel(x, y, qRgba(14, 14, 18, a * 200 / 255));
    }
  QPainter p(&out);
  p.drawImage(ox, oy, src);
  return out;
}

int makeIcons(const QString& dir) {
  QDir().mkpath(dir);
  int made = 0, failed = 0;
  for (auto& ic : icons()) {
    QImage img = renderIcon(ic, 176, 320);
    if (!img.isNull()) {  // crop to the piece (square, small margin) so it fills its button like a MatrixGold icon
      int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
      for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
          if (qAlpha(img.pixel(x, y)) > 8) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
      if (x1 >= x0) {
        const int side = int(std::max(x1 - x0, y1 - y0) * 1.06) + 2, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        QImage sq(side, side, QImage::Format_ARGB32);
        sq.fill(Qt::transparent);
        for (int y = 0; y < side; y++)
          for (int x = 0; x < side; x++) {
            const int sx = cx - side / 2 + x, sy = cy - side / 2 + y;
            if (sx >= 0 && sy >= 0 && sx < img.width() && sy < img.height()) sq.setPixel(x, y, img.pixel(sx, sy));
          }
        img = withEdge(sq.scaled(120, 120, Qt::KeepAspectRatio, Qt::SmoothTransformation));
      }
    }
    if (img.isNull() || !img.save(dir + "/" + QString::fromStdString(ic.key) + ".png")) {
      std::printf("icon %-18s FAILED (nothing to draw)\n", ic.key.c_str());
      failed++;
      continue;
    }
    std::printf("icon %-18s ok\n", ic.key.c_str());
    std::fflush(stdout);
    made++;
  }
  std::printf("%d icons made, %d failed\n", made, failed);
  return failed ? 1 : 0;
}
