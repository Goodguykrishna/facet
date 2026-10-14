#include "Viewport.h"

#include <QFile>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <cmath>

#include "core/data.h"

using namespace facet;

static QShader loadShader(const QString& name) {
  QFile f(name);
  return f.open(QIODevice::ReadOnly) ? QShader::fromSerialized(f.readAll()) : QShader();
}
static QVector4D rgb(unsigned c, float w = 0) { return {((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, w}; }

// Smooth normals that stay sharp across edges steeper than `deg` (metal), or flat facets (gems).
static std::vector<float> withNormals(const Mesh& m, float deg, bool flat) {
  const size_t nt = m.tris();
  std::vector<V3> fn(nt);
  std::vector<std::vector<uint32_t>> vf(m.pos.size() / 3);
  auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
  for (size_t t = 0; t < nt; t++) {
    V3 a = P(m.tri[t * 3]), b = P(m.tri[t * 3 + 1]), c = P(m.tri[t * 3 + 2]);
    fn[t] = cross(b - a, c - a);  // area-weighted
    if (!flat) for (int k = 0; k < 3; k++) vf[m.tri[t * 3 + k]].push_back(uint32_t(t));
  }
  const double cosT = std::cos(deg * DEG);
  std::vector<float> out;
  out.reserve(nt * 18);
  for (size_t t = 0; t < nt; t++) {
    V3 ft = norm(fn[t]);
    for (int k = 0; k < 3; k++) {
      uint32_t v = m.tri[t * 3 + k];
      V3 n = ft;
      if (!flat) {
        n = {};
        for (uint32_t g : vf[v]) if (dot(norm(fn[g]), ft) > cosT) n = n + fn[g];
        n = norm(n);
      }
      V3 p = P(v);
      out.insert(out.end(), {float(p.x), float(p.y), float(p.z), float(n.x), float(n.y), float(n.z)});
    }
  }
  return out;
}

Viewport::Viewport(Document* doc, QWidget* parent) : QRhiWidget(parent), doc_(doc) {
  setSampleCount(4);
  setMouseTracking(false);
  setFocusPolicy(Qt::StrongFocus);
  connect(doc_, &Document::evaluated, this, [this] { dirty_ = true; update(); });
  connect(doc_, &Document::structureChanged, this, [this] { update(); });
}

void Viewport::releaseResources() {
  draws_.clear(); grid_.clear();
  meshPipe_.reset(); linePipe_.reset(); layoutSrb_.reset(); layoutUbuf_.reset();
  rhi_ = nullptr;
}

void Viewport::initialize(QRhiCommandBuffer* cb) {
  if (rhi_ != rhi()) { releaseResources(); rhi_ = rhi(); dirty_ = true; }
  if (meshPipe_) return;
  layoutUbuf_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 112));
  layoutUbuf_->create();
  layoutSrb_.reset(rhi_->newShaderResourceBindings());
  layoutSrb_->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage, layoutUbuf_.get())});
  layoutSrb_->create();

  meshPipe_.reset(rhi_->newGraphicsPipeline());
  meshPipe_->setShaderStages({{QRhiShaderStage::Vertex, loadShader(":/shaders/mesh.vert.qsb")}, {QRhiShaderStage::Fragment, loadShader(":/shaders/mesh.frag.qsb")}});
  QRhiVertexInputLayout ml;
  ml.setBindings({{6 * sizeof(float)}, {16 * sizeof(float), QRhiVertexInputBinding::PerInstance}});
  ml.setAttributes({{0, 0, QRhiVertexInputAttribute::Float3, 0}, {0, 1, QRhiVertexInputAttribute::Float3, 3 * sizeof(float)},
                    {1, 2, QRhiVertexInputAttribute::Float4, 0}, {1, 3, QRhiVertexInputAttribute::Float4, 16},
                    {1, 4, QRhiVertexInputAttribute::Float4, 32}, {1, 5, QRhiVertexInputAttribute::Float4, 48}});
  meshPipe_->setVertexInputLayout(ml);
  meshPipe_->setDepthTest(true);
  meshPipe_->setDepthWrite(true);
  meshPipe_->setCullMode(QRhiGraphicsPipeline::None);
  meshPipe_->setSampleCount(sampleCount());
  meshPipe_->setShaderResourceBindings(layoutSrb_.get());
  meshPipe_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
  meshPipe_->create();

  linePipe_.reset(rhi_->newGraphicsPipeline());
  linePipe_->setShaderStages({{QRhiShaderStage::Vertex, loadShader(":/shaders/line.vert.qsb")}, {QRhiShaderStage::Fragment, loadShader(":/shaders/line.frag.qsb")}});
  QRhiVertexInputLayout ll;
  ll.setBindings({{3 * sizeof(float)}});
  ll.setAttributes({{0, 0, QRhiVertexInputAttribute::Float3, 0}});
  linePipe_->setVertexInputLayout(ll);
  linePipe_->setTopology(QRhiGraphicsPipeline::Lines);
  linePipe_->setDepthTest(true);
  linePipe_->setDepthWrite(false);
  QRhiGraphicsPipeline::TargetBlend blend;
  blend.enable = true;
  blend.srcColor = QRhiGraphicsPipeline::SrcAlpha;
  blend.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
  linePipe_->setTargetBlends({blend});
  linePipe_->setSampleCount(sampleCount());
  linePipe_->setShaderResourceBindings(layoutSrb_.get());
  linePipe_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
  linePipe_->create();

  // construction grid on the XY plane: 1 mm minor, 5 mm major (Matrix default)
  QRhiResourceUpdateBatch* u = rhi_->nextResourceUpdateBatch();
  std::vector<float> minor, major, ax, ay;
  for (int i = -40; i <= 40; i++) {
    auto& v = i == 0 ? major : (i % 5 == 0 ? major : minor);
    if (i == 0) {
      ax.insert(ax.end(), {-40.f, 0, 0, 40.f, 0, 0});
      ay.insert(ay.end(), {0, -40.f, 0, 0, 40.f, 0});
      continue;
    }
    v.insert(v.end(), {float(i), -40.f, 0, float(i), 40.f, 0, -40.f, float(i), 0, 40.f, float(i), 0});
  }
  grid_.push_back(makeLineDraw(minor, {1, 1, 1, 0.07f}, u));
  grid_.push_back(makeLineDraw(major, {1, 1, 1, 0.16f}, u));
  grid_.push_back(makeLineDraw(ax, {0.85f, 0.3f, 0.3f, 0.7f}, u));
  grid_.push_back(makeLineDraw(ay, {0.45f, 0.75f, 0.3f, 0.7f}, u));
  cb->resourceUpdate(u);
}

