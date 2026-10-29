// 3D viewport on Qt RHI (Metal on macOS, Direct3D on Windows). Z-up, millimetres.
// Interactive: drawing tools on construction planes, click-to-place gems, gumball, pick prompts.
#pragma once
#include <QMatrix4x4>
#include <QtMath>
#include <QLabel>
#include <QRhiWidget>
#include <QVector4D>
#include <QVector3D>
#include <memory>
#include <rhi/qrhi.h>
#include <tuple>
#include <vector>

#include "Document.h"

class QRubberBand;
class QLabel;
class LiveRender;
namespace facet::render { class Scene; }

namespace facet { class Bvh; }

class Viewport : public QRhiWidget {
  Q_OBJECT
 public:
  enum class Shading { Material, Studio, Clay, Wireframe, Ghosted };
  enum class Tool { Select, Pick, Curve, Polyline, Line, Circle, Arc, Ellipse, Rectangle, Polygon, PlaceGems, PlaceProngs, Measure, Thickness, Angle, DimLinear, DimAngle, DimText };
  enum class ViewKind { Top, Front, Right, Perspective };
  enum Osnap { End = 1, Mid = 2, Cen = 4, Quad = 8, Near = 16, GemPt = 32, Perp = 64, Tan = 128, Int = 256, Origin = 512 };
  explicit Viewport(Document* doc, QWidget* parent = nullptr);
  void setShading(Shading s) { if (s != shading_) dirty_ = true; shading_ = s; update(); }  // dirty: the metal's edges are built only for the modes that show them
  Shading shading() const { return shading_; }
  int livePasses() const { return rtPass_; }
  /** Rendered shading reads the Render workspace's choices (the render/ settings); call after changing them. */
  void refreshMeshes() { dirty_ = true; update(); }  // rebuild what is drawn (shading of the facets changed)
  void restartLive() { rtKey_.clear(); rtFor_ = nullptr; rtPass_ = 0; update(); }
  float fovY() const { return fovY_; }  // vertical field of view, degrees (lens)
  void setFovY(float deg) { fovY_ = std::clamp(deg, 4.f, 90.f); rtKey_.clear(); update(); }  // Rendered shading: passes shown so far (0 = not rendering)
  /** MatrixGold: the objects under the mouse in Dynamic Commands glow cyan in the view. */
  void setHover(const QStringList& ids) { if (ids != hoverIds_) { hoverIds_ = ids; update(); } }
  QStringList hover() const { return hoverIds_; }
  /** MatrixGold-style "hollow" stones: facet edges as lines instead of a filled stone (picking unchanged). */
  void setGemWire(bool on) { gemWire_ = on; update(); }
  bool gemWire() const { return gemWire_; }
  /** Stones follow the shading: facet lines in Wireframe and X-ray (or when the overlay asks), real stones otherwise. */
  bool gemsAsWire() const { return gemWire_ || shading_ == Shading::Wireframe || shading_ == Shading::Ghosted; }
  void frameAll();
  void viewFrom(QVector3D dir);
  void orbitDrag(QPointF d);
  bool typingTool() const;           // a drawing tool that takes typed coordinates / distances
  bool applyTyped(QString* why);     // place the point the typed text gives (Matrix 9 keyboard entry)
  void showTag(const QString& text);  // a small label by the cursor (typed text, snap name)
  QString typedText() const { return typed_; }
  void zoomAt(QPointF at, float factor);  // dist × factor, keeping the point under `at` in place (Preferences: zoom to mouse)  // a mouse / trackpad orbit of d pixels (speed, direction, auto perspective from Preferences)
  /** Put the camera at `eye` looking at `target` (a saved camera). */
  void setCamera(QVector3D eye, QVector3D target) {
    const QVector3D d = eye - target;
    dist_ = std::max(0.5f, d.length());
    pitch_ = qRadiansToDegrees(std::asin(std::clamp(d.z() / dist_, -0.9998f, 0.9998f)));
    yaw_ = qRadiansToDegrees(std::atan2(d.y(), d.x()));
    target_ = target;
    kind_ = ViewKind::Perspective;
    parallel_ = false;
    update();
  }
  bool ready() const { return uploadedOnce_; }
  /** Graphics API and device, e.g. "Metal · Apple M1"; software: a CPU rasteriser or a virtual GPU (CI machines). */
  QString graphics(bool* software = nullptr) const;

