// Shared helpers for builder definitions (not part of the public core API).
#pragma once
#include <manifold/cross_section.h>

#include <algorithm>
#include <map>
#include <mutex>

#include "data.h"
#include "graph.h"

namespace facet::bu {
using manifold::CrossSection;
using manifold::Manifold;

template <class T>
std::vector<std::pair<std::string, std::string>> opts(const T& table) {
  std::vector<std::pair<std::string, std::string>> o;
  for (auto& [k, v] : table) o.push_back({k, v.label});
  return o;
}
inline ParamDef num(std::string k, std::string l, double mn, double mx, double st, std::string unit = "", std::string tip = "") {
  ParamDef p{k, l, PKind::Number, mn, mx, st, unit};
  p.tip = std::move(tip);
  return p;
}
inline ParamDef pick(std::string k, std::string l, std::vector<std::pair<std::string, std::string>> o, std::string tip = "") {
  ParamDef p{k, l, PKind::Enum};
  p.options = std::move(o);
  p.tip = std::move(tip);
  return p;
}
inline ParamDef ref(std::string k, std::string l, Kind accepts, bool many = false, bool closed = false) {
  ParamDef p{k, l, many ? PKind::RefList : PKind::Ref};
  p.accepts = accepts;
  p.closed = closed;
  return p;
}
inline ParamDef flag(std::string k, std::string l, std::string tip = "") {
  ParamDef p{k, l, PKind::Bool};
  p.tip = std::move(tip);
  return p;
}
inline ParamDef text(std::string k, std::string l) { return ParamDef{k, l, PKind::Text}; }
inline ParamDef when(ParamDef p, std::string cond) { p.showIf = std::move(cond); return p; }
inline Output fail(std::string e) { Output o; o.error = std::move(e); return o; }
/** Copies of `in` would exceed what one step may hold: the reason, else empty. Checked before building the copies. */
inline std::string tooManyCopies(size_t copies, const Output& in) {
  if (copies * in.solid.tris() > kMaxStepTris)
    return std::to_string(copies) + " copies would make " + std::to_string(copies * in.solid.tris() / 1000000) + " million triangles (limit " +
           std::to_string(kMaxStepTris / 1000000) + " million): use fewer copies or a simpler object";
  if (copies * in.gems.size() > kMaxStepGems) return std::to_string(copies * in.gems.size()) + " stones in one step (limit " + std::to_string(kMaxStepGems) + ")";
  return {};
}
inline ParamDef metalParam() { return pick("metal", "Metal", opts(metals())); }

double outlineRadius(const std::vector<V2>& o, double phi);
const std::vector<V2>& resampledProfile(const std::string& key);
struct Section { std::vector<V2> pts; double w, h; };
Section sectionAt(const std::vector<Station>& st, double u, bool closed);
void drawProfile(const Curve& rail, const Station& s, std::vector<float>& lines);

std::vector<ParamDef> gemParams();
std::map<std::string, Value> gemDefaults();
GemSpec specFrom(const Node& n);

Manifold tube(const std::vector<V3>& path, const std::vector<double>& radii, int seg = 20);
/** Closed round wire following a planar outline in the local XY plane at height z. */
Mesh loopWire(const std::vector<V2>& outline, double scale, double z, double r, int samples = 96, int sides = 12);
/** Round tube along any curve (open curves get flat or round caps). */
Manifold pipeAlong(const Curve& c, double r0, double r1, bool roundCaps, int sides = 16);

/** Shared placement params (position + rotation) and frame. */
std::vector<ParamDef> placeParams();
std::map<std::string, Value> placeDefaults();
Frame placeFrom(const Node& n);
/** Construction plane params (plane + centre). */
std::vector<ParamDef> planeParams();
std::map<std::string, Value> planeDefaults();
Frame planeFrom(const Node& n);
Output curveOutput(std::vector<V3> pts, bool closed, V3 normal);

/** Prongs around/between gems (used by Prong Placer and Halo). */
/** MatrixGold Gem Springs: stones push apart until no two centres are closer than minDist, each sliding in its own
    tangent plane (normals kept). Returns how many pairs were still too close after the last pass. */
int springApart(std::vector<V3>& pts, const std::vector<V3>& normals, double minDist, int iterations = 60);

struct ProngSpec {
  std::string layout; double dia, above, below, nudge; bool rails; double railDia;
  /** A stone that sits on a support (ring rail): its prongs carry on down into the shank, converging to baseWidth. */
  bool reach = false; double baseWidth = 2.0;
  std::string tip = "round";   // round ball, claw (tapers to a point leaning over the girdle), flat (a tab)
  std::vector<double> angles;  // layout "custom": prong directions round each stone, degrees (MatrixGold's Prong Guides)
};
Manifold prongsFor(const std::vector<GemInst>& gems, bool loop, const ProngSpec& p);
/** Union of a gem cutter style for every gem in the list. */
Manifold cuttersFor(const std::vector<GemInst>& gems, CutStyle style, double up, double hole, double clear = 1.03);
/** World-space bounding box of any output. */
bool boundsOf(const Output& o, V3& lo, V3& hi);
/** Apply a rigid transform (+scale for curves/solids) to any output; mirror flips handedness. */
Output transformOutput(const Output& in, const Frame& f, double s, bool mirror);
CrossSection outlineSection(const std::vector<V2>& o);

std::vector<std::pair<V3, V3>> pointsWithNormals(const std::string& txt);
}  // namespace facet::bu