Viewport::Draw Viewport::makeLineDraw(const std::vector<float>& xyz, QVector4D color, QRhiResourceUpdateBatch* u) {
  Draw d;
  d.kind = 2;
  d.color = color;
  d.vertices = int(xyz.size() / 3);
  d.vbuf.reset(rhi_->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, quint32(std::max<size_t>(12, xyz.size() * 4))));
  d.vbuf->create();
  if (!xyz.empty()) u->uploadStaticBuffer(d.vbuf.get(), xyz.data());
  d.ubuf.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 80));
  d.ubuf->create();
  d.srb.reset(rhi_->newShaderResourceBindings());
  d.srb->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage, d.ubuf.get())});
  d.srb->create();
  return d;
}

void Viewport::rebuildDraws(QRhiResourceUpdateBatch* u) {
  draws_.clear();
  shown_ = doc_->resultPtr();
  for (auto& part : shown_->parts) {
    if (part.role == Part::Line) {
      Draw d = makeLineDraw(part.lines, {0.08f, 0.08f, 0.08f, 0.9f}, u);
      d.nodeId = QString::fromStdString(part.nodeId);
      draws_.push_back(std::move(d));
      continue;
    }
    Draw d;
    d.nodeId = QString::fromStdString(part.nodeId);
    d.part = std::shared_ptr<const Part>(shown_, &part);
    bool gem = part.role == Part::Gem;
    d.kind = gem ? 1 : 0;
    if (gem) {
      const Stone& s = stone(part.material);
      d.color = rgb(s.color);
      d.ior = float(s.ior);
      d.disp = float(s.disp);
    } else {
      d.color = rgb(metal(part.material).color);
    }
    std::vector<float> v = withNormals(part.mesh, 34, gem);
    d.vertices = int(v.size() / 6);
    d.vbuf.reset(rhi_->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, quint32(std::max<size_t>(24, v.size() * 4))));
    d.vbuf->create();
    if (!v.empty()) u->uploadStaticBuffer(d.vbuf.get(), v.data());
    std::vector<float> inst;
    std::vector<Frame> frames = gem ? part.frames : std::vector<Frame>{Frame{}};
    for (auto& f : frames) { float m[16]; f.toMat4(m); inst.insert(inst.end(), m, m + 16); }
    d.instances = int(frames.size());
    d.inst.reset(rhi_->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, quint32(inst.size() * 4)));
    d.inst->create();
    u->uploadStaticBuffer(d.inst.get(), inst.data());
    d.ubuf.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 112));
    d.ubuf->create();
    d.srb.reset(rhi_->newShaderResourceBindings());
    d.srb->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage, d.ubuf.get())});
    d.srb->create();
    draws_.push_back(std::move(d));
  }
}

