// The open design: nodes + undo history + files + background evaluation (latest edit wins).
#pragma once
#include <QFutureWatcher>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <memory>
#include <mutex>
#include <vector>

#include "core/graph.h"

class Document : public QObject {
  Q_OBJECT
 public:
  explicit Document(QObject* parent = nullptr);

  const std::vector<facet::Node>& nodes() const { return nodes_; }
  facet::Node* node(const QString& id);
  QString selected() const { return selected_; }
  const facet::Result& result() const { return *result_; }
  std::shared_ptr<const facet::Result> resultPtr() const { return result_; }
  QString path() const { return path_; }
  bool dirty() const { return dirty_; }

  // edits: live=true while dragging (no undo step), commit() when the gesture ends
  void setParam(const QString& id, const std::string& key, const facet::Value& v, bool live = false);
  QString addNode(const std::string& type);
  void removeNode(const QString& id);
  QString duplicateNode(const QString& id);
  void renameNode(const QString& id, const QString& name);
  void setVisible(const QString& id, bool v);
  void select(const QString& id);
  void commit();
  void undo();
  void redo();
  bool canUndo() const { return pos_ > 0; }
  bool canRedo() const { return pos_ + 1 < int(history_.size()); }

  void newDesign();
  void newFromTemplate(const std::string& key);
  facet::Kind kindOf(const facet::Node& n) const;
  bool open(const QString& file, QString* err);
  bool save(const QString& file, QString* err);
  bool exportStl(const QString& file, bool withGems, QString* err) const;

  static QJsonObject toJson(const std::vector<facet::Node>& nodes);
  static std::vector<facet::Node> fromJson(const QJsonObject& o);

 signals:
  void structureChanged();  // nodes added/removed/renamed/visibility/selection
  void paramsChanged();     // a value changed (properties may need refresh, not rebuild)
  void evaluated();         // new result ready
  void designLoaded();      // a different design replaced the current one (frame it once built)

 private:
  void rebuild();
  void reset(std::vector<facet::Node> n, QString path);
  std::vector<facet::Node> nodes_;
  QString selected_, path_;
  bool dirty_ = false;
  std::vector<QByteArray> history_;
  int pos_ = -1;
  int nextId_ = 1;

  facet::Graph graph_;
  std::mutex graphMu_;
  std::shared_ptr<const facet::Result> result_ = std::make_shared<facet::Result>();
  QFutureWatcher<std::shared_ptr<const facet::Result>> watcher_;
  bool busy_ = false, pending_ = false;
 public:
  bool resultMatchesNodes() const { return result_->kinds.size() == nodes_.size() && !busy_ && !pending_; }
};
