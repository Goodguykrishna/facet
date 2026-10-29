#include "Document.h"
#include <algorithm>
#include "core/data.h"
#include "core/exchange.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QStandardPaths>
#include <QUuid>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <tuple>

using namespace facet;

// Builds run in their own pool so the threads get a full-size stack (macOS gives secondary threads 512 KB).
static QThreadPool* evalPool() {
  static QThreadPool* pool = [] {
    auto* p = new QThreadPool(QCoreApplication::instance());  // goes with the app, after any running build finishes
    p->setStackSize(8u << 20);
    return p;
  }();
  return pool;
}

// Undo snapshots repeat the whole design, so a value this big (an imported mesh) is kept beside the JSON and shared.
static constexpr size_t kBigValueBytes = 64 << 10;
static constexpr size_t kMaxUndoSteps = 500;

Document::Document(QObject* parent) : QObject(parent) {
  connect(&watcher_, &QFutureWatcher<std::shared_ptr<const Result>>::finished, this, [this] {
    result_ = watcher_.result();
    builtRev_ = runningRev_;
    busy_ = false;
    if (builtRev_ == rev_ && !pending_) force_ = false;
    if (force_ && !pending_ && builtRev_ != rev_) pending_ = true;  // forced but something changed meanwhile: once more
    emit evaluated();
    if (pending_) { pending_ = false; rebuild(); }
  });
  connect(&recoveryTimer_, &QTimer::timeout, this, [this] { writeRecovery(); });  // runs once enableRecovery() starts it
  newDesign();
}

Document::~Document() { dropRecovery(); }  // closed normally (saved or discarded): nothing to recover

Node* Document::node(const QString& id) {
  for (auto& n : nodes_) if (QString::fromStdString(n.id) == id) return &n;
  return nullptr;
}

void Document::setDynamicPower(bool on) {
  if (power_ == on) return;
  power_ = on;
  if (on && !resultMatchesNodes()) { --rev_; rebuild(); }  // catch up once
}
void Document::buildNow() {
  if (resultMatchesNodes()) return;
  force_ = true;  // until a result matches the nodes, even with Dynamic Power off
  if (!busy_) { --rev_; rebuild(); }
}
void Document::rebuild() {
  ++rev_;  // every change asks for a build; the result is current only when it was built from the latest one
  if (!power_ && !force_) return;  // Dynamic Power off: remembered (rev_), built when it comes back on
  if (busy_) { pending_ = true; return; }
  runningRev_ = rev_;  // coalesce: only the latest state gets built next
  busy_ = true;
  auto snapshot = nodes_;
  for (auto& n : snapshot) {  // hidden layers hide their objects (and leave the printed solid)
    QString lid = layerOf(n);
    for (auto& l : layers_) if (l.id == lid && !l.visible) n.visible = false;
  }
  // the build owns everything it touches (engine + copy of the nodes), never this Document
  watcher_.setFuture(QtConcurrent::run(evalPool(), [engine = engine_, snapshot]() -> std::shared_ptr<const Result> {
    std::lock_guard<std::mutex> lock(engine->mu);
    try {
      return std::make_shared<const Result>(engine->graph.evaluate(snapshot));
    } catch (const std::exception& e) {  // a kernel exception must not reach the UI thread
      auto r = std::make_shared<Result>();
      r->stats.errors.push_back(std::string("rebuild failed: ") + e.what());
      return r;
    }
  }));
}

// Proxy Gem: the stone settings a proxy copies from its base
static const std::set<std::string> kGemKeys{"cut", "shape", "L", "W", "taper", "depth", "stone", "detail", "table", "crown", "girdle", "rows", "culet"};
void Document::followBase(const std::string& baseId) {
  const Node* base = nullptr;
  for (auto& n : nodes_) if (n.id == baseId) base = &n;
  if (!base) return;
  for (auto& n : nodes_) {
    auto it = n.p.find("_proxy");
    auto* b = it == n.p.end() ? nullptr : std::get_if<std::string>(&it->second);
    if (!b || *b != baseId) continue;
    for (auto& k : kGemKeys) if (base->p.count(k) && n.p.count(k)) n.p[k] = base->p.at(k);
  }
}
QStringList Document::proxyOf(const QString& baseId) const {
  QStringList out;
  for (auto& n : nodes_)
    if (auto it = n.p.find("_proxy"); it != n.p.end())
      if (auto* b = std::get_if<std::string>(&it->second); b && QString::fromStdString(*b) == baseId) out << QString::fromStdString(n.id);
  return out;
}
void Document::makeProxies(const QString& baseId, const QStringList& ids) {
  if (!editing_.isEmpty()) acceptEdit();
  for (auto& n : nodes_)
    if (ids.contains(QString::fromStdString(n.id)) && QString::fromStdString(n.id) != baseId && n.p.count("shape")) n.p["_proxy"] = baseId.toStdString();
  followBase(baseId.toStdString());
  dirty_ = true;
  commit();
  emit structureChanged();
  emit paramsChanged();
  rebuild();
}
void Document::unlinkProxy(const QStringList& ids) {
  bool any = false;
  for (auto& n : nodes_) if (ids.contains(QString::fromStdString(n.id)) && n.p.erase("_proxy")) any = true;
  if (!any) return;
  dirty_ = true;
  commit();
  emit structureChanged();
}
void Document::setParamOn(const QStringList& ids, const std::string& key, const Value& v) {
  if (!editing_.isEmpty()) acceptEdit();
  bool any = false;
  for (auto& n : nodes_) if (ids.contains(QString::fromStdString(n.id)) && n.p.count(key)) { n.p[key] = v; any = true; }
  if (!any) return;
  if (kGemKeys.count(key)) for (auto& id : ids) followBase(id.toStdString());
  dirty_ = true;
  emit paramsChanged();
  rebuild();
  commit();
}
void Document::setParam(const QString& id, const std::string& key, const Value& v, bool live) {
  Node* n = node(id);
  if (!n) return;
  // switching the size system keeps the same finger: US 7 becomes EU 54.4, not EU 7
  if (key == "region" && n->p.count("size") && std::holds_alternative<std::string>(v) && n->str("region") != std::get<std::string>(v))
    n->p["size"] = facet::convertSize(n->num("size"), n->str("region"), std::get<std::string>(v));
  n->p[key] = v;
  if (kGemKeys.count(key)) followBase(n->id);  // its proxies follow
  dirty_ = true;
  emit paramsChanged();
  rebuild();
  if (!live) commit();
}

