#include "Document.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtConcurrent/QtConcurrentRun>

using namespace facet;

Document::Document(QObject* parent) : QObject(parent) {
  connect(&watcher_, &QFutureWatcher<std::shared_ptr<const Result>>::finished, this, [this] {
    result_ = watcher_.result();
    busy_ = false;
    emit evaluated();
    if (pending_) { pending_ = false; rebuild(); }
  });
  newDesign();
}

Node* Document::node(const QString& id) {
  for (auto& n : nodes_) if (QString::fromStdString(n.id) == id) return &n;
  return nullptr;
}

void Document::rebuild() {
  if (busy_) { pending_ = true; return; }  // coalesce: only the latest state gets built next
  busy_ = true;
  auto snapshot = nodes_;
  watcher_.setFuture(QtConcurrent::run([this, snapshot]() -> std::shared_ptr<const Result> {
    std::lock_guard<std::mutex> lock(graphMu_);
    return std::make_shared<const Result>(graph_.evaluate(snapshot));
  }));
}

void Document::setParam(const QString& id, const std::string& key, const Value& v, bool live) {
  Node* n = node(id);
  if (!n) return;
  n->p[key] = v;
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
  std::erase_if(nodes_, [&](const Node& n) { return QString::fromStdString(n.id) == id; });
  if (selected_ == id) selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.back().id);
  dirty_ = true;
  commit();
  emit structureChanged();
  rebuild();
}

QString Document::duplicateNode(const QString& id) {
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
  if (selected_ == id) return;
  selected_ = id;
  emit structureChanged();
}

void Document::commit() {
  QByteArray snap = QJsonDocument(toJson(nodes_)).toJson(QJsonDocument::Compact);
  if (pos_ >= 0 && history_[pos_] == snap) return;
  history_.resize(pos_ + 1);
  history_.push_back(snap);
  pos_ = int(history_.size()) - 1;
}
void Document::undo() {
  if (!canUndo()) return;
  nodes_ = fromJson(QJsonDocument::fromJson(history_[--pos_]).object());
  if (!node(selected_)) selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.back().id);
  dirty_ = true;
  emit structureChanged();
  rebuild();
}
void Document::redo() {
  if (!canRedo()) return;
  nodes_ = fromJson(QJsonDocument::fromJson(history_[++pos_]).object());
  if (!node(selected_)) selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.back().id);
  dirty_ = true;
  emit structureChanged();
  rebuild();
}

void Document::reset(std::vector<Node> n, QString path) {
  nodes_ = std::move(n);
  path_ = std::move(path);
  nextId_ = 1;
  for (auto& x : nodes_) nextId_ = std::max(nextId_, std::atoi(x.id.c_str() + 1) + 1);
  history_.clear();
  pos_ = -1;
  commit();
  selected_ = nodes_.empty() ? QString() : QString::fromStdString(nodes_.front().id);
  dirty_ = false;
  {
    std::lock_guard<std::mutex> lock(graphMu_);
    graph_.clearCache();
  }
  emit structureChanged();
  emit designLoaded();
  rebuild();
}
void Document::newDesign() { reset(quickStartScene(), {}); }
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

std::vector<Node> Document::fromJson(const QJsonObject& o) {
  std::vector<Node> out;
  for (auto v : o["nodes"].toArray()) {
    QJsonObject j = v.toObject();
    Node n{j["id"].toString().toStdString(), j["type"].toString().toStdString(), j["name"].toString().toStdString(), j["visible"].toBool(true), {}};
    if (const BuilderDef* d = builder(n.type)) n.p = d->defaults;  // fill params added in newer versions
    QJsonObject p = j["p"].toObject();
    for (auto it = p.begin(); it != p.end(); ++it) {
      std::string k = it.key().toStdString();
      if (it->isDouble()) n.p[k] = it->toDouble();
      else if (it->isBool()) n.p[k] = it->toBool();
      else n.p[k] = it->toString().toStdString();
    }
    out.push_back(std::move(n));
  }
  return out;
}

bool Document::open(const QString& file, QString* err) {
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly)) { *err = f.errorString(); return false; }
  QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
  if (o["app"].toString() != "facet") { *err = "Not a Facet design file."; return false; }
  reset(fromJson(o), file);
  return true;
}

bool Document::save(const QString& file, QString* err) {
  QFile f(file + ".tmp");  // write-then-rename: a crash mid-save never destroys the old file
  if (!f.open(QIODevice::WriteOnly)) { *err = f.errorString(); return false; }
  f.write(QJsonDocument(toJson(nodes_)).toJson());
  f.close();
  QFile::remove(file);
  if (!QFile::rename(file + ".tmp", file)) { *err = "Could not replace " + file; return false; }
  path_ = file;
  dirty_ = false;
  emit structureChanged();
  return true;
}

bool Document::exportStl(const QString& file, bool withGems, QString* err) const {
  std::vector<Mesh> meshes{result_->metalUnion};
  if (withGems)
    for (auto& p : result_->parts)
      if (p.role == Part::Gem) for (auto& f : p.frames) meshes.push_back(transform(p.mesh, f));
  Mesh m = concat(meshes);
  QFile f(file);
  if (!f.open(QIODevice::WriteOnly)) { *err = f.errorString(); return false; }
  char header[80] = "Facet STL - units: millimetres";
  f.write(header, 80);
  uint32_t n = uint32_t(m.tris());
  f.write(reinterpret_cast<const char*>(&n), 4);
  for (size_t t = 0; t < m.tri.size(); t += 3) {
    const float* a = &m.pos[m.tri[t] * 3];
    const float* b = &m.pos[m.tri[t + 1] * 3];
    const float* c = &m.pos[m.tri[t + 2] * 3];
    V3 nn = norm(cross(V3{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, V3{c[0] - a[0], c[1] - a[1], c[2] - a[2]}));
    float rec[12] = {float(nn.x), float(nn.y), float(nn.z), a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2]};
    f.write(reinterpret_cast<const char*>(rec), 48);
    f.write("\0\0", 2);
  }
  return true;
}
