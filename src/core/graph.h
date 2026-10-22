// Parametric history: nodes (Matrix "Dynamic Commands") with typed inputs, cached incremental evaluation.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "gems.h"
#include "math.h"
#include "solid.h"

namespace facet {

using Value = std::variant<double, std::string, bool>;

struct Node {
  std::string id, type, name;
  bool visible = true;
  std::map<std::string, Value> p;
  double num(const std::string& k) const;
  const std::string& str(const std::string& k) const;
  bool flag(const std::string& k) const;
  std::vector<std::string> list(const std::string& k) const;  // comma-separated refs
};

// ---- outputs ----
enum class Kind { None, Curve, Profiles, Solid, Gems };
struct Station { double u, w, h; std::string profile; };
struct GemInst {
  GemSpec spec;
  Frame frame;          // girdle centre, table along +z
  double rest = 0;      // girdle centre → supporting rail/surface (for heads that sit on it)
};
struct Output {
  Kind kind = Kind::None;
  std::shared_ptr<const Curve> curve;  // Curve: itself; Profiles: their rail
  std::vector<Station> stations;
  Mesh solid;
  std::string metal;
  std::set<std::string> owns;   // gem nodes this solid sets (their open seat cutters must not cut it)
  std::vector<GemInst> gems;
  bool loop = false;            // gems form a closed line (necklace, eternity, halo)
  bool autoSeat = true;         // gems: cut open seats into other metal automatically
  std::vector<float> lines;     // construction curves for display
  std::vector<std::pair<V3, std::string>> labels;  // text drawn in the view at a point (dimensions, notes)
  std::string error;
};

// ---- builder registry (drives the UI) ----
enum class PKind { Number, Enum, Bool, Ref, RefList, Text };
struct ParamDef {
  std::string key, label;
  PKind kind = PKind::Number;
  double min = 0, max = 1, step = 0.1;
  std::string unit;
  std::vector<std::pair<std::string, std::string>> options;  // Enum
  Kind accepts = Kind::None;                                 // Ref / RefList (None = any curve / solid / gems)
  bool closed = false;                                       // Ref to a curve: only closed curves can be picked
  std::string tip;
  std::string showIf;  // "key=value": only shown when another param matches
};
struct Ctx;
struct BuilderDef {
  std::string type, label, category, prompt;
  std::vector<ParamDef> params;
  std::vector<std::string> alsoIn;  // extra ribbon tabs
  std::map<std::string, Value> defaults;
  Kind out;
  std::function<Output(const Node&, Ctx&)> build;
};
const std::vector<BuilderDef>& builders();
const BuilderDef* builder(const std::string& type);

// ---- evaluation ----
struct Part {
  std::string nodeId;
  enum Role { Metal, Gem, Line, Tool } role;  // Tool = cutter solids (red, never counted as metal)
  std::string material;  // metal / stone key
  Mesh mesh;             // Metal: final cut mesh. Gem: template (draw once per frame)
  std::vector<Frame> frames;  // Gem instances
  std::vector<float> lines;
  double volume = 0, weight = 0;  // mm³; grams (metal, after union) or carats (gem total)
  int count = 0;
};
struct Stats {
  double metalVolume = 0, metalGrams = 0, carats = 0, ms = 0;
  int stones = 0;
  size_t tris = 0;
  std::map<std::string, double> gramsByMetal;
  std::vector<std::string> errors;
  bool hasMetal = false;    // the printed metal is not empty
  bool watertight = false;  // hasMetal, and the metal is a valid closed solid (not a wall / prong / seat check)
};
/** Matrix "Viewport Control Handle": a point on the model the designer drags to change one parameter. */
struct CtrlHandle {
  std::string key;
  V3 at, dir;                                     // where it sits, and the drag direction (unit)
  std::function<double(double v0, double mm)> map;  // value after dragging mm along dir from v0
};
struct Result {
  std::vector<Part> parts;
  Stats stats;
  Mesh metalUnion;  // what goes to the printer
  std::map<std::string, Kind> kinds;  // actual output kind per node (transforms take their input's kind)
  std::set<std::string> openCurves;
  std::map<std::string, double> curveLength;  // every curve step's true length (mm)
  struct Label { std::string nodeId; V3 at; std::string text; };
  std::vector<Label> labels;                  // dimension values and notes, drawn as text in the views
  std::map<std::string, std::vector<CtrlHandle>> handles;  // per node   // curve nodes whose curve is open (closed-only inputs reject them)
};

std::vector<CtrlHandle> handlesFor(const Node& n, const Output& o);

// Limits for designs that come from outside (files, the clipboard). Builders enforce the data limits
// themselves, so they hold however the data arrived (import, project file, paste).
constexpr size_t kMaxNodes = 10000;
constexpr int kMaxDepth = 256;              // backstop for recursion through inputs (evaluate() already builds inputs first)
constexpr size_t kMaxMeshTris = 2'000'000;  // imported meshes
constexpr size_t kMaxPoints = 10'000;       // clicked / typed point lists (curves, stones and prongs on a surface)
constexpr size_t kMaxTextChars = 500;       // Text builder
constexpr size_t kMaxStepTris = 4'000'000;  // one step's solid: about 1 GB inside the kernel, far above any piece of jewellery
constexpr size_t kMaxStepGems = 50'000;     // one step's stones
/** Make an untrusted node safe to evaluate: values of the wrong type or not finite go back to the
    defaults, numbers stay within ±100 m, and counts (stones, copies, rows, sides…) within the range the
    UI allows. Returns how many values changed. */
int sanitize(Node& n);
/** Bring a node saved by an older Facet up to date. stored = the parameter keys present in the file.
    Gems on Curve before 0.7 kept its number of stone rows in "rows", the key its stones also use for
    facet rows; it is now "lineRows". */
void upgrade(Node& n, const std::set<std::string>& stored);

class Graph {
 public:
  Result evaluate(const std::vector<Node>& nodes);
  void clearCache() { cache_.clear(); }

 private:
  struct Entry { std::string hash; std::shared_ptr<const Output> out; };
  std::map<std::string, Entry> cache_;
  friend struct Ctx;
};

/** Passed to builders: resolves inputs (evaluating them first). */
struct Ctx {
  Graph& g;
  const std::map<std::string, const Node*>& byId;
  std::map<std::string, std::string>& hashes;
  std::map<std::string, std::shared_ptr<const Output>>& outs;
  std::set<std::string>& visiting;
  int depth = 0;
  std::shared_ptr<const Output> input(const std::string& id, Kind want, std::string& err);
  std::shared_ptr<const Output> eval(const Node& n);
};

/** Templates: ready-made designs that show each workflow (all fully editable). */
struct Template { std::string key, label, description; std::function<std::vector<Node>()> make; };
const std::vector<Template>& templates();
std::vector<Node> quickStartScene();  // Matrix Quick Start solitaire, built from Facet nodes

/** Glyph outlines for Text builders (set by the app from its font engine; core stays UI-free). */
using TextOutlines = std::function<std::vector<std::vector<V2>>(const std::string& text, const std::string& font, double size, bool bold, double spacing)>;
void setTextOutlines(TextOutlines f);
const TextOutlines& textOutlines();

}  // namespace facet