void Document::defaultLayers() {
  layers_ = {{"metal", "Metal", QColor(232, 192, 104)}, {"gems", "Gems", QColor(120, 190, 255)}, {"curves", "Curves", QColor(40, 40, 40)},
             {"cutters", "Cutters", QColor(205, 60, 50)}, {"default", "Default", QColor(200, 200, 200)}};
  currentLayer_.clear();
}
QString Document::layerOf(const Node& n) const {
  auto it = n.p.find("_layer");
  if (it != n.p.end() && std::holds_alternative<std::string>(it->second)) {
    QString l = QString::fromStdString(std::get<std::string>(it->second));
    for (auto& x : layers_) if (x.id == l) return l;
  }
  Kind k = kindOf(n);
  if (n.p.count("metal") && n.str("metal") == "cutter") return "cutters";
  return k == Kind::Gems ? "gems" : (k == Kind::Curve || k == Kind::Profiles) ? "curves" : k == Kind::Solid ? "metal" : "default";
}
bool Document::isLocked(const QString& nodeId) const {
  for (auto& n : nodes_)
    if (QString::fromStdString(n.id) == nodeId) {
      QString lid = layerOf(n);
      for (auto& l : layers_) if (l.id == lid) return l.locked;
    }
  return false;
}
QString Document::addLayer(const QString& name, QColor color) {
  QString id = "L" + QString::number(QDateTime::currentMSecsSinceEpoch() % 1000000000);
  layers_.push_back({id, name, color});
  dirty_ = true;
  emit layersChanged();
  return id;
}
void Document::removeLayer(const QString& id) {
  std::erase_if(layers_, [&](const Layer& l) { return l.id == id; });
  for (auto& n : nodes_) if (n.str("_layer") == id.toStdString()) n.p.erase("_layer");
  if (currentLayer_ == id) currentLayer_.clear();
  dirty_ = true;
  emit layersChanged();
  rebuild();
}
void Document::updateLayer(const QString& id, const Layer& l) {
  for (auto& x : layers_) if (x.id == id) { bool vis = x.visible != l.visible; x = l; x.id = id; dirty_ = true; emit layersChanged(); if (vis) rebuild(); emit structureChanged(); }
}
void Document::assignLayer(const QString& nodeId, const QString& layerId) {
  if (Node* n = node(nodeId)) { n->p["_layer"] = layerId.toStdString(); dirty_ = true; commit(); emit layersChanged(); rebuild(); }
}

QString Document::addNodeWith(const std::string& type, const std::map<std::string, Value>& params, bool autoWire) {
  const BuilderDef* def = builder(type);
  if (!def) return {};
  Node n{"n" + std::to_string(nextId_++), type, def->label, true, def->defaults};
  for (auto& [k, v] : newDefaults_)  // Settings defaults (only parameters this builder has; never "cutter" metal)
    if (n.p.count(k) && !(k == "metal" && n.str("metal") == "cutter")) n.p[k] = v;
  for (auto& [k, v] : params) n.p[k] = v;
  if (autoWire)
    for (auto& pd : def->params) {
      if (pd.kind != PKind::Ref && pd.kind != PKind::RefList) continue;
      if (params.count(pd.key)) continue;
      std::vector<std::string> matches;
      for (auto& x : nodes_) {
        Kind k = kindOf(x);
        if (pd.accepts == Kind::None ? (k == Kind::Curve || k == Kind::Solid || k == Kind::Gems) : k == pd.accepts) matches.push_back(x.id);
      }
      if (matches.size() == 1) n.p[pd.key] = matches.front();  // only when there is no doubt
    }
  if (!currentLayer_.isEmpty()) n.p["_layer"] = currentLayer_.toStdString();
  // a Boolean is named by what it does (Union / Difference / Intersection), as its command is
  if (type == "boolean")
    if (auto* op = std::get_if<std::string>(&n.p["op"]); op && !op->empty()) n.name = std::string(1, char(std::toupper((*op)[0]))) + op->substr(1);
  int same = 0;
  for (auto& x : nodes_) same += x.type == type && x.name.rfind(n.name, 0) == 0;
  if (same) n.name += " " + std::to_string(same + 1);
  if (!editing_.isEmpty()) acceptEdit();
  nodes_.push_back(n);
  selected_ = QString::fromStdString(n.id);
  dirty_ = true;
  commit();
  beginEdit(selected_, true);
  rebuild();
  return selected_;
}
void Document::setParams(const QString& id, const std::map<std::string, Value>& params, bool live) {
  Node* n = node(id);
  if (!n) return;
  for (auto& [k, v] : params) n->p[k] = v;
  followBase(n->id);
  dirty_ = true;
  emit paramsChanged();
  rebuild();
  if (!live) commit();
}