  void setTool(Tool t);
  Tool tool() const { return tool_; }
  void setSnap(double step) { snap_ = step; update(); }
  double snap() const { return snap_; }
  void setCPlaneMode(const QString& m) { cplaneMode_ = m; update(); }
  QString cplane() const;  // resolved: top / front / right
  void setGumball(bool on) { gumball_ = on; update(); }
  bool gumball() const { return gumball_; }
  void setPlaceRadius(double r) { placeR_ = r; }
  void setViewKind(ViewKind k);
  ViewKind viewKind() const { return kind_; }
  void setOrtho(bool on) { ortho_ = on; }
  void setOsnap(int mask) { osnap_ = mask; update(); }
  int osnap() const { return osnap_; }
  bool snapPoint(QPointF mouse, facet::V3& out, QString& label);
  /** Bounding box of these objects' drawn geometry (false: nothing drawn). */
  bool boundsOf(const QStringList& ids, facet::V3& lo, facet::V3& hi) const;
  /** Tests: pretend these points have been clicked by the drawing tool (Perp / Tan measure from the last). */
  void setDrawnPoints(const std::vector<facet::V3>& p) { pts_ = p; }
  /** Project: snapped points drop onto the construction plane. SmartTrack: alignment lines through recent snap points. */
  void setProject(bool on) { project_ = on; }
  void setSmartTrack(bool on) { smartTrack_ = on; tracks_.clear(); update(); }
  bool smartTrack() const { return smartTrack_; }
  bool projecting() const { return project_; }
  /** Blender modal transform on the selection: 'G' move, 'R' rotate, 'S' scale. X/Y/Z lock an axis,
      typed numbers give exact values, Enter / click confirm, Esc / right-click cancel. */
  bool startModal(char kind);
  bool modalActive() const { return modal_ != 0; }
  void setGrid(bool on) { gridOn_ = on; update(); }
  bool gridOn() const { return gridOn_; }
  /** For automated UI tests: screen position of a world point, and whether the GPU shows the latest result. */
  QPointF screenOf(const facet::V3& p) const { return project(p); }
  /** Camera / tool / display state, for the UI audit's "did this button do anything" check. */
  QVector3D cameraEye() const { return eye(); }
  // Blender's navigation gizmo: read the camera, orbit to an axis, zoom, pan, perspective / orthographic
  float yaw() const { return yaw_; }
  float pitch() const { return pitch_; }
  bool parallel() const { return parallel_; }
  void setParallel(bool on) { parallel_ = on; update(); }
  void zoomBy(float factor) { dist_ = std::clamp(dist_ * factor, 1.f, 3000.f); update(); }
  void panBy(QPointF pixels);
  void orbitBy(float dYaw, float dPitch) { yaw_ += dYaw; pitch_ = std::clamp(pitch_ + dPitch, -89.9f, 89.9f); kind_ = ViewKind::Perspective; update(); }
  QVector3D cameraTarget() const { return target_; }
  QString stateKey() const { return QString("%1 %2 %3 %4 %5 %6 %7 %8 %9").arg(int(kind_)).arg(yaw_).arg(pitch_).arg(dist_).arg(int(tool_)).arg(int(shading_)).arg(target_.x() + 3 * target_.y() + 7 * target_.z()).arg(gumball_).arg(ortho_) + QString(" snap%1 os%2 marks%3").arg(snap_).arg(osnap_).arg(markerCount()); }
  bool synced() const { return !dirty_ && shown_ == doc_->resultPtr(); }
  /** Places to look at (production check findings): drawn through the metal until cleared. */
  void setMarkers(const std::vector<facet::V3>& fails, const std::vector<facet::V3>& warnings) { markFail_ = fails; markWarn_ = warnings; update(); }
  int markerCount() const { return int(markFail_.size() + markWarn_.size()); }
  /** Centre the view on a point, closing in to see it (keeps the view direction). */
  void focusOn(const facet::V3& p, float distance);
  /** A new view next to `o` works the same way: shading, snaps, gumball, grid, tool, markers. Camera and view kind stay. */
  void copySettings(const Viewport& o) {
    shading_ = o.shading_; snap_ = o.snap_; cplaneMode_ = o.cplaneMode_; gumball_ = o.gumball_; ortho_ = o.ortho_; osnap_ = o.osnap_;
    gridOn_ = o.gridOn_; placeR_ = o.placeR_; markFail_ = o.markFail_; markWarn_ = o.markWarn_; wallLimit_ = o.wallLimit_;
    setTool(o.tool_);
  }
  /** Wall-thickness tool warns below this (the production rules' minimum wall). */
  void setWallLimit(double mm) { wallLimit_ = mm; }
  float gizmoLength() const { return dist_ * 0.1f; }