QVector3D Viewport::eye() const {
  float y = qDegreesToRadians(yaw_), p = qDegreesToRadians(pitch_);
  return target_ + QVector3D(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)) * dist_;
}
QMatrix4x4 Viewport::viewProj() const {
  QMatrix4x4 proj = rhi_ ? rhi_->clipSpaceCorrMatrix() : QMatrix4x4();
  QSize s = renderTarget() ? renderTarget()->pixelSize() : size();
  proj.perspective(30.f, s.width() / float(std::max(1, s.height())), dist_ * 0.01f, dist_ * 20.f);
  QMatrix4x4 view;
  QVector3D up(0, 0, 1);
  if (std::fabs(pitch_) > 89.5f) up = QVector3D(-std::cos(qDegreesToRadians(yaw_)), -std::sin(qDegreesToRadians(yaw_)), 0);
  view.lookAt(eye(), target_, up);
  return proj * view;
}

void Viewport::render(QRhiCommandBuffer* cb) {
  QRhiResourceUpdateBatch* u = rhi_->nextResourceUpdateBatch();
  if (dirty_ && doc_->resultPtr()) { rebuildDraws(u); dirty_ = false; uploadedOnce_ = true; }
  const QMatrix4x4 vp = viewProj();
  const QVector3D e = eye();
  const bool studio = shading_ == Shading::Studio;
  const QString sel = doc_->selected();
  for (auto& d : draws_) {
    if (d.kind == 2) {
      QVector4D c = d.nodeId == sel ? QVector4D(1.0f, 0.78f, 0.25f, 1) : (studio ? QVector4D(0, 0, 0, 0) : d.color);
      u->updateDynamicBuffer(d.ubuf.get(), 0, 64, vp.constData());
      u->updateDynamicBuffer(d.ubuf.get(), 64, 16, &c);
      continue;
    }
    float kind = shading_ == Shading::Clay ? 2.f : float(d.kind);
    QVector4D cam(e, 1), col = d.color, params(kind, d.ior, d.disp, studio ? 1.f : 0.f);
    col.setW(d.nodeId == sel ? 1.f : 0.f);
    u->updateDynamicBuffer(d.ubuf.get(), 0, 64, vp.constData());
    u->updateDynamicBuffer(d.ubuf.get(), 64, 16, &cam);
    u->updateDynamicBuffer(d.ubuf.get(), 80, 16, &col);
    u->updateDynamicBuffer(d.ubuf.get(), 96, 16, &params);
  }
  for (auto& g : grid_) {
    u->updateDynamicBuffer(g.ubuf.get(), 0, 64, vp.constData());
    u->updateDynamicBuffer(g.ubuf.get(), 64, 16, &g.color);
  }

  const QColor bg = studio ? QColor(244, 244, 242) : QColor(60, 60, 60);
  cb->beginPass(renderTarget(), bg, {1.0f, 0}, u);
  const QSize s = renderTarget()->pixelSize();
  cb->setViewport(QRhiViewport(0, 0, s.width(), s.height()));
  cb->setGraphicsPipeline(meshPipe_.get());
  for (auto& d : draws_) {
    if (d.kind == 2 || !d.vertices) continue;
    cb->setShaderResources(d.srb.get());
    const QRhiCommandBuffer::VertexInput in[] = {{d.vbuf.get(), 0}, {d.inst.get(), 0}};
    cb->setVertexInput(0, 2, in);
    cb->draw(quint32(d.vertices), quint32(d.instances));
  }
  cb->setGraphicsPipeline(linePipe_.get());
  auto drawLines = [&](Draw& d) {
    if (!d.vertices) return;
    cb->setShaderResources(d.srb.get());
    const QRhiCommandBuffer::VertexInput in(d.vbuf.get(), 0);
    cb->setVertexInput(0, 1, &in);
    cb->draw(quint32(d.vertices));
  };
  if (!studio) for (auto& g : grid_) drawLines(g);
  for (auto& d : draws_) if (d.kind == 2) drawLines(d);
  cb->endPass();
}