QString Document::addNode(const std::string& type) {
  const BuilderDef* def = builder(type);
  if (!def) return {};
  Node n{"n" + std::to_string(nextId_++), type, def->label, true, def->defaults};
  // auto-wire inputs: prefer the selection, else the most recent node of the right kind
  for (auto& pd : def->params) {
    if (pd.kind != PKind::Ref && pd.kind != PKind::RefList) continue;
    auto fits = [&](const Node& x) {
      Kind k = kindOf(x);
      return pd.accepts == Kind::None ? (k == Kind::Curve || k == Kind::Solid || k == Kind::Gems) : k == pd.accepts;
    };
    std::vector<std::string> matches;
    for (auto& x : nodes_) if (fits(x)) matches.push_back(x.id);
    if (matches.empty()) continue;
    if (pd.kind == PKind::RefList && type == "boolean") continue;  // tools are chosen explicitly
    if (pd.kind == PKind::RefList) {
      std::string all;
      for (auto& m : matches) all += (all.empty() ? "" : ",") + m;
      n.p[pd.key] = all;
    } else {
      Node* sel = node(selected_);
      n.p[pd.key] = sel && fits(*sel) ? sel->id : matches.back();
    }
  }
  int same = 0;
  for (auto& x : nodes_) same += x.type == type;
  if (same) n.name += " " + std::to_string(same + 1);
  nodes_.push_back(n);
  selected_ = QString::fromStdString(n.id);
  dirty_ = true;
  commit();
  emit structureChanged();
  rebuild();
  return selected_;
}

void Document::removeNode(const QString& id) {
  if (editing_ == id) { editing_.clear(); emit editChanged(); }
  std::erase_if(nodes_, [&](const Node& n) { return QString::fromStdString(n.id) == id; });
  if (selected_ == id) selected_.clear();  // like MatrixGold: nothing is selected after a delete
  selection_.removeAll(id);
  dirty_ = true;
  commit();
  emit structureChanged();
  rebuild();
}

QString Document::duplicateNode(const QString& id) {
  if (!editing_.isEmpty()) acceptEdit();
  Node* src = node(id);
  if (!src) return {};
  Node n = *src;
  n.id = "n" + std::to_string(nextId_++);
  n.name += " copy";
  nodes_.push_back(n);
  selected_ = QString::fromStdString(n.id);
  dirty_ = true;
  commit();
  emit structureChanged();
  rebuild();
  return selected_;
}

