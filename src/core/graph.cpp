#include "graph.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "builder_util.h"
#include "bvh.h"
#include "exchange.h"
#include "data.h"

namespace facet {
using manifold::Manifold;

double Node::num(const std::string& k) const {
  auto it = p.find(k);
  return it != p.end() && std::holds_alternative<double>(it->second) ? std::get<double>(it->second) : 0;
}
const std::string& Node::str(const std::string& k) const {
  static const std::string empty;
  auto it = p.find(k);
  return it != p.end() && std::holds_alternative<std::string>(it->second) ? std::get<std::string>(it->second) : empty;
}
bool Node::flag(const std::string& k) const {
  auto it = p.find(k);
  return it != p.end() && std::holds_alternative<bool>(it->second) && std::get<bool>(it->second);
}
std::vector<std::string> Node::list(const std::string& k) const {
  std::vector<std::string> out;
  std::stringstream ss(str(k));
  for (std::string s; std::getline(ss, s, ',');) if (!s.empty()) out.push_back(s);
  return out;
}

static TextOutlines gTextOutlines;
void setTextOutlines(TextOutlines f) { gTextOutlines = std::move(f); }
const TextOutlines& textOutlines() { return gTextOutlines; }

const BuilderDef* builder(const std::string& type) {
  for (auto& b : builders()) if (b.type == type) return &b;
  return nullptr;
}

void upgrade(Node& n, const std::set<std::string>& stored) {
  if (n.type == "gemsOnCurve" && !stored.count("lineRows") && stored.count("rows")) {
    // old files: "rows" was both the number of stone rows and (with detailed proportions) the facet rows.
    // Keep both meanings: the same number of stone rows, and the same facet rows only where they applied.
    n.p["lineRows"] = std::max(1.0, std::floor(n.num("rows")));
    if (!n.flag("detail")) n.p["rows"] = 0.0;
  }
}

int sanitize(Node& n) {
  // multipliers: work and memory grow with them, and the UI never sets them outside their range
  static const std::set<std::string> counts = {"count", "rows", "lineRows", "sides", "segments", "strands", "prongs", "rails", "index"};
  constexpr double kMaxMm = 1e5;  // ±100 m: far beyond any piece, well inside float range
  const BuilderDef* def = builder(n.type);
  int changed = 0;
  auto reset = [&](const std::string& k) {  // back to the builder's default
    auto d = def->defaults.find(k);
    if (d != def->defaults.end()) n.p[k] = d->second;
    else n.p.erase(k);
    changed++;
  };
  if (def)
    for (auto& pd : def->params) {
      auto it = n.p.find(pd.key);
      if (it == n.p.end()) continue;
      if (pd.kind == PKind::Number) {
        auto* d = std::get_if<double>(&it->second);
        if (!d || !std::isfinite(*d)) { reset(pd.key); continue; }
        if (!counts.count(pd.key)) continue;
        const double c = std::clamp(*d, pd.min, pd.max);
        if (c != *d) { *d = c; changed++; }
      } else if (pd.kind == PKind::Bool) {
        if (!std::holds_alternative<bool>(it->second)) reset(pd.key);
      } else if (!std::holds_alternative<std::string>(it->second)) {
        reset(pd.key);  // Enum / Ref / RefList / Text are strings (unknown choices fall back where they're looked up)
      }
    }
  for (auto it = n.p.begin(); it != n.p.end();) {
    auto* d = std::get_if<double>(&it->second);
    if (d && !std::isfinite(*d)) { it = n.p.erase(it); changed++; continue; }
    if (d && std::fabs(*d) > kMaxMm) { *d = std::copysign(kMaxMm, *d); changed++; }
    ++it;
  }
  if (auto it = n.p.find("_s"); it != n.p.end()) {  // gumball scale
    auto* d = std::get_if<double>(&it->second);
    double c = d ? std::clamp(*d, 1e-3, 1e3) : 1.0;
    if (!d || c != *d) { it->second = c; changed++; }
  }
  return changed;
}

/** 128-bit key from two unrelated hashes (in-memory cache only, never stored). */
static std::string digest(const std::string& s) {
  uint64_t fnv = 14695981039346656037ull;
  for (unsigned char c : s) fnv = (fnv ^ c) * 1099511628211ull;
  char b[40];
  std::snprintf(b, sizeof b, "%016llx%016llx", (unsigned long long)fnv, (unsigned long long)std::hash<std::string>{}(s));
  return b;
}

static std::string valueStr(const Value& v) {
  if (auto d = std::get_if<double>(&v)) return numText(*d, 6);
  if (auto s = std::get_if<std::string>(&v)) return *s;
  return std::get<bool>(v) ? "1" : "0";
}

std::shared_ptr<const Output> Ctx::input(const std::string& id, Kind want, std::string& err) {
  auto it = byId.find(id);
  if (id.empty() || it == byId.end()) { err = "missing input"; return nullptr; }
  auto out = eval(*it->second);
  bool ok = out && (out->kind == want || (want == Kind::Curve && out->kind == Kind::Profiles) ||
                    (want == Kind::Solid && out->kind == Kind::Gems && !out->solid.pos.empty()) ||  // a halo / pavé's own metal
                    (want == Kind::None && (out->kind == Kind::Curve || out->kind == Kind::Solid || out->kind == Kind::Gems)));
  if (!ok) { err = "input has the wrong type"; return nullptr; }
  if (!out->error.empty()) { err = "input has an error"; return nullptr; }
  return out;
}

std::shared_ptr<const Output> Ctx::eval(const Node& n) {
  if (auto it = outs.find(n.id); it != outs.end()) return it->second;
  const BuilderDef* def = builder(n.type);
  auto fail = [&](std::string e) { auto o = std::make_shared<Output>(); o->error = std::move(e); outs[n.id] = o; hashes[n.id] = "err"; return o; };
  if (!def) return fail("unknown builder " + n.type);
  if (visiting.count(n.id)) return fail("circular reference");
  if (depth >= kMaxDepth) return fail("more than " + std::to_string(kMaxDepth) + " linked steps");
  struct Deeper { int& d; explicit Deeper(int& x) : d(++x) {} ~Deeper() { --d; } } deeper(depth);
  visiting.insert(n.id);

  // hash = own params + hashes of everything upstream → unchanged subtrees are reused
  std::string h = n.type;
  for (auto& [k, v] : n.p) h += "|" + k + "=" + valueStr(v);
  for (auto& pd : def->params) {
    if (pd.kind != PKind::Ref && pd.kind != PKind::RefList) continue;
    for (auto& id : n.list(pd.key)) {
      if (auto it = byId.find(id); it != byId.end()) { eval(*it->second); h += "#" + hashes[id]; }
    }
  }
  visiting.erase(n.id);
  h = digest(h);  // fixed size: otherwise every key carries its whole history and memory grows with depth²
  hashes[n.id] = h;

  auto& entry = g.cache_[n.id];
  if (entry.out && entry.hash == h) return outs[n.id] = entry.out;
  Output o;
  try {
    o = def->build(n, *this);
    double sc;
    bool ident;
    Frame xf = nodeXform(n, sc, ident);
    if (!ident && o.error.empty()) o = bu::transformOutput(o, xf, sc, false);  // gumball move/rotate/scale
  } catch (const std::exception& e) { o = Output{}; o.error = e.what(); }
  if (o.error.empty() && (o.solid.tris() > kMaxStepTris || o.gems.size() > kMaxStepGems)) {  // backstop for every builder
    o = Output{};
    o.error = "too large: this step makes more than " + std::to_string(kMaxStepTris / 1000000) + " million triangles or " + std::to_string(kMaxStepGems) +
              " stones";
  }
  if (o.error.empty() && ((o.kind == Kind::Solid && o.solid.pos.empty()) || (o.kind == Kind::Gems && o.gems.empty()))) {
    static const std::map<std::string, std::string> why = {
        {"boolean", "nothing is left: the solids don't overlap"},
        {"revolve", "the profile has no area around this axis: draw it in the Front or Right view, beside the axis"},
        {"scoop", "the piece is too thin to hollow"},
        {"cylinder", "the hole is as wide as the cylinder"}};
    auto it = why.find(n.type);
    o.error = it != why.end() ? it->second : (o.kind == Kind::Gems ? "no stones fit: check the sizes and the input" : "nothing was made: check the inputs");
  }
  auto sp = std::make_shared<const Output>(std::move(o));
  entry = {h, sp};
  return outs[n.id] = sp;
}

Result Graph::evaluate(const std::vector<Node>& nodes) {
  auto t0 = std::chrono::steady_clock::now();
  std::map<std::string, const Node*> byId;
  for (auto& n : nodes) byId[n.id] = &n;
  std::map<std::string, std::string> hashes;
  std::map<std::string, std::shared_ptr<const Output>> outs;
  std::set<std::string> visiting;
  Ctx ctx{*this, byId, hashes, outs, visiting};
  // inputs before the steps that use them, found without recursion: a file may list a long history in any order
  std::vector<const Node*> inputsFirst;
  {
    auto refsOf = [](const Node& n) {
      std::vector<std::string> out;
      if (const BuilderDef* d = builder(n.type))
        for (auto& pd : d->params)
          if (pd.kind == PKind::Ref || pd.kind == PKind::RefList) for (auto& id : n.list(pd.key)) out.push_back(id);
      return out;
    };
    struct Frame_ { const Node* n; std::vector<std::string> refs; size_t next = 0; };
    std::set<std::string> seen;
    std::vector<Frame_> stack;
    for (auto& root : nodes) {
      if (!seen.insert(root.id).second) continue;
      stack.push_back({&root, refsOf(root)});
      while (!stack.empty()) {
        Frame_& f = stack.back();
        if (f.next < f.refs.size()) {
          auto it = byId.find(f.refs[f.next++]);
          if (it != byId.end() && seen.insert(it->first).second) stack.push_back({it->second, refsOf(*it->second)});
          continue;
        }
        inputsFirst.push_back(f.n);
        stack.pop_back();
      }
    }
  }
  for (auto* n : inputsFirst) ctx.eval(*n);
  // drop cache entries for deleted nodes
  for (auto it = cache_.begin(); it != cache_.end();) it = byId.count(it->first) ? std::next(it) : cache_.erase(it);

  Result r;
  for (auto& n : nodes) {
    r.kinds[n.id] = outs[n.id]->kind;
    if (outs[n.id]->kind == Kind::Curve && outs[n.id]->curve && !outs[n.id]->curve->closed) r.openCurves.insert(n.id);
    if (outs[n.id]->kind == Kind::Curve && outs[n.id]->curve) r.curveLength[n.id] = outs[n.id]->curve->length;  // Analyze ▸ Length
    if (outs[n.id]->error.empty()) if (auto h = handlesFor(n, *outs[n.id]); !h.empty()) r.handles[n.id] = std::move(h);
  }
  // auto-hide: inputs consumed by booleans / transforms (Matrix "Auto-Hide")
  std::set<std::string> hidden;
  for (auto& n : nodes) {
    if (n.flag("hideInput")) { hidden.insert(n.str("input")); if (n.p.count("object")) hidden.insert(n.str("object")); }
    if (n.type == "boolean" && n.flag("hideInputs")) { hidden.insert(n.str("a")); for (auto& id : n.list("b")) hidden.insert(id); }
  }
  // seat cutters of every auto-seat gem node, and finger-hole cylinders of every ring rail
  struct Cutter { std::string gemNode; Manifold m; };
  std::vector<Cutter> cutters;
  std::vector<Manifold> fingers;
  // The hole a seat drills below the culet must never stop just short of the far side: that leaves a skin of metal
  // too thin to cast. So it is sized per stone against the metal under it (not settings, which hold their stones).
  for (auto& n : nodes) {
    auto& o = outs[n.id];
    if (o->error.empty() && n.type == "ringRail" && o->curve) {
      double rr = len(o->curve->pts[0]);
      fingers.push_back(Manifold::Cylinder(200, rr - 0.002, rr - 0.002, 256, true).Rotate(90, 0, 0));  // along Y (finger axis)
    }
  }
  // As it will be printed: finger holes already cut, and the parts joined, so that inside / outside along a ray holds
  // where parts overlap (two overlapping solids would count as outside). Only needed when a stone seats itself.
  Mesh seatable;
  if (std::any_of(nodes.begin(), nodes.end(), [&](const Node& n) { auto& o = outs[n.id]; return o->error.empty() && o->autoSeat && !o->gems.empty(); })) {
    std::vector<Manifold> ms;
    for (auto& n : nodes) {
      auto& o = outs[n.id];
      if (!o->error.empty() || !n.visible || hidden.count(n.id) || o->solid.empty() || o->metal == "cutter" || !o->owns.empty()) continue;
      Manifold m = toManifold(o->solid);
      for (auto& f : fingers) if (m.BoundingBox().DoesOverlap(f.BoundingBox())) m = m - f;
      ms.push_back(m);
    }
    if (!ms.empty()) seatable = fromManifold(ms.size() == 1 ? ms[0] : Manifold::BatchBoolean(ms, manifold::OpType::Add));
  }
  const Bvh under(seatable);
  struct Hole { double depth, ratio; };
  auto holeFor = [&](const GemInst& gi) {
    constexpr double kDefault = 1.5, kFloor = 0.8, kMin = 0.2;  // kFloor: metal left under a blind hole (silver's minimum wall)
    const GemTemplate& t = gemTemplate(gi.spec);
    const V3 culet = gi.frame.apply({0, 0, -(t.girdle / 2 + t.pav)});
    const auto h = under.hits(culet, -gi.frame.z, 1e-6);
    if (h.size() % 2 == 0 && (h.empty() || h[0] > 0.3)) return Hole{0, 0.42};  // the culet is in the open, clear of metal: no hole
    const double exit = h.size() % 2 ? h[0] : h.size() > 1 ? h[1] : 1e9;  // inside: first crossing; just above: far side of the slab
    double depth = exit >= kDefault + kFloor ? kDefault : exit >= kMin + kFloor ? exit - kFloor : exit + 0.5;  // too thin for a floor: go through
    depth = std::round(depth * 10) / 10;  // 0.1 mm steps keep the number of distinct cutters small
    // Its width against the sides of the metal around it (a narrow shank): either a full wall is left beside the hole,
    // or the hole cuts cleanly through the side at 45° or more. In between, the hole grazes the side and leaves a
    // knife-thin sliver. Room = distance from the hole's axis to the side of the metal, per depth and direction.
    constexpr double kWall = 0.6, kDefaultRatio = 0.42, kCuletRatio = 0.15;  // kCuletRatio: still clears the culet tip
    struct Fit { double narrowest = kDefaultRatio, widest = 0; bool severs = false; };  // radius as a share of the outline's
    auto fit = [&](double d) {
      Fit f;
      for (const double at : {-0.5 * t.pav, -t.pav, -t.pav - d * 0.5, -t.pav - d + 0.05}) {
        int roomy = 0, tight = 0;
        for (int k = 0; k < 16; k++) {
          const double a = 2 * PI * k / 16, reach = std::max(0.1, bu::outlineRadius(t.outline, a)) * 1.03;  // hole edge = outline × ratio
          const auto x = under.hits(gi.frame.apply({0, 0, -t.girdle / 2 + at}), gi.frame.x * std::cos(a) + gi.frame.y * std::sin(a), 1e-6);
          if (x.size() % 2 == 0) continue;  // not inside the metal here
          const double room = x[0], inside = (room - kWall) / reach;
          if (inside >= kCuletRatio) f.narrowest = std::min(f.narrowest, inside), roomy++;
          else f.widest = std::max(f.widest, std::min(1.0, room * 1.42 / reach)), tight++;  // through the side: r ≥ √2 · room
        }
        if (tight && !roomy && at < -t.pav - 1e-9) f.severs = true;  // narrow all round below the culet (a post, a wire)
      }
      return f;
    };
    Fit f = fit(depth);
    if (f.severs) f = fit(depth = std::min(depth, 0.3));  // a hole would cut it in two: only clear the culet tip
    const double ratio = f.widest > 0 ? std::ceil(f.widest * 50) / 50 : std::floor(f.narrowest * 50) / 50;  // 0.02 steps
    return Hole{depth, ratio};
  };
  for (auto& n : nodes) {
    auto& o = outs[n.id];
    if (!o->error.empty()) { r.stats.errors.push_back(n.name + ": " + o->error); continue; }
    if (o->autoSeat && !o->gems.empty()) {
      std::vector<Manifold> ms;
      for (auto& gi : o->gems) {
        const Hole hole = holeFor(gi);
        ms.push_back(toManifold(transform(gemCutter(gi.spec, CutStyle::Open, 12, hole.depth, 1.03, hole.ratio), gi.frame)));
      }
      cutters.push_back({n.id, Manifold::BatchBoolean(ms, manifold::OpType::Add)});
    }
  }

  std::vector<std::pair<std::string, Manifold>> metals;  // (metal key, cut solid) in node order
  for (auto& n : nodes) {
    auto& o = outs[n.id];
    if (!o->error.empty() || !n.visible || hidden.count(n.id)) continue;
    if (!o->lines.empty()) {
      Part part{n.id, Part::Line};
      part.lines = o->lines;
      r.parts.push_back(std::move(part));
    }
    for (auto& [at, text] : o->labels) r.labels.push_back({n.id, at, text});
    if (!o->gems.empty()) {
      std::map<std::string, Part> bySpec;  // one draw per gem template
      for (auto& gi : o->gems) {
        auto [it, fresh] = bySpec.try_emplace(gi.spec.key(), Part{n.id, Part::Gem, gi.spec.stone});
        const GemTemplate& t = gemTemplate(gi.spec);
        if (fresh) it->second.mesh = t.mesh;
        it->second.frames.push_back(gi.frame);
        it->second.weight += t.carat;
        it->second.volume += t.volume;
        it->second.count++;
      }
      for (auto& [k, p] : bySpec) { r.stats.carats += p.weight; r.stats.stones += p.count; r.parts.push_back(std::move(p)); }
    }
    if (!o->solid.empty() && o->metal == "cutter") {  // tool solid: shown in red, never weighed or printed
      Part part{n.id, Part::Tool, "cutter"};
      part.mesh = o->solid;
      r.parts.push_back(std::move(part));
    } else if (!o->solid.empty()) {
      Manifold m = toManifold(o->solid);
      auto box = m.BoundingBox();
      for (auto& c : cutters) if (!o->owns.count(c.gemNode) && c.gemNode != n.id && box.DoesOverlap(c.m.BoundingBox())) m = m - c.m;
      for (auto& f : fingers) if (box.DoesOverlap(f.BoundingBox())) m = m - f;
      Part part{n.id, Part::Metal, o->metal};
      part.mesh = fromManifold(m);
      part.volume = m.Volume();
      metals.push_back({o->metal, m});
      r.parts.push_back(std::move(part));
    }
  }

  // union per metal; overlap between two-tone parts counts once (earlier node wins)
  Manifold acc;
  std::vector<std::string> order;
  for (auto& [k, m] : metals) if (std::find(order.begin(), order.end(), k) == order.end()) order.push_back(k);
  for (auto& key : order) {
    std::vector<Manifold> same;
    for (auto& [k, m] : metals) if (k == key) same.push_back(m);
    Manifold g = Manifold::BatchBoolean(same, manifold::OpType::Add);
    double own = (g - acc).Volume();
    r.stats.gramsByMetal[key] += own / 1000 * metal(key).density;
    acc = acc + g;
  }
  for (auto& part : r.parts)
    if (part.role == Part::Metal) part.weight = part.volume / 1000 * metal(part.material).density;
  r.stats.metalVolume = acc.Volume();
  for (auto& [k, g] : r.stats.gramsByMetal) r.stats.metalGrams += g;
  r.stats.hasMetal = !acc.IsEmpty();  // an empty manifold reports NoError too
  r.stats.watertight = r.stats.hasMetal && acc.Status() == Manifold::Error::NoError;
  r.metalUnion = fromManifold(acc);
  for (auto& p : r.parts) r.stats.tris += p.mesh.tris() * std::max<size_t>(1, p.frames.size());
  r.stats.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  return r;
}

}  // namespace facet