 signals:
  /** A text parameter changed in the view (dragged curve points). */
  void textParamEdited(const QString& id, const std::string& key, const std::string& text, bool live);
  void picked(const QString& nodeId);                                            // Select / Pick click
  void drawn(Viewport::Tool tool, const std::vector<facet::V3>& pts, const QString& plane);
  void surfacePoint(const facet::V3& p, const facet::V3& n);                     // PlaceGems click on metal
  void finishTool();
  void cancelTool();
  void cursorMoved(const facet::V3& p, const QString& plane, const QString& snap);
  void activated(Viewport* v);
  void measured(const QString& text);
  void cameraChanged();
  void contextMenu(QPoint globalPos);  // right-click (no drag) with the Select tool  // after a frame was drawn from a moved camera (the gizmo and view name follow)
  void modalInfo(const QString& text);  // header text while G/R/S runs (empty = finished)
  void handleEdited(const QString& nodeId, const std::string& key, double value, bool live);  // Viewport Control Handle drag
  void xformEdited(const QString& nodeId, const std::string& xf, double scale, bool live);

 protected:
  void initialize(QRhiCommandBuffer* cb) override;
  void render(QRhiCommandBuffer* cb) override;
  void releaseResources() override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  void wheelEvent(QWheelEvent* e) override;
  void keyPressEvent(QKeyEvent* e) override;
  bool event(QEvent* e) override;

 private:
  struct Draw {
    QString nodeId;
    int kind = 0;  // 0 metal, 1 gem, 2 line, 3 cutter, 4 gem wire (facet edges), 5 metal edges, 6 thickness-coloured metal
    QVector4D color;
    float ior = 1.5f, disp = 0;
    std::unique_ptr<QRhiBuffer> vbuf, inst, ubuf;
    std::unique_ptr<QRhiShaderResourceBindings> srb;
    int vertices = 0, instances = 1;
    std::shared_ptr<const facet::Part> part;
  };
  enum class Handle { None, TX, TY, TZ, RX, RY, RZ, S };