void Document::renameNode(const QString& id, const QString& name) {
  if (Node* n = node(id)) { n->name = name.toStdString(); dirty_ = true; commit(); emit structureChanged(); }
}
void Document::setVisible(const QString& id, bool v) {
  if (Node* n = node(id)) { n->visible = v; dirty_ = true; commit(); emit structureChanged(); rebuild(); }
}
void Document::select(const QString& id) {
  const QStringList group = groupMembers(groupOf(id));
  if (!group.isEmpty()) {  // MatrixGold: a grouped object brings its whole group; the clicked one stays active
    QStringList sel = group;
    sel.removeAll(id);
    sel << id;
    if (selection() == sel && selected_ == id) return;
    setSelection(sel);
    return;
  }
  if (selected_ == id && selection().size() <= 1) return;
  selected_ = id;
  selection_.clear();
  emit structureChanged();
}
QString Document::groupOf(const QString& id) const {
  for (auto& n : nodes_)
    if (QString::fromStdString(n.id) == id) {
      auto it = n.p.find("_group");
      auto* g = it == n.p.end() ? nullptr : std::get_if<std::string>(&it->second);
      return g ? QString::fromStdString(*g) : QString();
    }
  return {};
}
QStringList Document::groupMembers(const QString& g) const {
  QStringList out;
  if (g.isEmpty()) return out;
  for (auto& n : nodes_)
    if (auto it = n.p.find("_group"); it != n.p.end())
      if (auto* v = std::get_if<std::string>(&it->second); v && QString::fromStdString(*v) == g) out << QString::fromStdString(n.id);
  return out;
}
QString Document::groupNodes(const QStringList& ids) {
  if (ids.size() < 2) return {};
  if (!editing_.isEmpty()) acceptEdit();
  int next = 1;  // g1, g2…: the first number no group uses
  for (auto& n : nodes_) if (auto it = n.p.find("_group"); it != n.p.end()) if (auto* g = std::get_if<std::string>(&it->second); g && g->size() > 1) next = std::max(next, std::atoi(g->c_str() + 1) + 1);
  const std::string g = "g" + std::to_string(next);
  for (auto& n : nodes_) if (ids.contains(QString::fromStdString(n.id))) n.p["_group"] = g;
  dirty_ = true;
  commit();
  emit structureChanged();
  return QString::fromStdString(g);
}
void Document::ungroup(const QStringList& ids) {
  bool any = false;
  for (auto& n : nodes_) if (ids.contains(QString::fromStdString(n.id)) && n.p.erase("_group")) any = true;
  if (!any) return;
  dirty_ = true;
  commit();
  emit structureChanged();
}
QStringList Document::selection() const {
  auto exists = [this](const QString& id) { return std::any_of(nodes_.begin(), nodes_.end(), [&](const Node& n) { return QString::fromStdString(n.id) == id; }); };
  QStringList out;
  if (!selected_.isEmpty() && selection_.contains(selected_)) {
    for (auto& id : selection_) if (id != selected_ && exists(id) && !out.contains(id)) out << id;
  }
  if (!selected_.isEmpty() && exists(selected_)) out << selected_;
  return out;
}
void Document::toggleSelect(const QString& id) {
  if (id.isEmpty()) return;
  QStringList cur = selection();
  QStringList set = groupMembers(groupOf(id));  // a group comes and goes as one
  if (set.isEmpty()) set = {id};
  if (cur.contains(id)) { for (auto& x : set) cur.removeAll(x); }
  else { set.removeAll(id); set << id; for (auto& x : set) if (!cur.contains(x)) cur << x; }
  setSelection(cur);
}
void Document::setSelection(const QStringList& ids) {
  selection_ = ids;
  selected_ = ids.isEmpty() ? QString() : ids.last();
  emit structureChanged();
}
void Document::removeNodes(const QStringList& ids) {
  if (ids.isEmpty()) return;
  if (ids.contains(editing_)) { editing_.clear(); emit editChanged(); }
  std::erase_if(nodes_, [&](const Node& n) { return ids.contains(QString::fromStdString(n.id)); });
  selection_.clear();
  if (ids.contains(selected_)) selected_.clear();  // like MatrixGold: nothing is selected after a delete
  dirty_ = true;
  commit();
  emit structureChanged();
  rebuild();
}
QStringList Document::duplicateNodes(const QStringList& ids) {
  std::vector<Node> src;
  for (auto& n : nodes_) if (ids.contains(QString::fromStdString(n.id))) src.push_back(n);  // in design order: inputs first
  return pasteNodes(src, " copy");
}
QStringList Document::pasteNodes(std::vector<Node> src, const std::string& suffix) {
  if (!editing_.isEmpty()) acceptEdit();
  // new ids; references inside the set follow the copies (a copied head holds the copied stone), others stay
  std::map<std::string, std::string> remap, regroup;
  for (auto& n : src) remap[n.id] = "n" + std::to_string(nextId_++);
  int nextGroup = 1;  // copied groups become new groups of the copies
  for (auto& n : nodes_) if (auto it = n.p.find("_group"); it != n.p.end()) if (auto* g = std::get_if<std::string>(&it->second); g && g->size() > 1) nextGroup = std::max(nextGroup, std::atoi(g->c_str() + 1) + 1);
  std::map<std::string, int> copiedOf;
  for (auto& n : src) if (auto it = n.p.find("_group"); it != n.p.end()) if (auto* g = std::get_if<std::string>(&it->second)) copiedOf[*g]++;
  for (auto& n : src)
    if (auto it = n.p.find("_group"); it != n.p.end())
      if (auto* g = std::get_if<std::string>(&it->second)) {
        if (copiedOf[*g] < 2) { n.p.erase(it); continue; }  // one member alone is no group
        if (!regroup.count(*g)) regroup[*g] = "g" + std::to_string(nextGroup++);
        it->second = regroup[*g];
      }
  QStringList out;
  for (auto& n : src) {
    if (const BuilderDef* def = builder(n.type)) {
      for (auto& pd : def->params) {
        if ((pd.kind != PKind::Ref && pd.kind != PKind::RefList) || !n.p.count(pd.key)) continue;
        auto* v = std::get_if<std::string>(&n.p[pd.key]);
        if (!v) continue;
        QStringList parts = QString::fromStdString(*v).split(',', Qt::SkipEmptyParts);
        for (auto& part : parts) if (auto it = remap.find(part.trimmed().toStdString()); it != remap.end()) part = QString::fromStdString(it->second);
        *v = parts.join(',').toStdString();
      }
    }
    if (auto it = n.p.find("_proxy"); it != n.p.end())  // a copied base takes its copied proxies along
      if (auto* b = std::get_if<std::string>(&it->second); b && remap.count(*b)) *b = remap[*b];
    n.id = remap[n.id];
    n.name += suffix;
    nodes_.push_back(n);
    out << QString::fromStdString(n.id);
  }
  if (out.isEmpty()) return out;
  selection_ = out;
  selected_ = out.last();
  dirty_ = true;
  commit();
  emit structureChanged();
  rebuild();
  return out;
}
void Document::setVisible(const QStringList& ids, bool v) {
  bool any = false;
  for (auto& n : nodes_) if (ids.contains(QString::fromStdString(n.id)) && n.visible != v) { n.visible = v; any = true; }
  if (!any) return;
  dirty_ = true;
  commit();
  emit structureChanged();
  rebuild();
}

void Document::commit() {
  if (!editing_.isEmpty()) return;  // a Dynamic Command session becomes one step when accepted
  Snapshot snap = snapshot();
  if (pos_ >= 0 && history_[pos_] == snap) return;
  history_.resize(pos_ + 1);
  history_.push_back(snap);
  if (history_.size() > kMaxUndoSteps) history_.erase(history_.begin(), history_.end() - kMaxUndoSteps);  // oldest steps go first
  pos_ = int(history_.size()) - 1;
}
void Document::beginEdit(const QString& id, bool created) {
  if (!editing_.isEmpty()) acceptEdit();
  if (!node(id)) return;
  if (created && pos_ > 0) history_.resize(pos_--);  // creating it is part of the session: Esc removes it
  editBase_ = history_[pos_];
  editing_ = id;
  selected_ = id;
  emit editChanged();
  emit structureChanged();
}
void Document::acceptEdit() {
  if (editing_.isEmpty()) return;
  editing_.clear();
  editBase_ = {};  // only needed while the session is open: it may hold a large value nothing else uses
  commit();
  emit editChanged();
  emit structureChanged();
}
void Document::cancelEdit() {
  if (editing_.isEmpty()) return;
  editing_.clear();
  nodes_ = restore(editBase_);
  editBase_ = {};
  if (!node(selected_)) selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.back().id);
  emit editChanged();
  emit structureChanged();
  emit paramsChanged();
  rebuild();
}
void Document::undo() {
  if (!editing_.isEmpty()) { cancelEdit(); return; }
  if (!canUndo()) return;
  nodes_ = restore(history_[--pos_]);
  if (!node(selected_)) selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.back().id);
  dirty_ = true;
  emit structureChanged();
  rebuild();
}
void Document::redo() {
  if (!editing_.isEmpty()) acceptEdit();
  if (!canRedo()) return;
  nodes_ = restore(history_[++pos_]);
  if (!node(selected_)) selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.back().id);
  dirty_ = true;
  emit structureChanged();
  rebuild();
}

