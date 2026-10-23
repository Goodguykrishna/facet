// The open design: nodes + undo history + files + background evaluation (latest edit wins).
#pragma once
#include <QFutureWatcher>
#include <QColor>
#include <QLockFile>
#include <QTimer>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <memory>
#include <mutex>
#include <vector>

#include "core/exchange.h"
#include "core/graph.h"

/** Rhino/Matrix-style layer: organise, colour-code, hide, lock. */
struct Layer {
  QString id, name;
  QColor color;
  bool visible = true, locked = false;
};

class Document : public QObject {
  Q_OBJECT
 public:
  explicit Document(QObject* parent = nullptr);
  ~Document() override;

  const std::vector<facet::Node>& nodes() const { return nodes_; }
  facet::Node* node(const QString& id);
  /** The active object (last picked): Properties, F5 and the gumball's frame follow it. */
  QString selected() const { return selected_; }
  /** Everything selected (Shift-click, ⌘-drag box, ⌘A), the active object last. */
  QStringList selection() const;
  void toggleSelect(const QString& id);
  /** MatrixGold's Dynamic Groups: objects that select together (param "_group"). */
  QString groupNodes(const QStringList& ids);  // the new group's id, one undo step
  void ungroup(const QStringList& ids);
  QString groupOf(const QString& id) const;
  QStringList groupMembers(const QString& group) const;
  void setSelection(const QStringList& ids);
  const facet::Result& result() const { return *result_; }
  std::shared_ptr<const facet::Result> resultPtr() const { return result_; }
  QString path() const { return path_; }
  bool dirty() const { return dirty_; }

  // edits: live=true while dragging (no undo step), commit() when the gesture ends
  void setParam(const QString& id, const std::string& key, const facet::Value& v, bool live = false);
  QString addNode(const std::string& type);
  /** Add with explicit params (drawn curves, picked inputs). Unset refs are auto-wired only when unambiguous. */
  QString addNodeWith(const std::string& type, const std::map<std::string, facet::Value>& params, bool autoWire = true);
  void setParams(const QString& id, const std::map<std::string, facet::Value>& params, bool live = false);
  /** One value on many objects (Gem Override): those that have the parameter, one undo step. */
  void setParamOn(const QStringList& ids, const std::string& key, const facet::Value& v);
  /** MatrixGold Proxy Gem: these stone sets copy the base's shape, size and cut from now on (param "_proxy"). */
  void makeProxies(const QString& baseId, const QStringList& ids);
  void unlinkProxy(const QStringList& ids);
  QStringList proxyOf(const QString& baseId) const;

  // layers
  const std::vector<Layer>& layers() const { return layers_; }
  QString currentLayer() const { return currentLayer_; }
  void setCurrentLayer(const QString& id) { currentLayer_ = id; emit layersChanged(); }
  QString addLayer(const QString& name, QColor color);
  void removeLayer(const QString& id);
  void updateLayer(const QString& id, const Layer& l);
  void assignLayer(const QString& nodeId, const QString& layerId);
  QString layerOf(const facet::Node& n) const;
  bool isLocked(const QString& nodeId) const;
  void removeNode(const QString& id);
  void removeNodes(const QStringList& ids);  // one undo step
  QString duplicateNode(const QString& id);
  QStringList duplicateNodes(const QStringList& ids);
  /** Add copies of nodes (paste, duplicate): new ids, references among them re-pointed to the copies. One undo step. */
  QStringList pasteNodes(std::vector<facet::Node> nodes, const std::string& nameSuffix = {});  // one undo step; the copies become the selection
  void renameNode(const QString& id, const QString& name);
  void setVisible(const QString& id, bool v);
  void setVisible(const QStringList& ids, bool v);  // one undo step
  void select(const QString& id);
  void commit();
  /** Matrix Dynamic Command session: changes preview live, acceptEdit() makes them one undo step,
      cancelEdit() puts everything back. created = the node was just made by the command. */
  QString editing() const { return editing_; }
  void beginEdit(const QString& id, bool created = false);
  void acceptEdit();
  void cancelEdit();
  void undo();
  void redo();
  bool canUndo() const { return pos_ > 0; }
  bool canRedo() const { return pos_ + 1 < int(history_.size()); }

  void newDesign();
  void newFromTemplate(const std::string& key);
  facet::Kind kindOf(const facet::Node& n) const;
  bool open(const QString& file, QString* err);
  bool save(const QString& file, QString* err);
  /** Refuses (err set) while a rebuild is pending: what's written must be what the designer sees. */
  /** Binary STL of the printed metal (and the stones). scale > 1 enlarges it about the origin to make up for casting shrinkage. */
  bool exportStl(const QString& file, bool withGems, QString* err, double scale = 1) const;
  /** The same as a 3MF package (millimetres, written in full or not at all): the metal as one object named for its
      metal, and with stones, one object per stone material, each with its display colour. */
  bool export3mf(const QString& file, bool withGems, QString* err, double scale = 1) const;
  /** Rhino / MatrixGold .3dm: metal and stones as named meshes on Metal / Gems layers, millimetres. */
  bool export3dm(const QString& file, bool withGems, QString* err, double scale = 1) const;
  static std::string meshData3dm(const QByteArray& data, QString* err);
  std::vector<facet::ExportObject> exportObjects(bool withGems) const;

