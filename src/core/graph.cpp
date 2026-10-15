#include "graph.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <sstream>

#include "builder_util.h"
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

static std::string valueStr(const Value& v) {
  if (auto d = std::get_if<double>(&v)) { char b[32]; std::snprintf(b, sizeof b, "%.6g", *d); return b; }
  if (auto s = std::get_if<std::string>(&v)) return *s;
  return std::get<bool>(v) ? "1" : "0";
}

std::shared_ptr<const Output> Ctx::input(const std::string& id, Kind want, std::string& err) {
  auto it = byId.find(id);
  if (id.empty() || it == byId.end()) { err = "missing input"; return nullptr; }
  auto out = eval(*it->second);
  bool ok = out && (out->kind == want || (want == Kind::Curve && out->kind == Kind::Profiles) ||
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
  for (auto& n : nodes) ctx.eval(n);
  // drop cache entries for deleted nodes
  for (auto it = cache_.begin(); it != cache_.end();) it = byId.count(it->first) ? std::next(it) : cache_.erase(it);

  Result r;
  for (auto& n : nodes) {
    r.kinds[n.id] = outs[n.id]->kind;
    if (outs[n.id]->kind == Kind::Curve && outs[n.id]->curve && !outs[n.id]->curve->closed) r.openCurves.insert(n.id);
    if (outs[n.id]->error.empty()) if (auto h = handlesFor(n, *outs[n.id]); !h.empty()) r.handles[n.id] = std::move(h);
  }
  // auto-hide: inputs consumed by booleans / transforms (Matrix "Auto-Hide")
  std::set<std::string> hidden;
  for (auto& n : nodes) {
    if (n.flag("hideInput")) hidden.insert(n.str("input"));
    if (n.type == "boolean" && n.flag("hideInputs")) { hidden.insert(n.str("a")); for (auto& id : n.list("b")) hidden.insert(id); }
  }
  // seat cutters of every auto-seat gem node, and finger-hole cylinders of every ring rail
  struct Cutter { std::string gemNode; Manifold m; };
  std::vector<Cutter> cutters;
  std::vector<Manifold> fingers;
  for (auto& n : nodes) {
    auto& o = outs[n.id];
    if (!o->error.empty()) { r.stats.errors.push_back(n.name + ": " + o->error); continue; }
    if (o->autoSeat && !o->gems.empty()) {
      std::vector<Manifold> ms;
      for (auto& gi : o->gems) ms.push_back(toManifold(transform(gemCutter(gi.spec, CutStyle::Open, 12, 1.5), gi.frame)));
      cutters.push_back({n.id, Manifold::BatchBoolean(ms, manifold::OpType::Add)});
    }
    if (n.type == "ringRail" && o->curve) {
      double rr = len(o->curve->pts[0]);
      fingers.push_back(Manifold::Cylinder(200, rr - 0.002, rr - 0.002, 256, true).Rotate(90, 0, 0));  // along Y (finger axis)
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
  r.stats.watertight = acc.Status() == Manifold::Error::NoError;
  r.metalUnion = fromManifold(acc);
  for (auto& p : r.parts) r.stats.tris += p.mesh.tris() * std::max<size_t>(1, p.frames.size());
  r.stats.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  return r;
}

}  // namespace facet