void Document::reset(std::vector<Node> n, QString path) {
  if (!editing_.isEmpty()) { editing_.clear(); emit editChanged(); }
  nodes_ = std::move(n);
  path_ = std::move(path);
  nextId_ = 1;
  for (auto& x : nodes_) {  // ids are "n<number>"; anything else just doesn't count
    bool ok = false;
    const qlonglong k = QString::fromStdString(x.id).mid(1).toLongLong(&ok);
    if (ok && k >= 0 && k < 1000000000) nextId_ = std::max(nextId_, int(k) + 1);
  }
  history_.clear();
  pos_ = -1;
  commit();
  selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.front().id);
  job_ = {};
  dirty_ = false;
  if (layers_.empty()) defaultLayers();
  engine_ = std::make_shared<Engine>();  // empty cache; a build still running keeps the old engine until it ends
  emit structureChanged();
  emit designLoaded();
  rebuild();
}
void Document::newDesign() { reset({}, {}); }
void Document::newFromTemplate(const std::string& key) {
  for (auto& t : templates()) if (t.key == key) { reset(t.make(), {}); return; }
}
Kind Document::kindOf(const Node& n) const {
  auto it = result_->kinds.find(n.id);
  if (it != result_->kinds.end() && it->second != Kind::None) return it->second;
  const BuilderDef* d = builder(n.type);
  return d ? d->out : Kind::None;
}

QJsonObject Document::toJson(const std::vector<Node>& nodes) {
  QJsonArray arr;
  for (auto& n : nodes) {
    QJsonObject p;
    for (auto& [k, v] : n.p) {
      if (auto d = std::get_if<double>(&v)) p[QString::fromStdString(k)] = *d;
      else if (auto s = std::get_if<std::string>(&v)) p[QString::fromStdString(k)] = QString::fromStdString(*s);
      else p[QString::fromStdString(k)] = std::get<bool>(v);
    }
    arr.append(QJsonObject{{"id", QString::fromStdString(n.id)}, {"type", QString::fromStdString(n.type)}, {"name", QString::fromStdString(n.name)},
                           {"visible", n.visible}, {"p", p}});
  }
  return {{"app", "facet"}, {"version", 2}, {"units", "mm"}, {"nodes", arr}};
}

bool Document::Snapshot::operator==(const Snapshot& o) const {
  if (json != o.json || big.size() != o.big.size()) return false;
  for (size_t i = 0; i < big.size(); i++)
    if (big[i].node != o.big[i].node || big[i].key != o.big[i].key || (big[i].value != o.big[i].value && *big[i].value != *o.big[i].value)) return false;
  return true;
}

Document::Snapshot Document::snapshot() const {
  Snapshot s;
  // the previous step's values, to share one that didn't change instead of copying it again
  const Snapshot* prev = pos_ >= 0 && pos_ < int(history_.size()) ? &history_[pos_] : nullptr;
  std::vector<Node> lean = nodes_;
  for (size_t i = 0; i < lean.size(); i++)
    for (auto& [k, v] : lean[i].p) {
      auto* str = std::get_if<std::string>(&v);
      if (!str || str->size() < kBigValueBytes) continue;
      std::shared_ptr<const std::string> value;
      if (prev) for (auto& b : prev->big) if (b.value->size() == str->size() && *b.value == *str) { value = b.value; break; }
      if (!value) value = std::make_shared<const std::string>(std::move(*str));
      s.big.push_back({i, k, value});
      str->clear();  // the JSON holds an empty string here; restore() puts the value back
    }
  s.json = QJsonDocument(toJson(lean)).toJson(QJsonDocument::Compact);
  return s;
}

std::vector<Node> Document::restore(const Snapshot& s) const {
  auto nodes = fromJson(QJsonDocument::fromJson(s.json).object());
  for (auto& b : s.big) if (b.node < nodes.size()) nodes[b.node].p[b.key] = *b.value;
  return nodes;
}

size_t Document::historyBytes() const {
  std::set<const std::string*> seen;  // a value shared by several steps counts once
  size_t bytes = 0;
  auto add = [&](const Snapshot& s) {
    bytes += size_t(s.json.size());
    for (auto& b : s.big) if (seen.insert(b.value.get()).second) bytes += b.value->size();
  };
  add(editBase_);
  for (auto& h : history_) add(h);
  return bytes;
}

std::vector<Node> Document::fromJson(const QJsonObject& o, QString* problem) {
  auto refuse = [&](const QString& why) {
    if (problem) *problem = why;
    return std::vector<Node>{};
  };
  const QJsonArray arr = o["nodes"].toArray();
  if (size_t(arr.size()) > kMaxNodes) return refuse(QString("This design has %1 steps; Facet opens designs of up to %2.").arg(arr.size()).arg(kMaxNodes));
  std::vector<Node> out;
  std::set<std::string> ids;
  for (auto v : arr) {
    QJsonObject j = v.toObject();
    Node n{j["id"].toString().toStdString(), j["type"].toString().toStdString(), j["name"].toString().toStdString(), j["visible"].toBool(true), {}};
    if (n.id.empty()) return refuse("This file is damaged: a step has no id.");
    if (!ids.insert(n.id).second) return refuse("This file is damaged: two steps share the id " + QString::fromStdString(n.id) + ".");
    if (const BuilderDef* d = builder(n.type)) n.p = d->defaults;  // fill params added in newer versions
    QJsonObject p = j["p"].toObject();
    std::set<std::string> stored;
    for (auto it = p.begin(); it != p.end(); ++it) {
      std::string k = it.key().toStdString();
      stored.insert(k);
      if (it->isDouble()) n.p[k] = it->toDouble();
      else if (it->isBool()) n.p[k] = it->toBool();
      else n.p[k] = it->toString().toStdString();
    }
    upgrade(n, stored);  // older file formats
    sanitize(n);         // values the UI could never have produced (wrong type, NaN, runaway counts)
    out.push_back(std::move(n));
  }
  return out;
}