namespace facet {
// rings (Matrix "Tools" + "Surface")
BuilderDef ringRail(); BuilderDef profilePlacer(); BuilderDef sweep1(); BuilderDef sweep2(); BuilderDef gemOnRail();
// curves
BuilderDef circleCurve(); BuilderDef ellipseCurve(); BuilderDef rectCurve(); BuilderDef polygonCurve();
BuilderDef arcCurve(); BuilderDef lineCurve(); BuilderDef splineCurve(); BuilderDef offsetCurve();
// gems
BuilderDef gemFree(); BuilderDef gemsOnCurve(); BuilderDef halo();
// settings
BuilderDef head(); BuilderDef prongPlacer(); BuilderDef bezel();
// findings
BuilderDef bail(); BuilderDef earringPost(); BuilderDef chain(); BuilderDef jumpRing();
// solids
BuilderDef sphereSolid(); BuilderDef boxSolid(); BuilderDef cylinderSolid(); BuilderDef torusSolid(); BuilderDef pipe(); BuilderDef textSolid(); BuilderDef textOnCurve(); BuilderDef booleanOp();
// transform
BuilderDef transformOp(); BuilderDef mirrorOp(); BuilderDef polarArray(); BuilderDef linearArray(); BuilderDef twistOp(); BuilderDef taperOp();
// free modelling
BuilderDef drawnCurve(); BuilderDef extrude(); BuilderDef revolve(); BuilderDef loftOp(); BuilderDef ringFromCurve(); BuilderDef customGem(); BuilderDef gemFromScan(); BuilderDef shank(); BuilderDef galleryRail(); BuilderDef underBezel(); BuilderDef bangleRail(); BuilderDef matchingBand(); BuilderDef paveCutter(); BuilderDef dimension(); BuilderDef meshRepair(); BuilderDef meshReduce(); BuilderDef meshSmooth(); BuilderDef sprue(); BuilderDef ringSupport();
BuilderDef filletCorners(); BuilderDef blendCurves(); BuilderDef curveFrom2Views(); BuilderDef projectCurve(); BuilderDef changeSeam(); BuilderDef rebuildCurve(); BuilderDef flipCurve(); BuilderDef shearOp(); BuilderDef mirrorCutter(); BuilderDef cutToRail(); BuilderDef objectsOnSurface(); BuilderDef pushPull(); BuilderDef smartFlow();
Mesh repairMesh(const Mesh& in, std::string& report);
BuilderDef gemsOnSurface(); BuilderDef autoPave(); BuilderDef paveBeads(); BuilderDef gemCutterOp(); BuilderDef channelCutter();
BuilderDef gemsBetweenCurves(); BuilderDef gemOffsetCurve(); BuilderDef pearlCup(); BuilderDef prongsOnSurface(); BuilderDef milgrain(); BuilderDef rope();
BuilderDef objectsOnCurve(); BuilderDef curveOnObject(); BuilderDef outsideRingRail(); BuilderDef bendOp(); BuilderDef flowAlongCurve(); BuilderDef scoop();
BuilderDef signetRing(); BuilderDef importedMesh();
/** Per-object move/rotate/scale (driven by the gumball): "_xf" = 12 numbers (row-major 3×3 rotation + translation), "_s" = scale. */
Frame nodeXform(const Node& n, double& scale, bool& identity);
std::string xformString(const Frame& f);
}  // namespace facet
