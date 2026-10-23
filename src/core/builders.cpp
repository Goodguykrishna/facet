// Builder registry (ribbon order) and design templates.
#include "builder_util.h"

namespace facet {

const std::vector<BuilderDef>& builders() {
  static const std::vector<BuilderDef> all = [] {
    std::vector<BuilderDef> v = {
        // Gems
        gemFree(), customGem(), gemFromScan(), shank(), galleryRail(), underBezel(), bangleRail(), matchingBand(), paveCutter(), dimension(), meshRepair(), meshReduce(), sprue(), ringSupport(), filletCorners(), blendCurves(), curveFrom2Views(), projectCurve(), changeSeam(), rebuildCurve(), flipCurve(), shearOp(), mirrorCutter(), cutToRail(), objectsOnSurface(), gemsOnCurve(), gemsBetweenCurves(), halo(), gemOffsetCurve(),
        // Settings
        head(), prongPlacer(), bezel(), pearlCup(), prongsOnSurface(),
        // Pavé
        gemsOnSurface(), autoPave(), paveBeads(),
        // Cutters
        gemCutterOp(), channelCutter(), booleanOp(),
        // Ring
        ringRail(), outsideRingRail(), ringFromCurve(), profilePlacer(), sweep1(), gemOnRail(), signetRing(), scoop(),
        // Findings
        bail(), jumpRing(), earringPost(), chain(),
        // Curves
        drawnCurve(), circleCurve(), ellipseCurve(), rectCurve(), polygonCurve(), arcCurve(), lineCurve(), splineCurve(), offsetCurve(), curveOnObject(),
        // Surfaces
        extrude(), revolve(), loftOp(), pipe(),
        // Solids
        sphereSolid(), boxSolid(), cylinderSolid(), torusSolid(), textSolid(), textOnCurve(), milgrain(), rope(), objectsOnCurve(), importedMesh(),
        // Transform
        transformOp(), mirrorOp(), polarArray(), linearArray(), twistOp(), taperOp(), bendOp(), flowAlongCurve(),
    };
    for (auto& b : v) {
      if (b.type == "gemsOnCurve") b.alsoIn = {"Pavé"};
      if (b.type == "booleanOp" || b.type == "boolean") b.alsoIn = {"Solids", "Transform"};
      if (b.type == "pipe") b.alsoIn = {"Solids"};
      if (b.type == "gemOnRail") b.alsoIn = {"Gems"};
    }
    return v;
  }();
  return all;
}

static Node make(std::string id, std::string type, std::string name, std::map<std::string, Value> over) {
  Node n{std::move(id), type, std::move(name), true, builder(type)->defaults};
  for (auto& [k, v] : over) n.p[k] = v;
  return n;
}
using S = std::string;

std::vector<Node> quickStartScene() {
  // Mirrors Gemvision's MatrixGold Quick Start walkthrough, step for step.
  return {
      make("n1", "ringRail", "Ring Rail", {}),
      make("n2", "gemOnRail", "Center Gem", {{"rail", S("n1")}, {"L", 6.0}, {"W", 6.0}, {"zOffset", 1.5}}),
      make("n3", "head", "Head", {{"gem", S("n2")}}),
      make("n4", "profilePlacer", "Profile (top)", {{"rail", S("n1")}, {"position", 0.04}, {"height", 2.4}, {"width", 2.3}, {"mirror", true}}),
      make("n5", "profilePlacer", "Profile (bottom)", {{"rail", S("n1")}, {"position", 0.5}, {"height", 1.7}, {"width", 2.0}}),
      make("n6", "sweep1", "Shank", {{"rail", S("n1")}, {"profiles", S("n4,n5")}}),
  };
}

const std::vector<Template>& templates() {
  static const std::vector<Template> t = {
      {"solitaire", "Solitaire ring", "Matrix Quick Start: rail, centre stone, 4-prong head, tapered comfort shank", quickStartScene},
      {"halo", "Halo engagement ring", "Oval centre with a micro-pavé halo (any centre shape works)", [] {
         auto s = quickStartScene();
         s[1].p["shape"] = S("oval"); s[1].p["L"] = 8.0; s[1].p["W"] = 6.0; s[1].p["depth"] = 60.0; s[1].p["zOffset"] = 2.2;
         s.push_back(make("n7", "halo", "Halo", {{"gem", S("n2")}, {"size", 1.1}}));
         return s;
       }},
      {"eternity", "Eternity band", "Full circle of shared-prong stones on a flat band", [] {
         return std::vector<Node>{
             make("n1", "ringRail", "Ring Rail", {{"size", 6.5}}),
             // shared-prong: girdles just above the band (a seat cut into its top), held by the prongs between stones
             make("n2", "profilePlacer", "Profile", {{"rail", S("n1")}, {"profile", S("flat")}, {"width", 2.2}, {"height", 1.7}}),
             make("n3", "sweep1", "Band", {{"rail", S("n1")}, {"profiles", S("n2")}, {"metal", S("au18w")}}),
             make("n4", "gemsOnCurve", "Stones", {{"curve", S("n1")}, {"L", 2.2}, {"W", 2.2}, {"orient", S("out")}, {"place", S("girdle")}, {"offset", 1.9}, {"gap", 0.2}}),
             make("n5", "prongPlacer", "Shared prongs", {{"gems", S("n4")}, {"dia", 0.8}, {"above", 0.35}, {"below", 1.3}}),
         };
       }},
      {"pendant", "Pear pendant", "Bezel-set pear with a bail: built in Top view", [] {
         return std::vector<Node>{
             make("n1", "gem", "Pear", {{"shape", S("pear")}, {"L", 12.0}, {"W", 8.0}, {"depth", 60.0}, {"rz", 180.0}}),
             make("n2", "bezel", "Bezel", {{"gem", S("n1")}, {"below", 3.0}}),
             make("n3", "bail", "Bail", {{"target", S("n2")}}),
         };
       }},
      {"necklace", "Pendant on chain", "Cable chain on a necklace-length curve with a bezel pendant", [] {
         return std::vector<Node>{
             make("n1", "ellipse", "Neck line", {{"w", 110.0}, {"h", 150.0}}),
             make("n2", "chain", "Cable chain", {{"curve", S("n1")}}),
             make("n3", "gem", "Pear", {{"shape", S("pear")}, {"L", 12.0}, {"W", 8.0}, {"depth", 60.0}, {"rz", 180.0}, {"y", -87.0}}),
             make("n4", "bezel", "Bezel", {{"gem", S("n3")}, {"below", 3.0}}),
             make("n5", "bail", "Bail", {{"target", S("n4")}}),
         };
       }},
      {"tennis", "Tennis bracelet", "4-prong line bracelet joined with rails (≈ 7 inch)", [] {
         return std::vector<Node>{
             make("n1", "ellipse", "Wrist line", {{"w", 62.0}, {"h", 50.0}}),
             make("n2", "gemsOnCurve", "Stones", {{"curve", S("n1")}, {"L", 3.0}, {"W", 3.0}, {"orient", S("up")}, {"gap", 0.4}, {"autoSeat", false}}),
             make("n3", "prongPlacer", "Prongs", {{"gems", S("n2")}, {"layout", S("four")}, {"dia", 0.8}, {"above", 0.5}, {"below", 1.9}, {"rails", true}, {"railDia", 0.9}}),
         };
       }},
      {"stud", "Stud earring", "4-prong martini stud with post", [] {
         return std::vector<Node>{
             make("n1", "gem", "Stone", {{"L", 5.0}, {"W", 5.0}}),
             make("n2", "head", "Basket", {{"gem", S("n1")}, {"autoHeight", false}, {"overall", 3.2}, {"baseStyle", S("point")}}),
             make("n3", "earringPost", "Post", {{"target", S("n1")}}),
         };
       }},
      {"name", "Name pendant", "Script name with a bail: change the text and font", [] {
         return std::vector<Node>{
             make("n1", "text", "Name", {{"text", S("Aria")}, {"size", 12.0}}),
             make("n2", "bail", "Bail", {{"target", S("n1")}, {"x", -6.0}}),
         };
       }},
      {"cluster", "Flower cluster", "Polar-arrayed petals around a centre stone", [] {
         return std::vector<Node>{
             make("n1", "gem", "Centre", {{"L", 3.0}, {"W", 3.0}}),
             make("n2", "gem", "Petal", {{"shape", S("marquise")}, {"L", 5.0}, {"W", 2.5}, {"depth", 59.0}, {"y", 4.6}}),
             make("n3", "polarArray", "Petals", {{"input", S("n2")}, {"count", 6.0}}),
             make("n4", "prongPlacer", "Centre prongs", {{"gems", S("n1")}, {"layout", S("six")}, {"dia", 0.8}}),
             make("n5", "prongPlacer", "Petal prongs", {{"gems", S("n3")}, {"layout", S("two")}, {"dia", 0.8}}),
             make("n6", "cylinder", "Back plate", {{"d1", 15.5}, {"d2", 15.5}, {"h", 1.0}, {"z", -2.6}, {"metal", S("au18w")}}),
         };
       }},
      {"blank", "Blank", "Empty design: start from curves, gems or solids", [] { return std::vector<Node>{}; }},
  };
  return t;
}

}  // namespace facet