bool Document::open(const QString& file, QString* err) {
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly)) { *err = f.errorString(); return false; }
  if (f.size() > kMaxFileBytes)
    { *err = QString("%1 is %2 MB: too large for a Facet design (the limit is %3 MB).").arg(QFileInfo(file).fileName()).arg(f.size() >> 20).arg(kMaxFileBytes >> 20); return false; }
  QJsonParseError pe;
  const QJsonDocument jd = QJsonDocument::fromJson(f.readAll(), &pe);
  if (pe.error != QJsonParseError::NoError || !jd.isObject())
    { *err = "This file is damaged and can't be opened" + (pe.error != QJsonParseError::NoError ? " (" + pe.errorString() + ")." : QString(".")); return false; }
  const QJsonObject o = jd.object();
  if (o["app"].toString() != "facet") { *err = "Not a Facet design file."; return false; }
  QString problem;
  std::vector<Node> nodes = fromJson(o, &problem);
  if (!problem.isEmpty()) { *err = problem; return false; }
  const QJsonArray ls = o["layers"].toArray();
  if (ls.size() > 1000) { *err = "This file is damaged: it has too many layers."; return false; }
  defaultLayers();
  if (o.contains("layers")) {
    layers_.clear();
    for (auto v : ls) {
      QJsonObject l = v.toObject();
      layers_.push_back({l["id"].toString(), l["name"].toString(), QColor(l["color"].toString()), l["visible"].toBool(true), l["locked"].toBool(false)});
    }
  }
  reset(std::move(nodes), file);
  job_ = o["job"].toObject();
  emit jobChanged();  // after reset(): that cleared it and announced the design
  emit layersChanged();
  return true;
}

QByteArray Document::serialize(const QJsonObject& extra) const {
  QJsonObject doc = toJson(nodes_);
  QJsonArray ls;
  for (auto& l : layers_) ls.append(QJsonObject{{"id", l.id}, {"name", l.name}, {"color", l.color.name()}, {"visible", l.visible}, {"locked", l.locked}});
  doc["layers"] = ls;
  if (!thumb_.isEmpty()) doc["thumbnail"] = QString::fromLatin1(thumb_.toBase64());
  if (!job_.isEmpty()) doc["job"] = job_;
  for (auto it = extra.begin(); it != extra.end(); ++it) doc[it.key()] = it.value();
  return QJsonDocument(doc).toJson();
}

bool Document::save(const QString& file, QString* err) {
  // QSaveFile writes a new, uniquely named file beside the design and swaps it in only once every byte is written:
  // a full disk, a crash or a failed swap leaves the previous save untouched.
  QSaveFile f(file);
  if (!f.open(QIODevice::WriteOnly)) { *err = "Could not save " + file + ": " + f.errorString(); return false; }
  const QByteArray data = serialize();
  if (f.write(data) != data.size() || !f.commit()) {
    *err = "Could not save " + file + " (" + f.errorString() + ").\nCheck there is free disk space and the folder can be written to. The previous version of the file is unchanged.";
    return false;
  }
  path_ = file;
  dirty_ = false;
  if (!recoveryFile_.isEmpty()) { QFile::remove(recoveryFile_); recoveryWritten_.clear(); }  // saved: nothing left to recover
  emit structureChanged();
  return true;
}

// ---------------------------------------------------------------- crash recovery

QString Document::defaultRecoveryDir() {
  const QString env = qEnvironmentVariable("FACET_RECOVERY_DIR");  // tests and CI keep theirs apart
  return !env.isEmpty() ? env : QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/recovery";
}

void Document::enableRecovery(const QString& dir, int intervalMs) {
  if (!QDir().mkpath(dir)) return;
  recoveryFile_ = dir + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".facet-recovery";
  recoveryLock_ = std::make_unique<QLockFile>(recoveryFile_ + ".lock");
  recoveryLock_->setStaleLockTime(0);  // stale only when the process that holds it is gone, never by age
  if (!recoveryLock_->tryLock(0)) { recoveryLock_.reset(); recoveryFile_.clear(); return; }
  recoveryTimer_.setInterval(intervalMs);
  recoveryTimer_.start();
}

bool Document::writeRecovery() {
  if (recoveryFile_.isEmpty()) return false;
  if (!dirty_) {  // nothing unsaved
    if (!recoveryWritten_.isEmpty()) { QFile::remove(recoveryFile_); recoveryWritten_.clear(); }
    return true;
  }
  const QByteArray design = serialize();
  if (design == recoveryWritten_) return true;  // unchanged since the last autosave
  const QByteArray data = serialize(QJsonObject{{"recovery", QJsonObject{{"path", path_}, {"time", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}}}});
  QSaveFile f(recoveryFile_);
  if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) return false;
  recoveryWritten_ = design;
  return true;
}

void Document::dropRecovery() {
  recoveryTimer_.stop();
  if (!recoveryFile_.isEmpty()) QFile::remove(recoveryFile_);
  recoveryLock_.reset();  // unlocks and removes the lock file
  recoveryFile_.clear();
  recoveryWritten_.clear();
}