// ---------------- camera + picking ----------------

void Viewport::frameAll() {
  QVector3D lo(1e9, 1e9, 1e9), hi(-1e9, -1e9, -1e9);
  for (auto& p : doc_->result().parts) {
    auto grow = [&](const Mesh& m, const Frame& f) {
      for (size_t i = 0; i < m.pos.size(); i += 3) {
        V3 q = f.apply({m.pos[i], m.pos[i + 1], m.pos[i + 2]});
        lo = QVector3D(std::min(lo.x(), float(q.x)), std::min(lo.y(), float(q.y)), std::min(lo.z(), float(q.z)));
        hi = QVector3D(std::max(hi.x(), float(q.x)), std::max(hi.y(), float(q.y)), std::max(hi.z(), float(q.z)));
      }
    };
    if (p.role == Part::Gem) for (auto& f : p.frames) grow(p.mesh, f);
    else if (p.role == Part::Metal) grow(p.mesh, Frame{});
  }
  if (lo.x() > hi.x()) return;
  target_ = (lo + hi) * 0.5f;
  float r = (hi - lo).length() * 0.5f;
  dist_ = r / std::sin(qDegreesToRadians(15.f)) * 1.1f;
  update();
}
void Viewport::viewFrom(QVector3D d) {
  d.normalize();
  yaw_ = qRadiansToDegrees(std::atan2(d.y(), d.x()));
  pitch_ = qRadiansToDegrees(std::asin(std::clamp(d.z(), -1.f, 1.f)));
  frameAll();
}

