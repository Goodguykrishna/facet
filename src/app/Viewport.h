// 3D viewport on Qt RHI (Metal on macOS, Direct3D on Windows). Z-up, millimetres.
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
  explicit Viewport(Document* doc, QWidget* parent = nullptr);
  void setShading(Shading s) { shading_ = s; update(); }
  Shading shading() const { return shading_; }
  void frameAll();
  void viewFrom(QVector3D dir);  // e.g. (0,-1,0) = Front
  bool ready() const { return uploadedOnce_; }

 signals:
  void picked(const QString& nodeId);

 protected:
  void initialize(QRhiCommandBuffer* cb) override;
  void render(QRhiCommandBuffer* cb) override;
  void releaseResources() override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  void wheelEvent(QWheelEvent* e) override;
  bool event(QEvent* e) override;

 private:
  struct Draw {
    QString nodeId;
    int kind = 0;  // 0 metal, 1 gem, 2 line
    QVector4D color;
    float ior = 1.5f, disp = 0;
    std::unique_ptr<QRhiBuffer> vbuf, inst, ubuf;
    std::unique_ptr<QRhiShaderResourceBindings> srb;
    int vertices = 0, instances = 1;
    // picking copy
    std::shared_ptr<const facet::Part> part;
  };
  void rebuildDraws(QRhiResourceUpdateBatch* u);
  Draw makeLineDraw(const std::vector<float>& xyz, QVector4D color, QRhiResourceUpdateBatch* u);
  QMatrix4x4 viewProj() const;
  QVector3D eye() const;
  QString pick(QPointF p) const;

  Document* doc_;
  QRhi* rhi_ = nullptr;
  std::unique_ptr<QRhiGraphicsPipeline> meshPipe_, linePipe_;
  std::unique_ptr<QRhiBuffer> layoutUbuf_;
  std::unique_ptr<QRhiShaderResourceBindings> layoutSrb_;
  std::vector<Draw> draws_, grid_;
  std::shared_ptr<const facet::Result> shown_;
  bool dirty_ = true, uploadedOnce_ = false;
  QString shownSelection_;
  Shading shading_ = Shading::Material;
  Shading shownShading_ = Shading::Material;

  // camera (turntable around target, Z up)
  QVector3D target_{0, 0, 4};
  float yaw_ = -60, pitch_ = 18, dist_ = 70;
  QPointF last_, press_;
  Qt::MouseButton button_ = Qt::NoButton;
  bool dragged_ = false;
};