QStringList Document::orphanedRecoveries(const QString& dir) {
  QStringList out;
  for (const QFileInfo& fi : QDir(dir).entryInfoList({"*.facet-recovery"}, QDir::Files, QDir::Time)) {
    QLockFile lock(fi.filePath() + ".lock");
    lock.setStaleLockTime(0);
    if (lock.tryLock(0)) { lock.unlock(); out << fi.filePath(); }  // its Facet is no longer running
  }
  return out;
}

bool Document::openRecovery(const QString& file, QString* err) {
  if (!open(file, err)) return false;
  QString from;
  {  // closed again before the remove below: Windows can't delete a file that is still open
    QFile f(file);
    if (f.open(QIODevice::ReadOnly)) from = QJsonDocument::fromJson(f.readAll()).object()["recovery"].toObject()["path"].toString();
  }
  path_ = from.endsWith(".facet") ? from : QString();  // Save goes back to the design it came from
  dirty_ = true;                                        // the recovered changes are not saved yet
  emit structureChanged();
  writeRecovery();  // now protected by this design's own recovery file
  QFile::remove(file);
  return true;
}

bool Document::exportStl(const QString& file, bool withGems, QString* errOut, double scale) const {
  QString ignored;
  QString* err = errOut ? errOut : &ignored;
  if (!resultMatchesNodes()) { *err = "The design is still rebuilding. Export again once it has finished."; return false; }
  if (!(scale > 0.5 && scale < 2)) { *err = "The export scale is out of range."; return false; }
  std::vector<Mesh> meshes{result_->metalUnion};
  if (withGems)
    for (auto& p : result_->parts)
      if (p.role == Part::Gem) for (auto& f : p.frames) meshes.push_back(transform(p.mesh, f));
  Mesh m = concat(meshes);
  if (m.tri.empty()) { *err = "There is nothing to export."; return false; }
  if (scale != 1)
    for (float& c : m.pos) c = float(c * scale);
  QByteArray out;
  out.reserve(84 + qsizetype(m.tris()) * 50);
  char header[80] = "Facet STL - units: millimetres";
  out.append(header, 80);
  uint32_t n = uint32_t(m.tris());
  out.append(reinterpret_cast<const char*>(&n), 4);
  for (size_t t = 0; t < m.tri.size(); t += 3) {
    const float* a = &m.pos[m.tri[t] * 3];
    const float* b = &m.pos[m.tri[t + 1] * 3];
    const float* c = &m.pos[m.tri[t + 2] * 3];
    V3 nn = norm(cross(V3{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, V3{c[0] - a[0], c[1] - a[1], c[2] - a[2]}));
    float rec[12] = {float(nn.x), float(nn.y), float(nn.z), a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2]};
    out.append(reinterpret_cast<const char*>(rec), 48);
    out.append("\0\0", 2);
  }
  QSaveFile f(file);  // complete file or none: a half-written STL must never reach a printer
  if (!f.open(QIODevice::WriteOnly) || f.write(out) != out.size() || !f.commit()) { *err = "Could not write " + file + ": " + f.errorString(); return false; }
  return true;
}

static std::string meshText(const std::vector<float>& pos, const std::vector<uint32_t>& tri);

std::vector<ExportObject> Document::exportObjects(bool withGems) const {
  std::vector<ExportObject> objects;
  if (!result_->metalUnion.tri.empty()) {
    std::set<std::string> kinds;
    for (auto& p : result_->parts)
      if (p.role == Part::Metal) kinds.insert(p.material);
    ExportObject o{"Metal", result_->metalUnion, "Metal", 0xD4AF37};
    if (kinds.size() == 1) {
      const Metal& m = metal(*kinds.begin());
      o.name = o.material = m.label;
      o.color = m.color;
    } else if (kinds.size() > 1) o.material = "Mixed metals";  // the print is one solid; the tech report lists the metals
    objects.push_back(std::move(o));
  }
  if (withGems) {
    std::map<std::string, std::vector<Mesh>> byStone;
    for (auto& p : result_->parts)
      if (p.role == Part::Gem) for (auto& f : p.frames) byStone[p.material].push_back(transform(p.mesh, f));
    for (auto& [key, meshes] : byStone) {
      const Stone& st = stone(key);
      objects.push_back({st.label + " stones", concat(meshes), st.label, st.color});
    }
  }
  return objects;
}

bool Document::export3dm(const QString& file, bool withGems, QString* errOut, double scale) const {
  QString ignored;
  QString* err = errOut ? errOut : &ignored;
  if (!resultMatchesNodes()) { *err = "The design is still rebuilding. Export again once it has finished."; return false; }
  if (!(scale > 0.5 && scale < 2)) { *err = "The export scale is out of range."; return false; }
  const std::vector<ExportObject> objects = exportObjects(withGems);
  if (objects.empty()) { *err = "There is nothing to export."; return false; }
  std::string why;
  const std::string data = write3dm(objects, scale, why);
  if (data.empty()) { *err = "Could not write the .3dm: " + QString::fromStdString(why); return false; }
  QSaveFile f(file);  // complete file or none
  if (!f.open(QIODevice::WriteOnly) || f.write(data.data(), qint64(data.size())) != qint64(data.size()) || !f.commit()) {
    *err = "Could not write " + file + ": " + f.errorString();
    return false;
  }
  return true;
}

std::string Document::meshData3dm(const QByteArray& data, QString* err) {
  std::string why;
  const Mesh m = read3dm(data.toStdString(), why, kMaxImportTris);
  if (m.tri.empty()) { *err = QString::fromStdString(why.empty() ? "no meshes found." : why + "."); return {}; }
  return meshText(m.pos, m.tri);
}