void Viewport::mousePressEvent(QMouseEvent* e) {
  last_ = press_ = e->position();
  button_ = e->button();
  dragged_ = false;
}
void Viewport::mouseMoveEvent(QMouseEvent* e) {
  QPointF d = e->position() - last_;
  last_ = e->position();
  if ((e->position() - press_).manhattanLength() > 3) dragged_ = true;
  if (!dragged_) return;
  bool pan = e->modifiers() & Qt::ShiftModifier;
  if (pan) {
    float k = dist_ * 0.0018f;
    float y = qDegreesToRadians(yaw_), p = qDegreesToRadians(pitch_);
    QVector3D right(-std::sin(y), std::cos(y), 0);
    QVector3D up = QVector3D::crossProduct(QVector3D(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)), right);
    target_ += (-right * float(d.x()) + up * float(d.y())) * k;
  } else {
    yaw_ -= float(d.x()) * 0.4f;
    pitch_ = std::clamp(pitch_ + float(d.y()) * 0.4f, -89.9f, 89.9f);
  }
  update();
}
void Viewport::mouseReleaseEvent(QMouseEvent* e) {
  if (!dragged_ && button_ == Qt::LeftButton) emit picked(pick(e->position()));
  button_ = Qt::NoButton;
}
void Viewport::wheelEvent(QWheelEvent* e) {
  if (!e->pixelDelta().isNull() && e->source() == Qt::MouseEventSynthesizedBySystem) {
    // MacBook trackpad two-finger swipe: orbit (Blender default); shift = pan
    QPoint d = e->pixelDelta();
    if (e->modifiers() & Qt::ShiftModifier) {
      float k = dist_ * 0.0018f, y = qDegreesToRadians(yaw_);
      target_ += QVector3D(std::sin(y), -std::cos(y), 0) * float(d.x()) * k + QVector3D(0, 0, float(d.y())) * k;
    } else {
      yaw_ -= d.x() * 0.3f;
      pitch_ = std::clamp(pitch_ + d.y() * 0.3f, -89.9f, 89.9f);
    }
  } else {
    dist_ = std::clamp(dist_ * std::pow(0.999f, float(e->angleDelta().y())), 2.f, 2000.f);
  }
  update();
}
bool Viewport::event(QEvent* e) {
  if (e->type() == QEvent::NativeGesture) {  // trackpad pinch = zoom
    auto* g = static_cast<QNativeGestureEvent*>(e);
    if (g->gestureType() == Qt::ZoomNativeGesture) { dist_ = std::clamp(dist_ / (1.f + float(g->value())), 2.f, 2000.f); update(); return true; }
  }
  return QRhiWidget::event(e);
}

QString Viewport::pick(QPointF p) const {
  if (!rhi_) return {};
  QSize s = size();
  QMatrix4x4 inv = viewProj().inverted();
  float x = float(2 * p.x() / s.width() - 1), y = float(1 - 2 * p.y() / s.height());
  if (rhi_->isYUpInNDC() == false) y = -y;
  QVector3D a = inv.map(QVector3D(x, y, rhi_->isClipDepthZeroToOne() ? 0.f : -1.f)), b = inv.map(QVector3D(x, y, 1.f));
  V3 ro{a.x(), a.y(), a.z()}, rd = norm(V3{b.x() - a.x(), b.y() - a.y(), b.z() - a.z()});
  double best = 1e18;
  QString hit;
  for (auto& d : draws_) {
    if (!d.part) continue;
    const Mesh& m = d.part->mesh;
    std::vector<Frame> frames = d.kind == 1 ? d.part->frames : std::vector<Frame>{Frame{}};
    for (auto& f : frames) {
      // ray into the instance's local space (frames are orthonormal)
      V3 o = ro - f.o, lo{dot(o, f.x), dot(o, f.y), dot(o, f.z)}, ld{dot(rd, f.x), dot(rd, f.y), dot(rd, f.z)};
      for (size_t t = 0; t < m.tri.size(); t += 3) {
        auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
        V3 v0 = P(m.tri[t]), e1 = P(m.tri[t + 1]) - v0, e2 = P(m.tri[t + 2]) - v0;
        V3 pv = cross(ld, e2);
        double det = dot(e1, pv);
        if (std::fabs(det) < 1e-12) continue;
        V3 tv = lo - v0;
        double uu = dot(tv, pv) / det;
        if (uu < 0 || uu > 1) continue;
        V3 qv = cross(tv, e1);
        double vv = dot(ld, qv) / det;
        if (vv < 0 || uu + vv > 1) continue;
        double tt = dot(e2, qv) / det;
        if (tt > 0 && tt < best) { best = tt; hit = d.nodeId; }
      }
    }
  }
  return hit;
}
