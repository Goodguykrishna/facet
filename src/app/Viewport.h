// 3D viewport on Qt RHI (Metal on macOS, Direct3D on Windows). Z-up, millimetres.
// Interactive: drawing tools on construction planes, click-to-place gems, gumball, pick prompts.
#pragma once
#include <QMatrix4x4>
#include <QRhiWidget>
#include <QVector3D>
#include <memory>
#include <rhi/qrhi.h>
#include <vector>

#include "Document.h"

class Viewport : public QRhiWidget {
  Q_OBJECT
 public:
  enum class Shading { Material, Studio, Clay };
  enum class Tool { Select, Pick, Curve, Polyline, Line, Circle, Arc, Ellipse, Rectangle, Polygon, PlaceGems };
  explicit Viewport(Document* doc, QWidget* parent = nullptr);
  void setShading(Shading s) { shading_ = s; update(); }
  void frameAll();
  void viewFrom(QVector3D dir);
  bool ready() const { return uploadedOnce_; }

  void setTool(Tool t);
  Tool tool() const { return tool_; }
  void setSnap(double step) { snap_ = step; update(); }
  double snap() const { return snap_; }
  void setCPlaneMode(const QString& m) { cplaneMode_ = m; update(); }
  QString cplane() const;  // resolved: top / front / right
  void setGumball(bool on) { gumball_ = on; update(); }
  bool gumball() const { return gumball_; }
  void setPlaceRadius(double r) { placeR_ = r; }
  /** For automated UI tests: screen position of a world point, and whether the GPU shows the latest result. */
  QPointF screenOf(const facet::V3& p) const { return project(p); }
  bool synced() const { return !dirty_ && shown_ == doc_->resultPtr(); }
  float gizmoLength() const { return dist_ * 0.1f; }

 signals:
  void picked(const QString& nodeId);                                            // Select / Pick click
  void drawn(Viewport::Tool tool, const std::vector<facet::V3>& pts, const QString& plane);
  void surfacePoint(const facet::V3& p, const facet::V3& n);                     // PlaceGems click on metal
  void finishTool();
  void cancelTool();
  void cursorMoved(const facet::V3& p, const QString& plane);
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
    int kind = 0;  // 0 metal, 1 gem, 2 line, 3 cutter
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

  Document* doc_;
  QRhi* rhi_ = nullptr;
  std::unique_ptr<QRhiGraphicsPipeline> meshPipe_, linePipe_, overlayPipe_;
  std::unique_ptr<QRhiBuffer> layoutUbuf_, overlayBuf_, overlayUbuf_;
  std::unique_ptr<QRhiShaderResourceBindings> layoutSrb_, overlaySrb_;
  std::vector<Draw> draws_, grid_;
  std::shared_ptr<const facet::Result> shown_;
  bool dirty_ = true, uploadedOnce_ = false;
  Shading shading_ = Shading::Material;

  // camera (turntable around target, Z up)
  QVector3D target_{0, 0, 4};
  float yaw_ = -60, pitch_ = 18, dist_ = 70;
  QPointF last_, press_, mouse_;
  Qt::MouseButton button_ = Qt::NoButton;
  bool dragged_ = false;

  // tools
  Tool tool_ = Tool::Select;
  std::vector<facet::V3> pts_;
  facet::V3 hover_{};
  bool hoverOk_ = false;
  facet::V3 hoverN_{0, 0, 1};
  double snap_ = 0.25, placeR_ = 0.75;
  QString cplaneMode_ = "auto";

  // gumball
  bool gumball_ = true;
  Handle drag_ = Handle::None, hot_ = Handle::None;
  facet::Frame xf0_;
  double s0_ = 1;
  facet::V3 pivot_{};
  float gizmoLen_ = 5;
};