bool Document::export3mf(const QString& file, bool withGems, QString* errOut, double scale) const {
  QString ignored;
  QString* err = errOut ? errOut : &ignored;
  if (!resultMatchesNodes()) { *err = "The design is still rebuilding. Export again once it has finished."; return false; }
  if (!(scale > 0.5 && scale < 2)) { *err = "The export scale is out of range."; return false; }
  const std::vector<ExportObject> objects = exportObjects(withGems);
  if (objects.empty()) { *err = "There is nothing to export."; return false; }
  const std::string pkg = write3mf(objects, scale);
  if (pkg.empty()) { *err = "Could not pack the 3MF file (out of memory?)."; return false; }
  QSaveFile f(file);  // complete file or none
  if (!f.open(QIODevice::WriteOnly) || f.write(pkg.data(), qint64(pkg.size())) != qint64(pkg.size()) || !f.commit()) {
    *err = "Could not write " + file + ": " + f.errorString();
    return false;
  }
  return true;
}

static std::string meshText(const std::vector<float>& pos, const std::vector<uint32_t>& tri) {
  std::string ps, ts;
  ps.reserve(pos.size() * 10);
  ts.reserve(tri.size() * 7);
  for (float v : pos) ps += numText(v, 9) + ' ';  // not std::to_string: it follows the locale ("1,5") and keeps only 6 decimals
  for (uint32_t v : tri) ts += std::to_string(v) + ' ';
  return ps + "|" + ts;
}

std::string Document::meshData3mf(const QByteArray& data, QString* err) {
  std::string why;
  const Mesh m = read3mf(data.toStdString(), why, size_t(kMaxFileBytes), kMaxImportTris);
  if (m.tri.empty()) { *err = QString::fromStdString(why.empty() ? "no triangles found." : why + "."); return {}; }
  return meshText(m.pos, m.tri);
}

std::string Document::meshData(const QByteArray& data, bool obj, QString* err) {
  bool damaged = false;
  std::vector<float> pos;
  std::vector<uint32_t> tri;
  std::map<std::tuple<float, float, float>, uint32_t> index;
  auto vert = [&](float x, float y, float z) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) damaged = true;
    auto key = std::make_tuple(x, y, z);
    auto it = index.find(key);
    if (it != index.end()) return it->second;
    uint32_t i = uint32_t(pos.size() / 3);
    pos.insert(pos.end(), {x, y, z});
    index[key] = i;
    return i;
  };
  // binary STL: the size matches the triangle count. Its 80-byte header is free text and may itself start with "solid".
  quint32 stlCount = 0;
  if (data.size() >= 84) memcpy(&stlCount, data.constData() + 80, 4);
  const bool binaryStl = !obj && data.size() >= 84 && (84 + qint64(stlCount) * 50 == data.size() || !data.startsWith("solid"));
  if (obj) {
    std::vector<uint32_t> map;
    for (auto& line : data.split('\n')) {
      if (tri.size() > 3 * kMaxImportTris) break;
      auto parts = line.simplified().split(' ');
      if (parts.size() >= 4 && parts[0] == "v") map.push_back(vert(parts[1].toFloat(), parts[2].toFloat(), parts[3].toFloat()));
      else if (parts.size() >= 4 && parts[0] == "f") {
        std::vector<uint32_t> poly;
        for (int k = 1; k < parts.size(); k++) { int vi = parts[k].split('/')[0].toInt(); if (vi < 0) vi = int(map.size()) + vi + 1; if (vi >= 1 && vi <= int(map.size())) poly.push_back(map[vi - 1]); }
        for (size_t k = 1; k + 1 < poly.size(); k++) tri.insert(tri.end(), {poly[0], poly[k], poly[k + 1]});
      }
    }
  } else if (binaryStl) {
    const qint64 n = std::min<qint64>(stlCount, (data.size() - 84) / 50);
    for (qint64 t = 0; t < n && tri.size() <= 3 * kMaxImportTris; t++) {
      float v[9];
      memcpy(v, data.constData() + 84 + t * 50 + 12, sizeof v);  // 50-byte records: the floats are not aligned
      tri.insert(tri.end(), {vert(v[0], v[1], v[2]), vert(v[3], v[4], v[5]), vert(v[6], v[7], v[8])});
    }
  } else {  // ASCII STL
    std::vector<uint32_t> cur;
    for (auto& line : data.split('\n')) {
      if (tri.size() > 3 * kMaxImportTris) break;
      auto parts = line.simplified().split(' ');
      if (parts.size() == 4 && parts[0] == "vertex") { cur.push_back(vert(parts[1].toFloat(), parts[2].toFloat(), parts[3].toFloat())); if (cur.size() == 3) { tri.insert(tri.end(), cur.begin(), cur.end()); cur.clear(); } }
    }
  }
  if (tri.size() > 3 * kMaxImportTris) { *err = QString("more than %1 million triangles: reduce the mesh before importing.").arg(kMaxImportTris / 1000000); return {}; }
  if (damaged) { *err = "the file contains invalid coordinates (not a number)."; return {}; }
  if (tri.empty()) { *err = "no triangles found."; return {}; }
  return meshText(pos, tri);
}

void Document::setJob(const QJsonObject& j) {
  if (j == job_) return;
  job_ = j;
  dirty_ = true;
  emit jobChanged();
}

void Document::addCadSeconds(int s) {
  // the timer's time belongs to the design (the job's CAD labour); it is saved with it but is not an edit
  const int t = s < 0 ? 0 : cadSeconds() + s;
  if (t) job_["cadSeconds"] = t;
  else job_.remove("cadSeconds");
}