  void rebuildDraws(QRhiResourceUpdateBatch* u);
  Draw makeLineDraw(const std::vector<float>& xyz, QVector4D color, QRhiResourceUpdateBatch* u);
  QMatrix4x4 viewProj() const;
  QVector3D eye() const;
  void rayAt(QPointF p, facet::V3& o, facet::V3& d) const;
  QPointF project(const facet::V3& p) const;
  bool pickHit(QPointF p, bool metalOnly, QString* id, facet::V3* hit, facet::V3* nrm) const;
  bool planePoint(QPointF p, facet::V3& out, bool snapIt) const;
  bool selectionBounds(facet::V3& lo, facet::V3& hi) const;
  Handle handleAt(QPointF p) const;
  void buildOverlay(std::vector<float>& v);
  void finishDrawing();
  void rebuildSnaps();
  struct SnapPt { facet::V3 p; int kind; };
  std::vector<SnapPt> snaps_;
  std::vector<std::pair<facet::V3, facet::V3>> snapSegs_;
  std::vector<int> snapSegCurve_;
  std::vector<int> snapNext_;      // the segment that continues each one along its curve (−1: an end)  // which curve each segment belongs to (intersections are between curves)
  bool project_ = false, smartTrack_ = false;
  std::vector<facet::V3> tracks_;            // SmartTrack: the last snapped points
  std::vector<std::pair<facet::V3, facet::V3>> trackLines_;  // drawn while aligned
  bool snapCore(QPointF m, facet::V3& out, QString& label);
  std::shared_ptr<const facet::Result> snapFor_;  // held, not a raw address: a new result can reuse a freed one's address
  QString snapLabel_;
  void addPoint(const facet::V3& q);  // a drawing tool's next point (click or typed)
  facet::V3 measureA_{}, measureB_{};
  std::vector<facet::V3> markFail_, markWarn_;
  double wallLimit_ = 0.6;
  std::shared_ptr<const facet::Result> wallFor_;  // the printed metal the thickness tool's ray tree was built for
  std::shared_ptr<const facet::Bvh> wallBvh_;
  bool hasMeasure_ = false;
  bool snapped_ = false;
  ViewKind kind_ = ViewKind::Perspective;
  bool parallel_ = false, ortho_ = false;
  QVector4D lastCam_{1e9f, 0, 0, 0};
  int osnap_ = End | Mid | Cen | Quad | GemPt | Origin;
  QLabel* snapTag_ = nullptr;  // the snap's name next to the cursor ("Centre", "Origin")

  Document* doc_;
  QRhi* rhi_ = nullptr;
  std::unique_ptr<QRhiGraphicsPipeline> meshPipe_, ghostPipe_, linePipe_, overlayPipe_;
  std::unique_ptr<QRhiBuffer> layoutUbuf_, overlayBuf_, overlayUbuf_;
  std::unique_ptr<QRhiShaderResourceBindings> layoutSrb_, overlaySrb_;
  std::vector<Draw> draws_, grid_;
  std::shared_ptr<const facet::Result> shown_;
  bool dirty_ = true, uploadedOnce_ = false;
  Shading shading_ = Shading::Material;
  bool gemWire_ = false;
  QStringList hoverIds_;

  // camera (turntable around target, Z up)
  QVector3D target_{0, 0, 4};
  float yaw_ = -60, pitch_ = 18, dist_ = 70;
  QPointF last_, press_, mouse_;
  Qt::MouseButton button_ = Qt::NoButton;
  bool dragged_ = false;

  // tools
  Tool tool_ = Tool::Select;
  std::vector<facet::V3> pts_;
  std::vector<facet::V3> anglePts_;  // the last measured angle (drawn until the next)
  facet::V3 hover_{};
  bool hoverOk_ = false;
  facet::V3 hoverN_{0, 0, 1};
  double snap_ = 0.25, placeR_ = 0.75;
  QString cplaneMode_ = "auto";