  // ---- crash recovery ----
  /** Autosave unsaved changes to <dir>/<id>.facet-recovery every intervalMs. The file is removed when the design is
      saved, closed or discarded, so one left behind means Facet stopped unexpectedly. A lock beside it marks it as
      owned by a running Facet. */
  void enableRecovery(const QString& dir, int intervalMs = 60000);
  /** Values new nodes start with when the builder has that parameter and the caller did not set it
      (Settings: metal for new parts, finger-size system for new rings). */
  void setNewNodeDefaults(std::map<std::string, facet::Value> d) { newDefaults_ = std::move(d); }
  bool writeRecovery();  // now (the timer calls it); false if it could not be written
  QString recoveryFile() const { return recoveryFile_; }
  /** Recovery files whose Facet is no longer running. */
  static QStringList orphanedRecoveries(const QString& dir);
  /** Open a recovery file as unsaved changes to the design it came from; the orphan is then deleted. */
  bool openRecovery(const QString& file, QString* err);
  static QString defaultRecoveryDir();

  static constexpr qint64 kMaxFileBytes = 256ll << 20;  // .facet and imported meshes
  static constexpr size_t kMaxImportTris = facet::kMaxMeshTris;
  /** STL (binary or ASCII) / OBJ file contents → an importedMesh node's "data" value. Empty + err on a problem. */
  static std::string meshData(const QByteArray& file, bool obj, QString* err);
  /** The same for a 3MF package: every mesh its build places, joined into one. */
  static std::string meshData3mf(const QByteArray& file, QString* err);
  static QJsonObject toJson(const std::vector<facet::Node>& nodes);
  /** Nodes from a file or the clipboard: validated and sanitized. On a problem, returns nothing and says why. */
  static std::vector<facet::Node> fromJson(const QJsonObject& o, QString* problem = nullptr);

 signals:
  void structureChanged();  // nodes added/removed/renamed/visibility/selection
  void paramsChanged();     // a value changed (properties may need refresh, not rebuild)
  void evaluated();         // new result ready
  void designLoaded();      // a different design replaced the current one (frame it once built)
  void layersChanged();
  void editChanged();
  void jobChanged();

 private:
  QByteArray serialize(const QJsonObject& extra = {}) const;  // the .facet file contents
  void dropRecovery();                                         // nothing unsaved: no recovery file
  QString recoveryFile_;
  std::unique_ptr<QLockFile> recoveryLock_;
  QTimer recoveryTimer_;
  QByteArray recoveryWritten_;
  void rebuild();
 public:
  /** MatrixGold's Dynamic Power: off = changes are kept but not recalculated until it is on again (or buildNow). */
  void setDynamicPower(bool on);
  /** A small PNG saved inside the .facet (the Projects panel shows it). */
  void setThumbnail(const QByteArray& png) { thumb_ = png; }
  /** MatrixGold's job bag, kept inside the .facet: customer, designer, jobNo, status, fingerSize, tags, notes, cadSeconds. */
  QJsonObject job() const { return job_; }
  void setJob(const QJsonObject& j);  // an edit: the design needs saving
  int cadSeconds() const { return job_["cadSeconds"].toInt(); }
  void addCadSeconds(int s);  // negative: back to 0
  bool dynamicPower() const { return power_; }
  void buildNow();  // one build even with Dynamic Power off (exports, reports, render)
 private:
  bool power_ = true, force_ = false;
  void followBase(const std::string& baseId);
  QByteArray thumb_;
  QJsonObject job_;
  void reset(std::vector<facet::Node> n, QString path);
  /** One undo step: the design as JSON, with big values (imported meshes) kept beside it, never as markers
      inside it. Steps share a value that didn't change, and it is freed with the last step that uses it. */
  struct Snapshot {
    QByteArray json;
    struct Big { size_t node; std::string key; std::shared_ptr<const std::string> value; };
    std::vector<Big> big;
    bool operator==(const Snapshot& o) const;
  };
  Snapshot snapshot() const;
  std::vector<facet::Node> restore(const Snapshot& s) const;
  std::vector<facet::Node> nodes_;
  std::vector<Layer> layers_;
  QString currentLayer_;
  void defaultLayers();
  QString selected_, path_;
  QStringList selection_;  // valid only while it holds selected_: any other change of selected_ means one object again
  bool dirty_ = false;
  std::vector<Snapshot> history_;
  int pos_ = -1;
  int nextId_ = 1;
  QString editing_;
  std::map<std::string, facet::Value> newDefaults_;
  Snapshot editBase_;

  // The worker shares the engine instead of using this object, so closing a window mid-build is safe:
  // the build finishes on its own and its result is dropped.
  struct Engine { facet::Graph graph; std::mutex mu; };
  std::shared_ptr<Engine> engine_ = std::make_shared<Engine>();
  std::shared_ptr<const facet::Result> result_ = std::make_shared<facet::Result>();
  QFutureWatcher<std::shared_ptr<const facet::Result>> watcher_;
  bool busy_ = false, pending_ = false;
  int rev_ = 0, runningRev_ = 0, builtRev_ = 0;
 public:
  bool resultMatchesNodes() const { return builtRev_ == rev_ && !busy_ && !pending_; }
  /** Memory held by undo / redo: JSON plus each distinct big value once (for tests and the memory budget). */
  size_t historyBytes() const;
};