  // gumball
  bool gumball_ = true;
  Handle drag_ = Handle::None, hot_ = Handle::None;
  facet::Frame xf0_;
  std::vector<std::tuple<QString, facet::Frame, double>> xf0s_;  // every selected object's frame when a move / rotate / scale began
  bool captureXforms();
  bool boxing_ = false;
  bool showBox_ = true, gemLabels_ = false, gemGuides_ = false, print_ = false;
  // Rendered shading: the path tracer's picture over the view, restarted when the camera or the design changes
  void updateLive();
  LiveRender* live_ = nullptr;
  QLabel* rtView_ = nullptr;
  QString rtKey_;
  std::shared_ptr<const facet::render::Scene> rtScene_;
  const void* rtFor_ = nullptr;  // the result rtScene_ was built from
  int rtPass_ = 0;
  float fovY_ = 30.f;
  bool thickMap_ = false;
  double thickMin_ = 0.8, thinnest_ = 0;
  std::unique_ptr<QRhiGraphicsPipeline> thickPipe_;
  QLabel* thickLegend_ = nullptr;
  double guideGap_ = 0.15;
  int guideClashes_ = 0;
  std::vector<QLabel*> gemLabelPool_;
  std::vector<QLabel*> dimLabelPool_;  // dimension values and notes
  mutable std::shared_ptr<const facet::Result> boundsFor_;  // held, so a new result can never reuse its address
  mutable QStringList boundsSel_;
  mutable facet::V3 boundsLo_{}, boundsHi_{};
  mutable bool boundsOk_ = false;
  QLabel* boxLabels_[3] = {nullptr, nullptr, nullptr};
 public:
  void setShowBox(bool on) { showBox_ = on; update(); }
  /** Thickness colour map: the metal coloured by how thick it is straight through, against the minimum wall. */
  void setThicknessMap(bool on, double minWall);
  bool thicknessMap() const { return thickMap_; }
  double thinnestShown() const { return thinnest_; }  // after a frame with the map on: the thinnest vertex, mm
  /** Pictures for reports: the design alone (no gumball, grid, sizes, selection tint or construction curves),
      stones shaded, on a light background that prints well. */
  void setPrintMode() { print_ = true; shading_ = Shading::Studio; gumball_ = gridOn_ = showBox_ = gemLabels_ = gemGuides_ = gemWire_ = false; hoverIds_.clear(); update(); }
  void setGemLabels(bool on) { gemLabels_ = on; update(); }
  /** Gem Guides: rings at half the minimum stone gap around each girdle (red where stones are too close). */
  void setGemGuides(bool on, double gap) { gemGuides_ = on; guideGap_ = gap; update(); }
  int guideClashes() const { return guideClashes_; }  // stones whose guide ring overlaps another (last drawn frame)
  bool gemLabels() const { return gemLabels_; }
  int gemLabelsShown() const { int n = 0; for (auto* l : gemLabelPool_) n += l->isVisible(); return n; }
  bool showBox() const { return showBox_; }
 private:
  // control points of a drawn curve (Rhino F10 / Matrix edit points): shown whenever one curve is selected
  int cpHot_ = -1, cpDrag_ = -1;
  bool cpGems_ = false;                 // the points are stones (Gems on Surface), not curve points
  std::vector<facet::V3> cpNormals_;    // their surface normals (node coordinates)
  bool editablePoints(QString& id, std::vector<facet::V3>& world, facet::Frame& f, double& scale, bool& closed);
  std::string pointsText(const std::vector<facet::V3>& world, const facet::Frame& f, double scale) const;
  void cpMove(QPointF p, bool snapIt, bool live);
  bool cpInsert(QPointF p);
 public:
  int cpAt(QPointF p);  // control point under p (−1: none)
 private:
  QRubberBand* band_ = nullptr;
  void boxSelect(const QRectF& r, bool crossing, bool add);
  void emitXforms(const facet::Frame& activeNew, double activeScale, bool live);
  double s0_ = 1;
  facet::V3 pivot_{};
  float gizmoLen_ = 5;

  // Viewport Control Handles of the open Dynamic Command
  int ctrlHandleAt(QPointF p) const;
  int vpHot_ = -1, vpDrag_ = -1;
  double vpV0_ = 0;
  facet::CtrlHandle vpGrab_;

  // modal G / R / S
  char modal_ = 0;
  int modalAxis_ = -1;
  QString typed_;
  QPointF modalStart_;
  void modalUpdate(bool live);
  void modalEnd(bool apply);
  bool gridOn_ = true;
};
