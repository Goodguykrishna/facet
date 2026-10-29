#include "Viewport.h"

#include <QSettings>

#include "LiveRender.h"

#include <QLabel>
#include <QRubberBand>

#include <QFile>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <cmath>
#include <optional>
#include <set>

#include "core/analysis.h"
#include "core/builder_util.h"
#include "core/bvh.h"
#include "core/data.h"

using namespace facet;

static QShader loadShader(const QString& name) {
  QFile f(name);
  return f.open(QIODevice::ReadOnly) ? QShader::fromSerialized(f.readAll()) : QShader();
}
static QVector4D rgb(unsigned c, float w = 0) { return {((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, w}; }
static V3 rotateAbout(V3 v, V3 axis, double ang) {  // Rodrigues
  double c = std::cos(ang), s = std::sin(ang);
  return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1 - c));
}

// Smooth normals that stay sharp across edges steeper than `deg` (metal), or flat facets (gems).
static std::vector<float> withNormals(const Mesh& m, float deg, bool flat) {
  const size_t nt = m.tris();
  std::vector<V3> fn(nt);
  std::vector<std::vector<uint32_t>> vf(m.pos.size() / 3);
  auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
  for (size_t t = 0; t < nt; t++) {
    V3 a = P(m.tri[t * 3]), b = P(m.tri[t * 3 + 1]), c = P(m.tri[t * 3 + 2]);
    fn[t] = cross(b - a, c - a);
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
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  connect(doc_, &Document::evaluated, this, [this] { dirty_ = true; update(); });
  connect(doc_, &Document::structureChanged, this, [this] { update(); });
}

void Viewport::setTool(Tool t) {
  tool_ = t;
  typed_.clear();
  if (snapTag_) snapTag_->hide();
  pts_.clear();
  drag_ = Handle::None;
  setCursor(t == Tool::Select ? Qt::ArrowCursor : t == Tool::Pick ? Qt::PointingHandCursor : Qt::CrossCursor);
  update();
}

QString Viewport::cplane() const {
  if (cplaneMode_ != "auto") return cplaneMode_;
  QVector3D d = (eye() - target_).normalized();
  float ax = std::fabs(d.x()), ay = std::fabs(d.y()), az = std::fabs(d.z());
  if (az >= 0.85f || (az >= ax && az >= ay && az > 0.6f)) return "top";
  if (ay >= 0.85f) return "front";
  if (ax >= 0.85f) return "right";
  return "top";  // perspective: draw on the ground plane like Rhino
}

void Viewport::updateLive() {
  auto res = doc_->resultPtr();
  if (shading_ != Shading::Studio || print_ || !res || res->parts.empty()) {
    if (live_ && (live_->running() || rtView_->isVisible())) { live_->stop(); rtView_->hide(); rtKey_.clear(); rtPass_ = 0; }
    return;
  }
  const QVector3D e = eye();
  const QString key = QString("%1 %2 %3 %4 %5 %6 %7").arg(e.x()).arg(e.y()).arg(e.z()).arg(target_.x()).arg(target_.y()).arg(target_.z()).arg(width()) +
                      QString(" %1 %2").arg(height()).arg(quintptr(res.get()));
  if (key == rtKey_) return;
  rtKey_ = key;
  if (!live_) {
    live_ = new LiveRender(this);
    rtView_ = new QLabel(this);
    rtView_->setObjectName("liveRender");
    rtView_->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(live_, &LiveRender::frame, this, [this](const QImage& img, int pass) {
      const qreal dpr = devicePixelRatioF();
      QPixmap pm = QPixmap::fromImage(img.scaled(size() * dpr, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
      pm.setDevicePixelRatio(dpr);
      rtView_->setGeometry(rect());
      rtView_->setPixmap(pm);
      rtView_->lower();  // gem labels, dimensions and the legend stay readable on top
      rtView_->show();
      rtPass_ = pass;
    });
  }
  QSettings st;
  if (rtFor_ != res.get()) {
    // the Render workspace's metal / finish / stone choices (empty: as designed)
    const double rough = st.value("render/roughness", -1).toDouble();
    rtScene_ = facet::render::buildScene(*res, false, {st.value("render/metal").toString().toStdString(), st.value("render/stone").toString().toStdString(), float(rough)});
    rtFor_ = res.get();
  }
  facet::render::Settings s;
  // half the view's pixels: the first passes arrive at once, and the view's own scaling smooths the rest
  const bool perf = st.value("render/performance", false).toBool();  // KeyShot's Performance Mode: fast and rough
  const double scale = perf ? 0.35 : st.value("render/livePreview", 1.0).toDouble();
  s.width = std::max(32, int(width() * scale));
  s.height = std::max(24, int(height() * scale));
  s.exposure = st.value("render/exposure", 0).toInt() / 10.0;
  s.maxDepth = perf ? std::min(8, st.value("render/bounces", 24).toInt()) : st.value("render/bounces", 24).toInt();
  s.samples = 1024;
  const int studio = st.value("render/studio", 0).toInt();
  s.studio = studio == 1 ? facet::render::Studio::Black : studio == 2 ? facet::render::Studio::Warm : facet::render::Studio::White;
  s.eye = {e.x(), e.y(), e.z()};
  s.target = {target_.x(), target_.y(), target_.z()};
  if (std::fabs(pitch_) > 89.5f) s.up = {-std::cos(qDegreesToRadians(yaw_)), -std::sin(qDegreesToRadians(yaw_)), 0};
  s.fovY = fovY_;
  rtPass_ = 0;
  live_->start(rtScene_, s);
}

void Viewport::releaseResources() {
  draws_.clear(); grid_.clear();
  meshPipe_.reset(); ghostPipe_.reset(); thickPipe_.reset(); linePipe_.reset(); overlayPipe_.reset();
  layoutSrb_.reset(); layoutUbuf_.reset(); overlaySrb_.reset(); overlayUbuf_.reset(); overlayBuf_.reset();
  rhi_ = nullptr;
}

void Viewport::initialize(QRhiCommandBuffer* cb) {
  if (rhi_ != rhi()) { releaseResources(); rhi_ = rhi(); dirty_ = true; }
  if (meshPipe_) return;
  const auto stages = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
  layoutUbuf_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 112));
  layoutUbuf_->create();
  layoutSrb_.reset(rhi_->newShaderResourceBindings());
  layoutSrb_->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, stages, layoutUbuf_.get())});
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

  QRhiGraphicsPipeline::TargetBlend blend;
  blend.enable = true;
  blend.srcColor = QRhiGraphicsPipeline::SrcAlpha;
  blend.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;

  ghostPipe_.reset(rhi_->newGraphicsPipeline());
  ghostPipe_->setShaderStages({{QRhiShaderStage::Vertex, loadShader(":/shaders/mesh.vert.qsb")}, {QRhiShaderStage::Fragment, loadShader(":/shaders/mesh.frag.qsb")}});
  ghostPipe_->setVertexInputLayout(ml);
  ghostPipe_->setDepthTest(true);
  ghostPipe_->setDepthWrite(false);
  ghostPipe_->setCullMode(QRhiGraphicsPipeline::None);
  QRhiGraphicsPipeline::TargetBlend ghost;
  ghost.enable = true;
  ghost.srcColor = QRhiGraphicsPipeline::ConstantAlpha;
  ghost.dstColor = QRhiGraphicsPipeline::OneMinusConstantAlpha;
  ghostPipe_->setTargetBlends({ghost});
  ghostPipe_->setSampleCount(sampleCount());
  ghostPipe_->setShaderResourceBindings(layoutSrb_.get());
  ghostPipe_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
  ghostPipe_->create();

  linePipe_.reset(rhi_->newGraphicsPipeline());
  linePipe_->setShaderStages({{QRhiShaderStage::Vertex, loadShader(":/shaders/line.vert.qsb")}, {QRhiShaderStage::Fragment, loadShader(":/shaders/line.frag.qsb")}});
  QRhiVertexInputLayout ll;
  ll.setBindings({{3 * sizeof(float)}});
  ll.setAttributes({{0, 0, QRhiVertexInputAttribute::Float3, 0}});
  linePipe_->setVertexInputLayout(ll);
  linePipe_->setTopology(QRhiGraphicsPipeline::Lines);
  linePipe_->setDepthTest(true);
  linePipe_->setDepthWrite(false);
  linePipe_->setTargetBlends({blend});
  linePipe_->setSampleCount(sampleCount());
  linePipe_->setShaderResourceBindings(layoutSrb_.get());
  linePipe_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
  linePipe_->create();

  // overlay: per-vertex colour lines drawn on top (previews, gumball)
  overlayUbuf_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 64));
  overlayUbuf_->create();
  overlayBuf_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, 7 * 4 * 60000));
  overlayBuf_->create();
  overlaySrb_.reset(rhi_->newShaderResourceBindings());
  overlaySrb_->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage, overlayUbuf_.get())});
  overlaySrb_->create();
  overlayPipe_.reset(rhi_->newGraphicsPipeline());
  overlayPipe_->setShaderStages({{QRhiShaderStage::Vertex, loadShader(":/shaders/overlay.vert.qsb")}, {QRhiShaderStage::Fragment, loadShader(":/shaders/overlay.frag.qsb")}});
  QRhiVertexInputLayout ol;
  ol.setBindings({{7 * sizeof(float)}});
  ol.setAttributes({{0, 0, QRhiVertexInputAttribute::Float3, 0}, {0, 1, QRhiVertexInputAttribute::Float4, 3 * sizeof(float)}});
  overlayPipe_->setVertexInputLayout(ol);
  overlayPipe_->setTopology(QRhiGraphicsPipeline::Lines);
  overlayPipe_->setDepthTest(false);
  overlayPipe_->setDepthWrite(false);
  overlayPipe_->setTargetBlends({blend});
  overlayPipe_->setSampleCount(sampleCount());
  overlayPipe_->setShaderResourceBindings(overlaySrb_.get());
  overlayPipe_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
  overlayPipe_->create();

  // thickness map: the overlay shaders (position + colour per vertex) on solid, depth-tested triangles
  thickPipe_.reset(rhi_->newGraphicsPipeline());
  thickPipe_->setShaderStages({{QRhiShaderStage::Vertex, loadShader(":/shaders/overlay.vert.qsb")}, {QRhiShaderStage::Fragment, loadShader(":/shaders/overlay.frag.qsb")}});
  thickPipe_->setVertexInputLayout(ol);
  thickPipe_->setTopology(QRhiGraphicsPipeline::Triangles);
  thickPipe_->setDepthTest(true);
  thickPipe_->setDepthWrite(true);
  thickPipe_->setCullMode(QRhiGraphicsPipeline::None);
  thickPipe_->setSampleCount(sampleCount());
  thickPipe_->setShaderResourceBindings(overlaySrb_.get());
  thickPipe_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
  thickPipe_->create();

  QRhiResourceUpdateBatch* u = rhi_->nextResourceUpdateBatch();
  std::vector<float> minor, major, ax, ay;
  for (int i = -60; i <= 60; i++) {
    if (i == 0) { ax.insert(ax.end(), {-60.f, 0, 0, 60.f, 0, 0}); ay.insert(ay.end(), {0, -60.f, 0, 0, 60.f, 0}); continue; }
    auto& v = i % 5 == 0 ? major : minor;
    v.insert(v.end(), {float(i), -60.f, 0, float(i), 60.f, 0, -60.f, float(i), 0, 60.f, float(i), 0});
  }
  grid_.push_back(makeLineDraw(minor, {1, 1, 1, 0.06f}, u));
  grid_.push_back(makeLineDraw(major, {1, 1, 1, 0.15f}, u));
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

// Facet edges of a cut stone: where two facets meet at an angle, plus open borders (the girdle outline on flat cuts).
// Positions are matched, not vertex indices: faceted meshes repeat vertices per facet.
static std::vector<float> facetEdges(const Mesh& m, const std::vector<Frame>& frames, double cosLimit = 0.995) {
  struct Key { int64_t a[3], b[3]; bool operator<(const Key& o) const { return std::lexicographical_compare(&a[0], &a[0] + 6, &o.a[0], &o.a[0] + 6); } };
  auto q = [](float v) { return int64_t(std::llround(double(v) * 1e4)); };
  std::map<Key, std::vector<V3>> faces;  // edge → normals of the faces using it
  std::map<Key, std::pair<V3, V3>> ends;
  for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
    V3 p[3];
    for (int k = 0; k < 3; k++) p[k] = {m.pos[m.tri[t + k] * 3], m.pos[m.tri[t + k] * 3 + 1], m.pos[m.tri[t + k] * 3 + 2]};
    const V3 n = norm(facet::cross(p[1] - p[0], p[2] - p[0]));
    for (int k = 0; k < 3; k++) {
      V3 a = p[k], b = p[(k + 1) % 3];
      Key key{{q(float(a.x)), q(float(a.y)), q(float(a.z))}, {q(float(b.x)), q(float(b.y)), q(float(b.z))}};
      if (std::lexicographical_compare(&key.b[0], &key.b[0] + 3, &key.a[0], &key.a[0] + 3)) { std::swap(key.a, key.b); std::swap(a, b); }
      faces[key].push_back(n);
      ends[key] = {a, b};
    }
  }
  std::vector<std::pair<V3, V3>> edges;
  for (auto& [key, ns] : faces)
    if (ns.size() != 2 || dot(ns[0], ns[1]) < cosLimit) edges.push_back(ends[key]);  // a crease (> ~6°) or a border
  std::vector<float> out;
  out.reserve(edges.size() * frames.size() * 6);
  for (auto& f : frames)
    for (auto& [a, b] : edges) {
      V3 wa = f.apply(a), wb = f.apply(b);
      out.insert(out.end(), {float(wa.x), float(wa.y), float(wa.z), float(wb.x), float(wb.y), float(wb.z)});
    }
  return out;
}

// the colour for a wall this thick: red under the minimum, orange / yellow close to it, green with room to spare
static QVector4D thickColour(float t, double minWall) {
  if (!std::isfinite(t)) return {0.55f, 0.55f, 0.58f, 1};
  if (t < minWall) return {0.92f, 0.16f, 0.12f, 1};
  if (t < minWall * 1.25) return {0.97f, 0.52f, 0.12f, 1};
  if (t < minWall * 1.6) return {0.96f, 0.84f, 0.2f, 1};
  return {0.26f, 0.72f, 0.36f, 1};
}

void Viewport::rebuildDraws(QRhiResourceUpdateBatch* u) {
  draws_.clear();
  shown_ = doc_->resultPtr();
  for (auto& part : shown_->parts) {
    if (part.role == Part::Line) {
      Draw d = makeLineDraw(part.lines, {0.06f, 0.06f, 0.06f, 0.95f}, u);
      d.nodeId = QString::fromStdString(part.nodeId);
      d.part = std::shared_ptr<const Part>(shown_, &part);
      draws_.push_back(std::move(d));
      continue;
    }
    Draw d;
    d.nodeId = QString::fromStdString(part.nodeId);
    d.part = std::shared_ptr<const Part>(shown_, &part);
    const bool gem = part.role == Part::Gem;
    d.kind = gem ? 1 : part.role == Part::Tool ? 3 : 0;
    if (gem) { const Stone& s = stone(part.material); d.color = rgb(s.color); d.ior = float(s.ior); d.disp = float(s.disp); }
    else if (part.role == Part::Metal) d.color = rgb(metal(part.material).color);
    else d.color = {0.8f, 0.2f, 0.2f, 0};
    // Blender's Shade Flat / Smooth / Auto Smooth for the metal; stones always show their facets
    const float angle = float(QSettings().value("display/shadeAngle", 34.0).toDouble());
    std::vector<float> v = withNormals(part.mesh, angle, gem || angle <= 0);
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
    const QVector4D gemColor = d.color;
    draws_.push_back(std::move(d));
    if (gem) {  // the stone's facet edges, drawn instead of the fill when gem wireframe is on
      Draw w = makeLineDraw(facetEdges(part.mesh, part.frames), gemColor, u);
      w.kind = 4;
      w.nodeId = QString::fromStdString(part.nodeId);
      w.part = std::shared_ptr<const Part>(shown_, &part);
      draws_.push_back(std::move(w));
    } else if (part.role == Part::Metal && (shading_ == Shading::Wireframe || shading_ == Shading::Ghosted)) {
      // the metal's creases (> ~14°) and open borders: only built while a mode shows them, it costs a pass over every edge
      Draw w = makeLineDraw(facetEdges(part.mesh, {Frame{}}, 0.97), {0.85f, 0.7f, 0.35f, 1}, u);
      w.kind = 5;
      w.nodeId = QString::fromStdString(part.nodeId);
      w.part = std::shared_ptr<const Part>(shown_, &part);
      draws_.push_back(std::move(w));
    }
  }
  if (thickMap_ && !shown_->metalUnion.tri.empty()) {  // the printed metal, coloured by its thickness at each corner
    const Mesh& m = shown_->metalUnion;
    const std::vector<float> th = vertexThickness(m);
    thinnest_ = 1e9;
    for (float t : th) if (std::isfinite(t)) thinnest_ = std::min(thinnest_, double(t));
    std::vector<float> v;
    v.reserve(m.tri.size() * 7);
    const V3 light = norm(V3{0.35, -0.55, 0.75});
    for (size_t t = 0; t + 2 < m.tri.size(); t += 3) {
      auto P = [&](int k) { const float* q = &m.pos[size_t(m.tri[t + k]) * 3]; return V3{q[0], q[1], q[2]}; };
      const V3 fn = norm(cross(P(1) - P(0), P(2) - P(0)));
      const float shade = float(0.62 + 0.38 * std::fabs(dot(fn, light)));  // a little form, so the map still reads as a shape
      for (int k = 0; k < 3; k++) {
        const QVector4D c = thickColour(th[m.tri[t + k]], thickMin_);
        const V3 p = P(k);
        v.insert(v.end(), {float(p.x), float(p.y), float(p.z), c.x() * shade, c.y() * shade, c.z() * shade, 1.f});
      }
    }
    Draw d;
    d.kind = 6;
    d.vertices = int(v.size() / 7);
    d.vbuf.reset(rhi_->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, quint32(std::max<size_t>(28, v.size() * 4))));
    d.vbuf->create();
    if (!v.empty()) u->uploadStaticBuffer(d.vbuf.get(), v.data());
    draws_.push_back(std::move(d));
  }
}

void Viewport::setThicknessMap(bool on, double minWall) {
  thickMap_ = on;
  thickMin_ = minWall;
  dirty_ = true;
  if (!thickLegend_) {
    thickLegend_ = new QLabel(this);
    thickLegend_->setObjectName("thickLegend");
    thickLegend_->setAttribute(Qt::WA_TransparentForMouseEvents);
  }
  auto sw = [](const char* c) { return QString("<span style='color:%1'>■</span>").arg(c); };
  thickLegend_->setText(QString("<b>Wall thickness</b><br>%1 under %2 mm<br>%3 %2–%4 mm<br>%5 %4–%6 mm<br>%7 over %6 mm")
                            .arg(sw("#eb291f")).arg(minWall, 0, 'f', 2).arg(sw("#f7851f")).arg(minWall * 1.25, 0, 'f', 2).arg(sw("#f5d633")).arg(minWall * 1.6, 0, 'f', 2).arg(sw("#42b85c")));
  thickLegend_->adjustSize();
  thickLegend_->move(12, height() - thickLegend_->height() - 12);
  thickLegend_->setVisible(on);
  update();
}

void Viewport::setViewKind(ViewKind k) {
  kind_ = k;
  parallel_ = k != ViewKind::Perspective;
  if (k == ViewKind::Top) { yaw_ = -90; pitch_ = 89.99f; }
  else if (k == ViewKind::Front) { yaw_ = -90; pitch_ = 0; }
  else if (k == ViewKind::Right) { yaw_ = 0; pitch_ = 0; }
  else { yaw_ = -60; pitch_ = 22; }
  update();
}

QVector3D Viewport::eye() const {
  float y = qDegreesToRadians(yaw_), p = qDegreesToRadians(pitch_);
  return target_ + QVector3D(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)) * dist_;
}
QMatrix4x4 Viewport::viewProj() const {
  QMatrix4x4 proj = rhi_ ? rhi_->clipSpaceCorrMatrix() : QMatrix4x4();
  QSize s = size();
  const float aspect = s.width() / float(std::max(1, s.height()));
  if (parallel_) {  // Top / Front / Right are true parallel (orthographic) views, like Rhino
    float h = dist_ * std::tan(qDegreesToRadians(fovY_ / 2));
    proj.ortho(-h * aspect, h * aspect, -h, h, -dist_ * 20.f, dist_ * 20.f);
  } else {
    proj.perspective(fovY_, aspect, dist_ * 0.01f, dist_ * 20.f);
  }
  QMatrix4x4 view;
  QVector3D up(0, 0, 1);
  if (std::fabs(pitch_) > 89.5f) up = QVector3D(-std::cos(qDegreesToRadians(yaw_)), -std::sin(qDegreesToRadians(yaw_)), 0);
  view.lookAt(eye(), target_, up);
  return proj * view;
}
void Viewport::rayAt(QPointF p, V3& o, V3& d) const {
  QSize s = size();
  QMatrix4x4 inv = viewProj().inverted();
  float x = float(2 * p.x() / s.width() - 1), y = float(1 - 2 * p.y() / s.height());
  if (rhi_ && !rhi_->isYUpInNDC()) y = -y;
  float z0 = rhi_ && rhi_->isClipDepthZeroToOne() ? 0.f : -1.f;
  QVector3D a = inv.map(QVector3D(x, y, z0)), b = inv.map(QVector3D(x, y, 1.f));
  if (parallel_) { QVector3D dir = (b - a).normalized(); a = a + dir * 0.0f; }
  o = {a.x(), a.y(), a.z()};
  d = norm(V3{b.x() - a.x(), b.y() - a.y(), b.z() - a.z()});
}
QPointF Viewport::project(const V3& p) const {
  QVector4D c = viewProj() * QVector4D(float(p.x), float(p.y), float(p.z), 1);
  if (std::fabs(c.w()) < 1e-9) return {-1e6, -1e6};
  float x = c.x() / c.w(), y = c.y() / c.w();
  if (rhi_ && !rhi_->isYUpInNDC()) y = -y;
  return {(x + 1) / 2 * width(), (1 - y) / 2 * height()};
}

void Viewport::render(QRhiCommandBuffer* cb) {
  updateLive();
  {  // the gizmo and the view's name follow the camera
    const QVector4D cam(yaw_, pitch_, dist_, parallel_ ? 1.f : 0.f);
    if (cam != lastCam_) { lastCam_ = cam; QMetaObject::invokeMethod(this, [this] { emit cameraChanged(); }, Qt::QueuedConnection); }
  }
  if (thickLegend_ && thickLegend_->isVisible()) thickLegend_->move(12, height() - thickLegend_->height() - 12);  // stays in the corner as the view resizes
  QRhiResourceUpdateBatch* u = rhi_->nextResourceUpdateBatch();
  if (dirty_ && doc_->resultPtr()) { rebuildDraws(u); dirty_ = false; uploadedOnce_ = true; }
  const QMatrix4x4 vp = viewProj();
  const QVector3D e = eye();
  const bool studio = shading_ == Shading::Studio;
  const QStringList selAll = doc_->selection();
  for (auto& d : draws_) {
    const bool isSel = !print_ && selAll.contains(d.nodeId);
    if (d.kind == 6) continue;  // thickness map: overlay uniforms (the view matrix) only
    if (d.kind == 2 || d.kind == 4 || d.kind == 5) {
      QVector4D c = isSel ? QVector4D(1.0f, 0.78f, 0.25f, 1) : (studio ? QVector4D(0, 0, 0, 0) : d.color);
      if (d.kind == 4 && !isSel) c = studio ? QVector4D(0.15f, 0.25f, 0.6f, 1) : QVector4D(0.35f + d.color.x() * 0.5f, 0.45f + d.color.y() * 0.45f, 0.75f + d.color.z() * 0.25f, 1);
      if (hoverIds_.contains(d.nodeId)) c = QVector4D(0.25f, 0.95f, 1.0f, 1);
      u->updateDynamicBuffer(d.ubuf.get(), 0, 64, vp.constData());
      u->updateDynamicBuffer(d.ubuf.get(), 64, 16, &c);
      continue;
    }
    float kind = d.kind == 3 ? 3.f : shading_ == Shading::Clay || (d.kind == 0 && shading_ == Shading::Ghosted) ? 2.f : float(d.kind);
    QVector4D cam(e, 1), col = d.color, params(kind, d.ior, d.disp, studio ? 1.f : 0.f);
    col.setW(hoverIds_.contains(d.nodeId) ? 2.f : isSel ? 1.f : 0.f);  // 2: pointed at in Dynamic Commands
    u->updateDynamicBuffer(d.ubuf.get(), 0, 64, vp.constData());
    u->updateDynamicBuffer(d.ubuf.get(), 64, 16, &cam);
    u->updateDynamicBuffer(d.ubuf.get(), 80, 16, &col);
    u->updateDynamicBuffer(d.ubuf.get(), 96, 16, &params);
  }
  for (auto& g : grid_) {
    u->updateDynamicBuffer(g.ubuf.get(), 0, 64, vp.constData());
    u->updateDynamicBuffer(g.ubuf.get(), 64, 16, &g.color);
  }
  // grid follows the active construction plane
  QMatrix4x4 gridVp = vp;
  const QString cp = cplane();
  if (cp == "front") gridVp.rotate(90, 1, 0, 0);
  else if (cp == "right") gridVp.rotate(90, 0, 1, 0);
  for (auto& g : grid_) u->updateDynamicBuffer(g.ubuf.get(), 0, 64, gridVp.constData());

  std::vector<float> ov;
  buildOverlay(ov);
  const size_t maxFloats = 7 * 60000;
  if (ov.size() > maxFloats) ov.resize(maxFloats - maxFloats % 14);
  if (!ov.empty()) u->updateDynamicBuffer(overlayBuf_.get(), 0, quint32(ov.size() * 4), ov.data());
  u->updateDynamicBuffer(overlayUbuf_.get(), 0, 64, vp.constData());

  const QColor bg = studio ? QColor(244, 244, 242) : print_ ? QColor(232, 232, 230) : QColor(46, 47, 52);  // graphite, a shade cooler than Blender's grey
  cb->beginPass(renderTarget(), bg, {1.0f, 0}, u);
  const QSize s = renderTarget()->pixelSize();
  cb->setViewport(QRhiViewport(0, 0, s.width(), s.height()));
  cb->setGraphicsPipeline(meshPipe_.get());
  for (auto& d : draws_) {
    if (d.kind == 2 || d.kind == 4 || d.kind == 5 || d.kind == 6 || !d.vertices || (d.kind == 1 && gemsAsWire())) continue;
    if (d.kind == 0 && (shading_ == Shading::Wireframe || shading_ == Shading::Ghosted)) continue;  // metal: edges only, or see-through below
    if (d.kind == 0 && thickMap_) continue;  // drawn coloured by thickness below
    cb->setShaderResources(d.srb.get());
    const QRhiCommandBuffer::VertexInput in[] = {{d.vbuf.get(), 0}, {d.inst.get(), 0}};
    cb->setVertexInput(0, 2, in);
    cb->draw(quint32(d.vertices), quint32(d.instances));
  }
  if (thickMap_)
    for (auto& d : draws_) {
      if (d.kind != 6 || !d.vertices) continue;
      cb->setGraphicsPipeline(thickPipe_.get());
      cb->setShaderResources(overlaySrb_.get());
      const QRhiCommandBuffer::VertexInput in(d.vbuf.get(), 0);
      cb->setVertexInput(0, 1, &in);
      cb->draw(quint32(d.vertices));
    }
  if (shading_ == Shading::Ghosted) {  // metal at a third of its strength, without hiding what is behind it
    cb->setGraphicsPipeline(ghostPipe_.get());
    cb->setBlendConstants(QColor::fromRgbF(0, 0, 0, 0.3f));
    for (auto& d : draws_) {
      if (d.kind != 0 || !d.vertices) continue;
      cb->setShaderResources(d.srb.get());
      const QRhiCommandBuffer::VertexInput in[] = {{d.vbuf.get(), 0}, {d.inst.get(), 0}};
      cb->setVertexInput(0, 2, in);
      cb->draw(quint32(d.vertices), quint32(d.instances));
    }
  }
  cb->setGraphicsPipeline(linePipe_.get());
  auto drawLines = [&](Draw& d) {
    if (!d.vertices) return;
    cb->setShaderResources(d.srb.get());
    const QRhiCommandBuffer::VertexInput in(d.vbuf.get(), 0);
    cb->setVertexInput(0, 1, &in);
    cb->draw(quint32(d.vertices));
  };
  if (!studio && gridOn_) for (auto& g : grid_) drawLines(g);
  for (auto& d : draws_) if ((d.kind == 2 && !print_) || d.kind == 5 || (d.kind == 4 && gemsAsWire())) drawLines(d);
  if (!ov.empty()) {
    cb->setGraphicsPipeline(overlayPipe_.get());
    cb->setShaderResources(overlaySrb_.get());
    const QRhiCommandBuffer::VertexInput in(overlayBuf_.get(), 0);
    cb->setVertexInput(0, 1, &in);
    cb->draw(quint32(ov.size() / 7));
  }
  cb->endPass();
}

// ---------------- overlay: drawing previews + gumball ----------------

bool Viewport::planePoint(QPointF p, V3& out, bool snapIt) const {
  V3 o, d;
  rayAt(p, o, d);
  Frame f = planeFrame(cplane().toStdString(), {0, 0, 0});
  double den = dot(d, f.z);
  if (std::fabs(den) < 1e-9) return false;
  double t = -dot(o, f.z) / den;
  if (t < 0) return false;
  V3 q = o + d * t;
  if (snapIt && snap_ > 0) {
    double u = std::round(dot(q, f.x) / snap_) * snap_, v = std::round(dot(q, f.y) / snap_) * snap_;
    q = f.x * u + f.y * v;
  }
  out = q;
  return true;
}

void Viewport::rebuildSnaps() {
  snaps_.clear();
  snapSegs_.clear();
  snapSegCurve_.clear();
  int curveNo = 0;
  const Result& r = doc_->result();
  snapFor_ = doc_->resultPtr();
  snaps_.push_back({{0, 0, 0}, Origin});  // the world centre: where rings, pendants and mirror lines start
  for (auto& p : r.parts) {
    if (p.role == Part::Gem) { for (auto& f : p.frames) snaps_.push_back({f.o, GemPt}); continue; }
    if (p.role != Part::Line || p.lines.size() < 6) continue;
    // one node's curve(s): ends = points used by a single segment; mid by length; centre/quads when closed
    std::map<std::tuple<long, long, long>, int> deg;
    auto key = [](V3 q) { return std::make_tuple(std::lround(q.x * 1e4), std::lround(q.y * 1e4), std::lround(q.z * 1e4)); };
    double total = 0;
    std::vector<std::pair<V3, V3>> segs;
    for (size_t i = 0; i + 5 < p.lines.size(); i += 6) {
      V3 a{p.lines[i], p.lines[i + 1], p.lines[i + 2]}, b{p.lines[i + 3], p.lines[i + 4], p.lines[i + 5]};
      if (len(b - a) < 1e-9) continue;
      segs.push_back({a, b});
      deg[key(a)]++; deg[key(b)]++;
      total += len(b - a);
    }
    if (segs.size() < 2) continue;
    bool closed = true;
    for (auto& s2 : segs) {
      if (deg[key(s2.first)] == 1) { snaps_.push_back({s2.first, End}); closed = false; }
      if (deg[key(s2.second)] == 1) { snaps_.push_back({s2.second, End}); closed = false; }
    }
    double acc = 0;
    for (auto& s2 : segs) {
      double l = len(s2.second - s2.first);
      if (acc + l >= total / 2) { snaps_.push_back({s2.first + (s2.second - s2.first) * ((total / 2 - acc) / l), Mid}); break; }
      acc += l;
    }
    if (closed) {
      V3 c{};
      for (auto& s2 : segs) c = c + s2.first * (1.0 / segs.size());
      snaps_.push_back({c, Cen});
      for (int ax = 0; ax < 3; ax++) {
        V3 lo = segs[0].first, hi = segs[0].first;
        auto comp = [ax](V3 v) { return ax == 0 ? v.x : ax == 1 ? v.y : v.z; };
        for (auto& s2 : segs) { if (comp(s2.first) < comp(lo)) lo = s2.first; if (comp(s2.first) > comp(hi)) hi = s2.first; }
        if (comp(hi) - comp(lo) > 1e-3) { snaps_.push_back({lo, Quad}); snaps_.push_back({hi, Quad}); }
      }
    }
    snapSegs_.insert(snapSegs_.end(), segs.begin(), segs.end());
    snapSegCurve_.insert(snapSegCurve_.end(), segs.size(), curveNo++);
  }
  // each segment's neighbour along its curve (the one starting where it ends): Tan looks at the turn between them
  snapNext_.assign(snapSegs_.size(), -1);
  {
    auto key = [](V3 q) { return std::make_tuple(std::lround(q.x * 1e4), std::lround(q.y * 1e4), std::lround(q.z * 1e4)); };
    std::map<std::pair<int, std::tuple<long, long, long>>, std::vector<int>> at;
    for (int i = 0; i < int(snapSegs_.size()); i++) {
      at[{snapSegCurve_[size_t(i)], key(snapSegs_[size_t(i)].first)}].push_back(i);
      at[{snapSegCurve_[size_t(i)], key(snapSegs_[size_t(i)].second)}].push_back(i);
    }
    for (int i = 0; i < int(snapSegs_.size()); i++)
      for (int j : at[{snapSegCurve_[size_t(i)], key(snapSegs_[size_t(i)].second)}])
        if (j != i) { snapNext_[size_t(i)] = j; break; }
  }
  // Int: where two curves cross (closest approach under 0.005 mm), found through a 1 mm grid of segment boxes
  std::map<std::tuple<int, int, int>, std::vector<int>> grid;
  for (int i = 0; i < int(snapSegs_.size()); i++) {
    auto [a, b] = snapSegs_[size_t(i)];
    for (int x = int(std::floor(std::min(a.x, b.x))); x <= int(std::floor(std::max(a.x, b.x))); x++)
      for (int y = int(std::floor(std::min(a.y, b.y))); y <= int(std::floor(std::max(a.y, b.y))); y++)
        for (int z = int(std::floor(std::min(a.z, b.z))); z <= int(std::floor(std::max(a.z, b.z))); z++) grid[{x, y, z}].push_back(i);
  }
  std::set<std::pair<int, int>> tried;
  for (auto& [cell, ids] : grid)
    for (size_t u = 0; u < ids.size(); u++)
      for (size_t v = u + 1; v < ids.size(); v++) {
        const int i = ids[u], j = ids[v];
        if (snapSegCurve_[size_t(i)] == snapSegCurve_[size_t(j)] || !tried.insert({std::min(i, j), std::max(i, j)}).second) continue;
        auto [a, b] = snapSegs_[size_t(i)];
        auto [c, d] = snapSegs_[size_t(j)];
        const V3 r = b - a, q = d - c, w = a - c;
        const double A = dot(r, r), B = dot(r, q), C = dot(q, q), D = dot(r, w), E = dot(q, w), den = A * C - B * B;
        if (den < 1e-12) continue;  // parallel
        const double s1 = (B * E - C * D) / den, t1 = (A * E - B * D) / den;
        if (s1 < 0 || s1 > 1 || t1 < 0 || t1 > 1) continue;
        const V3 p1 = a + r * s1, p2 = c + q * t1;
        if (len(p1 - p2) < 0.005) snaps_.push_back({(p1 + p2) * 0.5, Int});
      }
}

bool Viewport::snapPoint(QPointF m, V3& out, QString& label) {
  trackLines_.clear();
  bool ok = snapCore(m, out, label);
  if (ok && smartTrack_ && label != "Track") {  // remember it: SmartTrack lines run through the last few
    if (tracks_.empty() || len(tracks_.back() - out) > 1e-6) tracks_.push_back(out);
    if (tracks_.size() > 3) tracks_.erase(tracks_.begin());
  }
  if (ok && project_) {  // Project: onto the construction plane
    Frame pf = planeFrame(cplane().toStdString(), {0, 0, 0});
    out = out - pf.z * dot(out, pf.z);
  }
  return ok;
}

bool Viewport::snapCore(QPointF m, V3& out, QString& label) {
  if (!osnap_ && !smartTrack_) return false;
  if (snapFor_ != doc_->resultPtr()) rebuildSnaps();
  double best = 12;
  const SnapPt* hit = nullptr;
  for (auto& sp : snaps_) {
    if (!(osnap_ & sp.kind)) continue;
    QPointF q = project(sp.p);
    if (double d = std::hypot(q.x() - m.x(), q.y() - m.y()); d < best) { best = d; hit = &sp; }
  }
  if (hit) {
    out = hit->p;
    label = hit->kind == End ? "End" : hit->kind == Mid ? "Mid" : hit->kind == Cen ? "Centre" : hit->kind == Quad ? "Quad" : hit->kind == Int ? "Intersection"
          : hit->kind == Origin ? "Origin (0, 0, 0)" : "Gem centre";
    return true;
  }
  // Perp / Tan: relative to the last point placed (drawing a line or curve)
  if (!pts_.empty() && (osnap_ & (Perp | Tan))) {
    const V3 from = pts_.back();
    double bd = 12;
    bool found = false;
    for (size_t i = 0; i < snapSegs_.size(); i++) {
      auto [a, b] = snapSegs_[i];
      const V3 ab = b - a;
      const double L2 = dot(ab, ab);
      if (L2 < 1e-12) continue;
      if (osnap_ & Perp) {  // foot of the perpendicular from the last point
        const double t = dot(from - a, ab) / L2;
        if (t >= 0 && t <= 1) {
          const V3 f = a + ab * t;
          QPointF q = project(f);
          if (double d = std::hypot(q.x() - m.x(), q.y() - m.y()); d < bd && len(f - from) > 1e-6) { bd = d; out = f; label = "Perp"; found = true; }
        }
      }
      if ((osnap_ & Tan) && i < snapNext_.size() && snapNext_[i] >= 0) {  // where the line from the last point grazes the curve
        auto [c0, e0] = snapSegs_[size_t(snapNext_[i])];
        const bool flip = len(c0 - b) > len(e0 - b);  // stored the other way round: walk it from b
        const V3 c = flip ? e0 : c0, e = flip ? c0 : e0;
        const V3 n0 = cross(b - from, ab), n1 = cross(e - from, e - c);
        if (dot(n0, n1) < 0) {  // the side the curve turns past changes at this vertex: a tangent point
          QPointF q = project(b);
          if (double d = std::hypot(q.x() - m.x(), q.y() - m.y()); d < bd) { bd = d; out = b; label = "Tan"; found = true; }
        }
      }
    }
    if (found) return true;
  }
  if (osnap_ & Near) {
    double bd = 9;
    bool found = false;
    for (auto& sg : snapSegs_) {
      QPointF a = project(sg.first), b = project(sg.second), ab = b - a, am = m - a;
      double t = std::clamp(QPointF::dotProduct(am, ab) / std::max(1e-9, QPointF::dotProduct(ab, ab)), 0.0, 1.0);
      QPointF q = a + ab * t;
      if (double d = std::hypot(q.x() - m.x(), q.y() - m.y()); d < bd) { bd = d; out = sg.first + (sg.second - sg.first) * t; found = true; }
    }
    if (found) { label = "Near"; return true; }
  }
  // SmartTrack: line up with a recent snap point along the construction plane's axes (both: their crossing)
  if (smartTrack_ && !tracks_.empty()) {
    Frame pf = planeFrame(cplane().toStdString(), {0, 0, 0});
    V3 q;
    if (!planePoint(m, q, false)) return false;
    std::optional<V3> alongX, alongY;  // a track through a point, running along x (fixes y) or along y (fixes x)
    V3 srcX{}, srcY{};
    for (auto& t : tracks_) {
      const V3 onX = q + pf.y * (dot(t - q, pf.y)), onY = q + pf.x * (dot(t - q, pf.x));  // the cursor moved onto each track
      const QPointF sx = project(onX), sy = project(onY);
      if (std::hypot(sx.x() - m.x(), sx.y() - m.y()) < 7) alongX = onX, srcX = t;
      if (std::hypot(sy.x() - m.x(), sy.y() - m.y()) < 7) alongY = onY, srcY = t;
    }
    if (alongX && alongY) { out = pf.x * dot(srcY, pf.x) + pf.y * dot(srcX, pf.y) + pf.z * dot(q, pf.z); trackLines_ = {{srcX, out}, {srcY, out}}; label = "Track"; return true; }
    if (alongX) { out = *alongX; trackLines_ = {{srcX, out}}; label = "Track"; return true; }
    if (alongY) { out = *alongY; trackLines_ = {{srcY, out}}; label = "Track"; return true; }
  }
  return false;
}

bool Viewport::selectionBounds(V3& lo, V3& hi) const {
  const QStringList sel = doc_->selection();
  if (sel.isEmpty()) return false;
  // exact (every vertex), cached per result and selection: this runs on every frame
  if (boundsFor_ == doc_->resultPtr() && boundsSel_ == sel) { lo = boundsLo_; hi = boundsHi_; return boundsOk_; }
  boundsFor_ = doc_->resultPtr();
  boundsSel_ = sel;
  lo = {1e18, 1e18, 1e18};
  hi = {-1e18, -1e18, -1e18};
  bool any = false;
  auto grow = [&](V3 p) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; any = true; };
  for (auto& p : doc_->result().parts) {
    if (!sel.contains(QString::fromStdString(p.nodeId))) continue;
    if (p.role == Part::Line) for (size_t i = 0; i < p.lines.size(); i += 3) grow({p.lines[i], p.lines[i + 1], p.lines[i + 2]});
    else for (auto& f : p.role == Part::Gem ? p.frames : std::vector<Frame>{Frame{}}) for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) grow(f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}));
  }
  boundsLo_ = lo;
  boundsHi_ = hi;
  boundsOk_ = any;
  return any;
}

void Viewport::buildOverlay(std::vector<float>& v) {
  auto seg = [&](V3 a, V3 b, QVector4D c) {
    v.insert(v.end(), {float(a.x), float(a.y), float(a.z), c.x(), c.y(), c.z(), c.w(), float(b.x), float(b.y), float(b.z), c.x(), c.y(), c.z(), c.w()});
  };
  auto loop = [&](V3 c, V3 ax, V3 ay, double rx, double ry, QVector4D col, int n = 72) {
    for (int i = 0; i < n; i++) {
      double a0 = 2 * PI * i / n, a1 = 2 * PI * (i + 1) / n;
      seg(c + ax * (rx * std::cos(a0)) + ay * (ry * std::sin(a0)), c + ax * (rx * std::cos(a1)) + ay * (ry * std::sin(a1)), col);
    }
  };
  const QVector4D white(1, 1, 1, 0.95f), accent(1.0f, 0.78f, 0.25f, 1), cross(0.6f, 0.85f, 1, 0.9f);
  const Frame pf = planeFrame(cplane().toStdString(), {0, 0, 0});
  const float k = dist_ * 0.012f;

  if (tool_ != Tool::Select && tool_ != Tool::Pick && tool_ != Tool::PlaceGems && hoverOk_) {
    // cursor cross on the plane + preview of what the click will make
    seg(hover_ - pf.x * k, hover_ + pf.x * k, cross);
    seg(hover_ - pf.y * k, hover_ + pf.y * k, cross);
    std::vector<V3> p = pts_;
    p.push_back(hover_);
    auto local = [&](V3 q) { return V2{dot(q, pf.x), dot(q, pf.y)}; };
    if ((tool_ == Tool::Curve || tool_ == Tool::Polyline || tool_ == Tool::Line) && p.size() >= 2)
      for (size_t i = 0; i + 1 < p.size(); i++) seg(p[i], p[i + 1], accent);
    if (tool_ == Tool::Circle && pts_.size() == 1) { double r = len(hover_ - pts_[0]); loop(pts_[0], pf.x, pf.y, r, r, accent); seg(pts_[0], hover_, white); }
    if (tool_ == Tool::Ellipse && pts_.size() == 1) { V2 a = local(pts_[0]), b = local(hover_); loop(pts_[0], pf.x, pf.y, std::fabs(b.x - a.x), std::fabs(b.y - a.y), accent); }
    if (tool_ == Tool::Rectangle && pts_.size() == 1) {
      V2 a = local(pts_[0]), b = local(hover_);
      V3 c00 = pf.x * a.x + pf.y * a.y, c10 = pf.x * b.x + pf.y * a.y, c11 = pf.x * b.x + pf.y * b.y, c01 = pf.x * a.x + pf.y * b.y;
      seg(c00, c10, accent); seg(c10, c11, accent); seg(c11, c01, accent); seg(c01, c00, accent);
    }
    if (tool_ == Tool::Polygon && pts_.size() == 1) {
      V2 c = local(pts_[0]), q = local(hover_);
      double r = std::hypot(q.x - c.x, q.y - c.y), a0 = std::atan2(q.y - c.y, q.x - c.x);
      for (int i = 0; i < 6; i++) {
        double t0 = a0 + 2 * PI * i / 6, t1 = a0 + 2 * PI * (i + 1) / 6;
        seg(pts_[0] + pf.x * (r * std::cos(t0)) + pf.y * (r * std::sin(t0)), pts_[0] + pf.x * (r * std::cos(t1)) + pf.y * (r * std::sin(t1)), accent);
      }
    }
    if (tool_ == Tool::Arc && !pts_.empty()) {
      V2 c = local(pts_[0]), a = local(pts_.size() > 1 ? pts_[1] : hover_), b = local(hover_);
      double r = std::hypot(a.x - c.x, a.y - c.y), t0 = std::atan2(a.y - c.y, a.x - c.x), t1 = std::atan2(b.y - c.y, b.x - c.x);
      if (pts_.size() == 1) seg(pts_[0], hover_, white);
      else {
        if (t1 < t0) t1 += 2 * PI;
        for (int i = 0; i < 48; i++) {
          double s0 = t0 + (t1 - t0) * i / 48, s1 = t0 + (t1 - t0) * (i + 1) / 48;
          seg(pts_[0] + pf.x * (r * std::cos(s0)) + pf.y * (r * std::sin(s0)), pts_[0] + pf.x * (r * std::cos(s1)) + pf.y * (r * std::sin(s1)), accent);
        }
      }
    }
    for (auto& q : pts_) { seg(q - pf.x * (k * 0.6), q + pf.x * (k * 0.6), white); seg(q - pf.y * (k * 0.6), q + pf.y * (k * 0.6), white); }
  }
  if (snapped_ && hoverOk_ && tool_ != Tool::Select) {  // object snap marker
    double b = k * 0.9;
    QVector4D sc(1.0f, 0.9f, 0.2f, 1);
    seg(hover_ + pf.x * b + pf.y * b, hover_ - pf.x * b + pf.y * b, sc); seg(hover_ - pf.x * b + pf.y * b, hover_ - pf.x * b - pf.y * b, sc);
    seg(hover_ - pf.x * b - pf.y * b, hover_ + pf.x * b - pf.y * b, sc); seg(hover_ + pf.x * b - pf.y * b, hover_ + pf.x * b + pf.y * b, sc);
  }
  if (hasMeasure_ && (tool_ == Tool::Measure || tool_ == Tool::Thickness)) {
    QVector4D mc(0.3f, 0.95f, 0.7f, 1);
    seg(measureA_, measureB_, mc);
    seg(measureA_ - pf.x * k, measureA_ + pf.x * k, mc); seg(measureB_ - pf.x * k, measureB_ + pf.x * k, mc);
  }
  if (tool_ == Tool::Measure && pts_.size() == 1 && hoverOk_) seg(pts_[0], hover_, QVector4D(0.3f, 0.95f, 0.7f, 0.8f));
  if ((tool_ == Tool::DimLinear || tool_ == Tool::DimAngle) && hoverOk_ && !pts_.empty()) {
    const QVector4D dc(1.0f, 0.86f, 0.35f, 0.8f);
    for (size_t i = 0; i + 1 < pts_.size(); i++) seg(pts_[i], pts_[i + 1], dc);
    seg(pts_.back(), hover_, dc);
  }
  if (tool_ == Tool::Angle) {  // the two arms: picked so far, then to the mouse; the last measured angle stays drawn
    const QVector4D ac(0.3f, 0.95f, 0.7f, 0.9f);
    const auto& P = pts_.empty() ? anglePts_ : pts_;
    for (size_t i = 0; i + 1 < P.size(); i++) seg(P[i], P[i + 1], ac);
    if (!pts_.empty() && hoverOk_) seg(pts_.back(), hover_, QVector4D(0.3f, 0.95f, 0.7f, 0.6f));
  }
  if ((tool_ == Tool::PlaceProngs || tool_ == Tool::Thickness) && hoverOk_) {
    V3 x = norm(std::fabs(hoverN_.z) < 0.95 ? facet::cross({0, 0, 1}, hoverN_) : facet::cross({0, 1, 0}, hoverN_)), y = facet::cross(hoverN_, x);
    loop(hover_ + hoverN_ * 0.02, x, y, tool_ == Tool::Thickness ? k * 0.6 : 0.35, tool_ == Tool::Thickness ? k * 0.6 : 0.35, accent, 32);
    seg(hover_, hover_ + hoverN_ * (k * 2), accent);
  }
  if (tool_ == Tool::PlaceGems && hoverOk_) {  // ghost girdle where the stone will land
    V3 x = norm(std::fabs(hoverN_.z) < 0.95 ? facet::cross({0, 0, 1}, hoverN_) : facet::cross({0, 1, 0}, hoverN_)), y = facet::cross(hoverN_, x);
    loop(hover_ + hoverN_ * 0.02, x, y, placeR_, placeR_, accent, 48);
    seg(hover_, hover_ + hoverN_ * (placeR_ * 1.5), accent);
  }
  for (auto& [a, b] : trackLines_)  // SmartTrack alignment, dotted
    for (int i = 0; i < 24; i += 2) seg(a + (b - a) * (i / 24.0), a + (b - a) * ((i + 1) / 24.0), QVector4D(0.4f, 0.85f, 1.0f, 0.8f));
  // MatrixGold Gem Guides: a ring at half the minimum gap around each girdle; overlapping rings (too close) turn red
  if (gemGuides_) {
    struct G { V3 c, x, y, z; double r; };
    std::vector<G> gs;
    for (auto& p : doc_->result().parts) {
      if (p.role != Part::Gem) continue;
      double r = 0;
      for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) r = std::max<double>(r, std::hypot(p.mesh.pos[i], p.mesh.pos[i + 1]));
      for (auto& f : p.frames) { if (gs.size() >= 600) break; gs.push_back({f.o, f.x, f.y, f.z, r + guideGap_ / 2}); }
    }
    std::vector<char> close(gs.size(), 0);
    for (size_t i = 0; i < gs.size(); i++)
      for (size_t j = i + 1; j < gs.size(); j++)
        if (len(gs[i].c - gs[j].c) < gs[i].r + gs[j].r - 1e-4) close[i] = close[j] = 1;
    guideClashes_ = int(std::count(close.begin(), close.end(), 1));
    for (size_t i = 0; i < gs.size(); i++)
      loop(gs[i].c, gs[i].x, gs[i].y, gs[i].r, gs[i].r, close[i] ? QVector4D(1.0f, 0.35f, 0.3f, 0.95f) : QVector4D(0.35f, 0.95f, 0.6f, 0.75f), 40);
  }
  // MatrixGold 4.0 3D gem labels: each stone's size on it, one colour per size
  {
    int used = 0;
    if (gemLabels_) {
      static const QStringList palette{"#ffd25a", "#6fd3ff", "#ff8fb1", "#9be37a", "#c7a6ff", "#ffa25a", "#5affd2", "#f5f5f5"};
      std::map<QString, int> colourOf;
      const QVector3D e3 = eye();
      for (auto& p : doc_->result().parts) {
        if (p.role != Part::Gem || p.frames.empty()) continue;
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) { x0 = std::min<double>(x0, p.mesh.pos[i]); x1 = std::max<double>(x1, p.mesh.pos[i]); y0 = std::min<double>(y0, p.mesh.pos[i + 1]); y1 = std::max<double>(y1, p.mesh.pos[i + 1]); }
        const double L = y1 - y0, W = x1 - x0;
        const QString text = std::fabs(L - W) < 0.02 ? QString::number(L, 'f', 2) : QString("%1×%2").arg(L, 0, 'f', 2).arg(W, 0, 'f', 2);
        if (!colourOf.count(text)) colourOf[text] = int(colourOf.size()) % int(palette.size());
        for (auto& f : p.frames) {
          if (used >= 400) break;  // a label per stone; past 400 the view is all labels anyway
          const V3 at = f.o + f.z * 0.3;
          const QVector3D d = QVector3D(float(at.x), float(at.y), float(at.z)) - e3;
          if (QVector3D::dotProduct(d, QVector3D(float(f.z.x), float(f.z.y), float(f.z.z))) > 0.2f * d.length()) continue;  // facing away
          if (used >= int(gemLabelPool_.size())) {
            auto* l = new QLabel(this);
            l->setObjectName("gemLabel");
            l->setAttribute(Qt::WA_TransparentForMouseEvents);
            gemLabelPool_.push_back(l);
          }
          QLabel* l = gemLabelPool_[size_t(used++)];
          const QString style = "color:" + palette[colourOf[text]];
          if (l->text() != text || l->styleSheet() != style) { l->setText(text); l->setStyleSheet(style); l->adjustSize(); }
          const QPointF sp = project(at);
          const QPoint pos(int(sp.x()) - l->width() / 2, int(sp.y()) - l->height() / 2);
          if (l->pos() != pos) l->move(pos);
          if (!l->isVisible()) l->show();
        }
      }
    }
    for (size_t i = size_t(used); i < gemLabelPool_.size(); i++) if (gemLabelPool_[i]->isVisible()) gemLabelPool_[i]->hide();
  }
  // dimension values and text notes (Dimension tab), always readable, facing the screen
  {
    size_t used = 0;
    for (auto& lb : doc_->result().labels) {
      if (used >= 300) break;
      if (used >= dimLabelPool_.size()) {
        auto* l = new QLabel(this);
        l->setObjectName("dimLabel");
        l->setAttribute(Qt::WA_TransparentForMouseEvents);
        dimLabelPool_.push_back(l);
      }
      QLabel* l = dimLabelPool_[used++];
      const QString t = QString::fromStdString(lb.text);
      const bool sel = doc_->selection().contains(QString::fromStdString(lb.nodeId));
      if (l->text() != t || l->property("sel").toBool() != sel) { l->setText(t); l->setProperty("sel", sel); l->setStyleSheet(sel ? "color:#ffd84a" : ""); l->adjustSize(); }
      const QPointF sp = project(lb.at);
      const QPoint pos(int(sp.x()) - l->width() / 2, int(sp.y()) - l->height() / 2);
      if (l->pos() != pos) l->move(pos);
      if (!l->isVisible()) l->show();
    }
    for (size_t i = used; i < dimLabelPool_.size(); i++) if (dimLabelPool_[i]->isVisible()) dimLabelPool_[i]->hide();
  }
  // MatrixGold 3.11: the selection's bounding box with its sizes, live while it is moved or edited
  {
    V3 lo, hi;
    const bool show = showBox_ && tool_ == Tool::Select && selectionBounds(lo, hi);
    if (show) {
      const QVector4D bc(0.95f, 0.78f, 0.3f, 0.55f);
      const V3 c[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
      static const int e[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
      for (auto& k : e) {  // dashed, so it never reads as geometry
        const V3 a = c[k[0]], b = c[k[1]];
        for (int i = 0; i < 12; i += 2) seg(a + (b - a) * (i / 12.0), a + (b - a) * ((i + 1) / 12.0), bc);
      }
      const V3 mids[3] = {(c[0] + c[1]) * 0.5, (c[1] + c[2]) * 0.5, (c[1] + c[5]) * 0.5};
      const double dims[3] = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
      for (int i = 0; i < 3; i++) {
        if (!boxLabels_[i]) {
          boxLabels_[i] = new QLabel(this);
          boxLabels_[i]->setObjectName("boxDim");
          boxLabels_[i]->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        const QString t = QString("%1 %2 mm").arg(QString("XYZ")[i]).arg(dims[i], 0, 'f', 2);
        if (boxLabels_[i]->text() != t) { boxLabels_[i]->setText(t); boxLabels_[i]->adjustSize(); }
        const QPointF sp = project(mids[i]);
        const QPoint at(int(sp.x()) - boxLabels_[i]->width() / 2, int(sp.y()) + 4);
        // only on change: moving a child repaints the view, and this runs on every frame
        if (boxLabels_[i]->pos() != at) boxLabels_[i]->move(at);
        if (!boxLabels_[i]->isVisible()) boxLabels_[i]->show();
      }
    } else
      for (auto* l : boxLabels_) if (l && l->isVisible()) l->hide();
  }
  // control points of the selected drawn curve: drag to reshape, ⌥-click the curve to add one, Delete to remove the one under the mouse
  {
    QString id; std::vector<V3> pts; Frame f; double sc; bool closed;
    if (const_cast<Viewport*>(this)->editablePoints(id, pts, f, sc, closed)) {
      QVector3D e3 = eye();
      if (!cpGems_) for (size_t i = 0; i + 1 < pts.size() + (closed ? 1 : 0); i++) seg(pts[i], pts[(i + 1) % pts.size()], QVector4D(0.55f, 0.6f, 0.7f, 0.6f));  // control polygon
      for (int i = 0; i < int(pts.size()); i++) {
        V3 c = pts[size_t(i)];
        V3 toEye = norm(V3{e3.x() - c.x, e3.y() - c.y, e3.z() - c.z});
        V3 a = norm(facet::cross(toEye, std::fabs(toEye.z) < 0.9 ? V3{0, 0, 1} : V3{1, 0, 0})), b = facet::cross(toEye, a);
        const double r = dist_ * (i == cpHot_ || i == cpDrag_ ? 0.009 : 0.006);
        const QVector4D col = i == cpHot_ || i == cpDrag_ ? accent : QVector4D(1, 1, 1, 1);
        seg(c + a * r + b * r, c - a * r + b * r, col); seg(c - a * r + b * r, c - a * r - b * r, col);
        seg(c - a * r - b * r, c + a * r - b * r, col); seg(c + a * r - b * r, c + a * r + b * r, col);
      }
    }
  }
  // Viewport Control Handles (open Dynamic Command): cyan grips with a direction arrow, gold when hot
  if (auto it = doc_->result().handles.find(doc_->editing().toStdString()); tool_ == Tool::Select && !doc_->editing().isEmpty() && it != doc_->result().handles.end()) {
    const double L = dist_ * 0.03;
    for (int i = 0; i < int(it->second.size()); i++) {
      const auto& h = i == vpDrag_ ? vpGrab_ : it->second[i];
      V3 at = i == vpDrag_ ? h.at : h.at, d = h.dir;
      V3 p1 = norm(facet::cross(d, std::fabs(d.z) < 0.9 ? V3{0, 0, 1} : V3{1, 0, 0})), p2 = facet::cross(d, p1);
      QVector4D c = (i == vpHot_ || i == vpDrag_) ? accent : QVector4D(0.3f, 0.9f, 1.0f, 1);
      if (i == vpDrag_) at = it->second[i].at;  // follow the rebuilt geometry while dragging
      // a round grip that always faces you, and an arrow along the drag direction with a filled-looking head
      const QVector3D e3 = eye();
      V3 toEye = parallel_ ? V3{(e3 - target_).x(), (e3 - target_).y(), (e3 - target_).z()} : V3{e3.x() - at.x, e3.y() - at.y, e3.z() - at.z};
      toEye = norm(toEye);
      const V3 fx = norm(facet::cross(std::fabs(toEye.z) < 0.95 ? V3{0, 0, 1} : V3{0, 1, 0}, toEye)), fy = facet::cross(toEye, fx);
      for (double r : {L * 0.55, L * 0.4, L * 0.25, L * 0.1}) loop(at, fx, fy, r, r, c, 20);
      V3 side = facet::cross(d, toEye);
      side = len(side) < 1e-6 ? p1 : norm(side);
      (void)p2;
      const V3 tip = at + d * (L * 2.4), base = at + d * (L * 1.85);
      seg(at + d * (L * 0.6), base, c);
      for (double w = 0; w <= L * 0.22; w += L * 0.02) { seg(base + side * w, tip, c); seg(base - side * w, tip, c); }
    }
  }
  // production check findings: a ring facing the camera and a cross, so they read from any side
  if (!markFail_.empty() || !markWarn_.empty()) {
    const QVector3D e = eye();
    for (int pass = 0; pass < 2; pass++) {
      const QVector4D c = pass ? QVector4D(1.0f, 0.3f, 0.25f, 1) : QVector4D(1.0f, 0.75f, 0.2f, 0.95f);  // fails drawn last, on top
      for (const V3& at : pass ? markFail_ : markWarn_) {
        V3 toEye = norm(V3{e.x() - at.x, e.y() - at.y, e.z() - at.z});
        if (parallel_) { const QVector3D f = (e - target_).normalized(); toEye = {f.x(), f.y(), f.z()}; }
        V3 x = norm(facet::cross(std::fabs(toEye.z) < 0.95 ? V3{0, 0, 1} : V3{0, 1, 0}, toEye)), y = facet::cross(toEye, x);
        const double r = k * 1.2;
        loop(at, x, y, r, r, c, 24);
        seg(at - x * (r * 0.5), at + x * (r * 0.5), c);
        seg(at - y * (r * 0.5), at + y * (r * 0.5), c);
      }
    }
  }
  // gumball
  V3 lo, hi;
  if (tool_ == Tool::Select && gumball_ && selectionBounds(lo, hi)) {
    V3 c = drag_ == Handle::None ? (lo + hi) * 0.5 : pivot_;
    gizmoLen_ = dist_ * 0.1f;
    const double L = gizmoLen_;
    const V3 ax[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const QVector4D col[3] = {{0.95f, 0.3f, 0.3f, 1}, {0.4f, 0.85f, 0.35f, 1}, {0.35f, 0.55f, 1.0f, 1}};
    const Handle th[3] = {Handle::TX, Handle::TY, Handle::TZ}, rh[3] = {Handle::RX, Handle::RY, Handle::RZ};
    for (int i = 0; i < 3; i++) {
      QVector4D ct = (hot_ == th[i] || drag_ == th[i]) ? accent : col[i], cr = (hot_ == rh[i] || drag_ == rh[i]) ? accent : col[i] * QVector4D(1, 1, 1, 0.7f);
      V3 tip = c + ax[i] * L;
      seg(c, tip, ct);
      V3 o1 = ax[(i + 1) % 3], o2 = ax[(i + 2) % 3];
      seg(tip, tip - ax[i] * (L * 0.18) + o1 * (L * 0.07), ct);  // arrow head
      seg(tip, tip - ax[i] * (L * 0.18) - o1 * (L * 0.07), ct);
      seg(tip, tip - ax[i] * (L * 0.18) + o2 * (L * 0.07), ct);
      seg(tip, tip - ax[i] * (L * 0.18) - o2 * (L * 0.07), ct);
      loop(c, o1, o2, L * 0.72, L * 0.72, cr, 64);  // rotation ring
      V3 sq = c + ax[i] * (L * 1.18);  // scale box
      QVector4D cs = (hot_ == Handle::S || drag_ == Handle::S) ? accent : white;
      double b = L * 0.05;
      seg(sq + o1 * b + o2 * b, sq - o1 * b + o2 * b, cs); seg(sq - o1 * b + o2 * b, sq - o1 * b - o2 * b, cs);
      seg(sq - o1 * b - o2 * b, sq + o1 * b - o2 * b, cs); seg(sq + o1 * b - o2 * b, sq + o1 * b + o2 * b, cs);
    }
  }
}

// ---------------- Blender modal transform ----------------
bool Viewport::startModal(char kind) {
  if (modal_ || tool_ != Tool::Select || doc_->selected().isEmpty()) return false;
  V3 lo, hi;
  if (!selectionBounds(lo, hi)) return false;
  if (!captureXforms()) return false;
  pivot_ = (lo + hi) * 0.5;
  modal_ = kind;
  modalAxis_ = -1;
  typed_.clear();
  modalStart_ = mapFromGlobal(QCursor::pos());
  setFocus();
  modalUpdate(true);
  return true;
}
void Viewport::modalUpdate(bool live) {
  const V3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  const char* an[3] = {"X", "Y", "Z"};
  Frame f = xf0_;
  double s = s0_;
  bool ok = false;
  const double typed = typed_.toDouble(&ok);
  const QPointF m = mapFromGlobal(QCursor::pos()), total = m - modalStart_;
  QString info;
  if (modal_ == 'G') {
    V3 mv{0, 0, 0};
    if (modalAxis_ >= 0) {
      V3 a = axes[modalAxis_];
      QPointF dir = project(pivot_ + a * 10.0) - project(pivot_);
      double ppm = std::hypot(dir.x(), dir.y()) / 10.0;
      double mm = ok ? typed : ppm > 1e-6 ? QPointF::dotProduct(total, dir / (ppm * 10.0)) / ppm : 0;
      if (!ok && snap_ > 0) mm = std::round(mm / snap_) * snap_;
      mv = a * mm;
      info = QString("Move  %1 %2 mm").arg(an[modalAxis_]).arg(mm, 0, 'f', 3);
    } else {  // free: in the view plane
      float y = qDegreesToRadians(yaw_), p = qDegreesToRadians(pitch_);
      QVector3D right(-std::sin(y), std::cos(y), 0);
      QVector3D up = QVector3D::crossProduct(QVector3D(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)), right);
      QPointF dr = project(pivot_ + V3{right.x(), right.y(), right.z()} * 10.0) - project(pivot_);
      double ppm = std::max(1e-6, std::hypot(dr.x(), dr.y()) / 10.0);
      QVector3D w = (right * float(total.x()) - up * float(total.y())) / float(ppm);
      mv = {w.x(), w.y(), w.z()};
      if (snap_ > 0) mv = {std::round(mv.x / snap_) * snap_, std::round(mv.y / snap_) * snap_, std::round(mv.z / snap_) * snap_};
      info = QString("Move  Δ %1, %2, %3 mm").arg(mv.x, 0, 'f', 2).arg(mv.y, 0, 'f', 2).arg(mv.z, 0, 'f', 2);
    }
    f.o = xf0_.o + mv;
  } else if (modal_ == 'R') {
    V3 toEye{eye().x() - pivot_.x, eye().y() - pivot_.y, eye().z() - pivot_.z};
    V3 a = modalAxis_ >= 0 ? axes[modalAxis_] : norm(toEye);
    QPointF c = project(pivot_);
    double ang;
    if (ok) ang = typed * DEG;
    else {
      double a0 = std::atan2(modalStart_.y() - c.y(), modalStart_.x() - c.x()), a1 = std::atan2(m.y() - c.y(), m.x() - c.x());
      ang = (a0 - a1) * (dot(a, toEye) > 0 ? 1 : -1);
      ang = std::round(ang / (5 * DEG)) * (5 * DEG);
    }
    f.x = rotateAbout(xf0_.x, a, ang); f.y = rotateAbout(xf0_.y, a, ang); f.z = rotateAbout(xf0_.z, a, ang);
    f.o = rotateAbout(xf0_.o - pivot_, a, ang) + pivot_;
    info = QString("Rotate  %1 %2°").arg(modalAxis_ >= 0 ? an[modalAxis_] : "view").arg(ang / DEG, 0, 'f', 1);
  } else {
    QPointF c = project(pivot_);
    double d0 = std::max(4.0, std::hypot(modalStart_.x() - c.x(), modalStart_.y() - c.y()));
    double k = ok ? typed : std::round(std::hypot(m.x() - c.x(), m.y() - c.y()) / d0 * 100) / 100;
    k = std::max(0.01, k);
    s = s0_ * k;
    f.o = pivot_ + (xf0_.o - pivot_) * k;
    info = QString("Scale  × %1").arg(k, 0, 'f', 3);
  }
  if (!typed_.isEmpty()) info += "   [" + typed_ + "]";
  emit modalInfo(info + "   ·   X/Y/Z axis · type a value · Enter/click OK · Esc cancel");
  emitXforms(f, s, live);
  update();
}
void Viewport::modalEnd(bool apply) {
  if (!modal_) return;
  if (apply) modalUpdate(false);
  else for (auto& [id, f0, s0] : xf0s_) emit xformEdited(id, xformString(f0), s0, false);
  modal_ = 0;
  emit modalInfo({});
  update();
}

int Viewport::ctrlHandleAt(QPointF p) const {
  if (tool_ != Tool::Select) return -1;
  auto it = doc_->result().handles.find(doc_->editing().toStdString());
  if (doc_->editing().isEmpty() || it == doc_->result().handles.end()) return -1;
  int best = -1;
  double bd = 11;
  for (int i = 0; i < int(it->second.size()); i++) {
    QPointF s = project(it->second[i].at);
    if (double d = std::hypot(p.x() - s.x(), p.y() - s.y()); d < bd) { bd = d; best = i; }
  }
  return best;
}

Viewport::Handle Viewport::handleAt(QPointF p) const {
  V3 lo, hi;
  if (tool_ != Tool::Select || !gumball_ || !selectionBounds(lo, hi)) return Handle::None;
  V3 c = (lo + hi) * 0.5;
  const double L = dist_ * 0.1;
  auto segDist = [&](QPointF a, QPointF b) {
    QPointF ab = b - a, ap = p - a;
    double t = std::clamp(QPointF::dotProduct(ap, ab) / std::max(1e-9, QPointF::dotProduct(ab, ab)), 0.0, 1.0);
    QPointF q = a + ab * t;
    return std::hypot(p.x() - q.x(), p.y() - q.y());
  };
  const V3 ax[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  const Handle th[3] = {Handle::TX, Handle::TY, Handle::TZ}, rh[3] = {Handle::RX, Handle::RY, Handle::RZ};
  Handle best = Handle::None;
  double bd = 9;
  for (int i = 0; i < 3; i++) {
    QPointF s = project(c + ax[i] * (L * 1.18));
    if (double d = std::hypot(p.x() - s.x(), p.y() - s.y()); d < bd) { bd = d; best = Handle::S; }
  }
  for (int i = 0; i < 3; i++) if (double d = segDist(project(c + ax[i] * (L * 0.15)), project(c + ax[i] * L)); d < bd) { bd = d; best = th[i]; }
  for (int i = 0; i < 3; i++) {
    V3 o1 = ax[(i + 1) % 3], o2 = ax[(i + 2) % 3];
    for (int k = 0; k < 64; k++) {
      double a0 = 2 * PI * k / 64, a1 = 2 * PI * (k + 1) / 64;
      QPointF A = project(c + o1 * (L * 0.72 * std::cos(a0)) + o2 * (L * 0.72 * std::sin(a0))), B = project(c + o1 * (L * 0.72 * std::cos(a1)) + o2 * (L * 0.72 * std::sin(a1)));
      if (double d = segDist(A, B); d < bd * 0.8) { bd = d / 0.8; best = rh[i]; }
    }
  }
  return best;
}

// ---------------- camera + picking ----------------

void Viewport::focusOn(const V3& p, float distance) {
  target_ = QVector3D(float(p.x), float(p.y), float(p.z));
  dist_ = std::max(2.0f, distance);
  update();
}

void Viewport::frameAll() {
  QVector3D lo(1e9, 1e9, 1e9), hi(-1e9, -1e9, -1e9);
  auto growP = [&](V3 q) {
    lo = QVector3D(std::min(lo.x(), float(q.x)), std::min(lo.y(), float(q.y)), std::min(lo.z(), float(q.z)));
    hi = QVector3D(std::max(hi.x(), float(q.x)), std::max(hi.y(), float(q.y)), std::max(hi.z(), float(q.z)));
  };
  for (auto& p : doc_->result().parts) {
    if (p.role == Part::Line) { for (size_t i = 0; i < p.lines.size(); i += 3) growP({p.lines[i], p.lines[i + 1], p.lines[i + 2]}); continue; }
    for (auto& f : p.role == Part::Gem ? p.frames : std::vector<Frame>{Frame{}})
      for (size_t i = 0; i < p.mesh.pos.size(); i += 3) growP(f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}));
  }
  if (lo.x() > hi.x()) { target_ = {0, 0, 0}; dist_ = 70; update(); return; }
  target_ = (lo + hi) * 0.5f;
  float r = std::max(2.f, (hi - lo).length() * 0.5f);
  dist_ = r / std::sin(qDegreesToRadians(15.f)) * 1.1f;
  update();
}
QString Viewport::graphics(bool* software) const {
  if (!rhi_) { if (software) *software = false; return "not started"; }
  const QRhiDriverInfo info = rhi_->driverInfo();
  const QString device = QString::fromUtf8(info.deviceName), d = device.toLower();
  if (software)
    *software = info.deviceType == QRhiDriverInfo::CpuDevice || d.contains("llvmpipe") || d.contains("swiftshader") || d.contains("basic render") ||
                d.contains("warp") || d.contains("paravirtual") || d.contains("software");
  return QString::fromLatin1(rhi_->backendName()) + " · " + device;
}

void Viewport::panBy(QPointF d) {
  const float k = dist_ * 0.0018f, y = qDegreesToRadians(yaw_), p = qDegreesToRadians(pitch_);
  const QVector3D right(-std::sin(y), std::cos(y), 0);
  const QVector3D up = QVector3D::crossProduct(QVector3D(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)), right);
  target_ += (-right * float(d.x()) + up * float(d.y())) * k;
  update();
}

void Viewport::viewFrom(QVector3D d) {
  d.normalize();
  parallel_ = false;
  kind_ = ViewKind::Perspective;
  yaw_ = qRadiansToDegrees(std::atan2(d.y(), d.x()));
  pitch_ = qRadiansToDegrees(std::asin(std::clamp(d.z(), -1.f, 1.f)));
  if (std::fabs(d.z()) > 0.999f) yaw_ = -90;  // top view: X right, Y up (Rhino)
  frameAll();
}

bool Viewport::pickHit(QPointF p, bool metalOnly, QString* id, V3* hit, V3* nrm) const {
  V3 ro, rd;
  rayAt(p, ro, rd);
  double best = 1e18;
  bool any = false;
  for (auto& d : draws_) {
    if (!d.part || d.kind == 4) continue;  // gem facet edges are a picture of the stone; the stone itself is picked
    if (metalOnly && d.kind != 0) continue;
    if (doc_->isLocked(d.nodeId)) continue;
    if (d.kind == 2) {  // curves: pick within ~8 px of the polyline
      const auto& L = d.part->lines;
      for (size_t i = 0; i + 5 < L.size(); i += 6) {
        QPointF a = project({L[i], L[i + 1], L[i + 2]}), b = project({L[i + 3], L[i + 4], L[i + 5]});
        QPointF ab = b - a, ap = p - a;
        double t = std::clamp(QPointF::dotProduct(ap, ab) / std::max(1e-9, QPointF::dotProduct(ab, ab)), 0.0, 1.0);
        QPointF q = a + ab * t;
        if (std::hypot(p.x() - q.x(), p.y() - q.y()) < 7) {
          V3 w{L[i] + (L[i + 3] - L[i]) * t, L[i + 1] + (L[i + 4] - L[i + 1]) * t, L[i + 2] + (L[i + 5] - L[i + 2]) * t};
          double dd = len(w - ro) - 0.5;  // curves win ties against surfaces they lie on
          if (dd < best) { best = dd; if (id) *id = d.nodeId; any = true; }
        }
      }
      continue;
    }
    const Mesh& m = d.part->mesh;
    for (auto& f : d.kind == 1 ? d.part->frames : std::vector<Frame>{Frame{}}) {
      V3 o = ro - f.o, lo{dot(o, f.x), dot(o, f.y), dot(o, f.z)}, ld{dot(rd, f.x), dot(rd, f.y), dot(rd, f.z)};
      for (size_t t = 0; t < m.tri.size(); t += 3) {
        auto P = [&](uint32_t i) { return V3{m.pos[i * 3], m.pos[i * 3 + 1], m.pos[i * 3 + 2]}; };
        V3 v0 = P(m.tri[t]), e1 = P(m.tri[t + 1]) - v0, e2 = P(m.tri[t + 2]) - v0, pv = facet::cross(ld, e2);
        double det = dot(e1, pv);
        if (std::fabs(det) < 1e-12) continue;
        V3 tv = lo - v0;
        double uu = dot(tv, pv) / det;
        if (uu < 0 || uu > 1) continue;
        V3 qv = facet::cross(tv, e1);
        double vv = dot(ld, qv) / det;
        if (vv < 0 || uu + vv > 1) continue;
        double tt = dot(e2, qv) / det;
        if (tt > 0 && tt < best) {
          best = tt;
          any = true;
          if (id) *id = d.nodeId;
          if (hit) *hit = ro + rd * tt;
          if (nrm) {
            V3 nl = norm(facet::cross(e1, e2)), nw = norm(f.x * nl.x + f.y * nl.y + f.z * nl.z);
            *nrm = dot(nw, rd) > 0 ? -nw : nw;
          }
        }
      }
    }
  }
  return any;
}

void Viewport::finishDrawing() {
  bool multi = tool_ == Tool::Curve || tool_ == Tool::Polyline;
  if (multi && pts_.size() >= 2) {
    auto pts = pts_;
    pts_.clear();
    emit drawn(tool_, pts, cplane());
  }
  update();
}

void Viewport::mousePressEvent(QMouseEvent* e) {
  emit activated(this);
  if (modal_) { modalEnd(e->button() == Qt::LeftButton); return; }
  last_ = press_ = e->position();
  button_ = e->button();
  dragged_ = false;
  if (e->button() == Qt::LeftButton && tool_ == Tool::Select) {
    if (int vi = ctrlHandleAt(e->position()); vi >= 0) {
      vpDrag_ = vi;
      vpGrab_ = doc_->result().handles.at(doc_->editing().toStdString())[vi];
      Node* n = doc_->node(doc_->editing());
      vpV0_ = n ? n->num(vpGrab_.key) : 0;
      return;
    }
    if (int ci = cpAt(e->position()); ci >= 0) {
      if (e->modifiers() & Qt::AltModifier) return;
      cpDrag_ = ci;
      return;
    }
    if ((e->modifiers() & Qt::AltModifier) && cpInsert(e->position())) { button_ = Qt::NoButton; return; }  // ⌥-click on the curve: new point
    Handle h = handleAt(e->position());
    // left-drag on empty space: a selection box (Blender and MatrixGold alike); ⌥-left-drag orbits (Blender's 3-button emulation)
    if (h == Handle::None && !(e->modifiers() & Qt::AltModifier)) { boxing_ = true; return; }
    if (h != Handle::None) {
      drag_ = h;
      V3 lo, hi;
      selectionBounds(lo, hi);
      pivot_ = (lo + hi) * 0.5;
      captureXforms();
    }
  }
  if (e->button() == Qt::RightButton && (tool_ == Tool::Curve || tool_ == Tool::Polyline)) { /* finish on release if no drag */ }
}

void Viewport::mouseMoveEvent(QMouseEvent* e) {
  mouse_ = e->position();
  if (modal_) { modalUpdate(true); return; }
  QPointF d = e->position() - last_;
  last_ = e->position();
  // hover state for tools and gumball
  if (tool_ == Tool::PlaceGems) {
    V3 h, n;
    hoverOk_ = pickHit(mouse_, true, nullptr, &h, &n);
    if (hoverOk_) { hover_ = h; hoverN_ = n; }
    update();
  } else if (tool_ == Tool::PlaceProngs || tool_ == Tool::Thickness) {
    V3 h, n;
    hoverOk_ = pickHit(mouse_, true, nullptr, &h, &n);
    if (hoverOk_) { hover_ = h; hoverN_ = n; }
    update();
  } else if (tool_ != Tool::Select && tool_ != Tool::Pick) {
    hoverOk_ = planePoint(mouse_, hover_, !(e->modifiers() & Qt::AltModifier));
    snapped_ = false;
    V3 sp;
    QString lab;
    if (!(e->modifiers() & Qt::AltModifier) && snapPoint(mouse_, sp, lab)) { hover_ = sp; hoverOk_ = true; snapped_ = true; snapLabel_ = lab; }
    if (hoverOk_ && ortho_ && !snapped_ && !pts_.empty()) {  // Ortho: lock to the construction-plane axes from the last point
      Frame pf = planeFrame(cplane().toStdString(), {0, 0, 0});
      V3 d = hover_ - pts_.back();
      hover_ = std::fabs(dot(d, pf.x)) >= std::fabs(dot(d, pf.y)) ? pts_.back() + pf.x * dot(d, pf.x) : pts_.back() + pf.y * dot(d, pf.y);
    }
    if (hoverOk_) emit cursorMoved(hover_, cplane(), snapped_ ? snapLabel_ : QString());
    // the snap's name beside the cursor (Rhino / MatrixGold): you see that the click lands on the centre
    if (!snapTag_) {
      snapTag_ = new QLabel(this);
      snapTag_->setObjectName("snapTag");
      snapTag_->setAttribute(Qt::WA_TransparentForMouseEvents);
      snapTag_->setStyleSheet("QLabel { background: rgba(20,20,22,220); color: #ffd84a; border: 1px solid #c9a24a; border-radius: 3px; padding: 1px 5px; font-size: 11px; }");
    }
    if (snapped_ && hoverOk_ && tool_ != Tool::Select) {
      snapTag_->setText(snapLabel_);
      snapTag_->adjustSize();
      const QPointF q = project(hover_);
      snapTag_->move(int(q.x()) + 14, int(q.y()) + 12);
      snapTag_->show();
      snapTag_->raise();
    } else if (typed_.isEmpty()) snapTag_->hide();
    if (!typed_.isEmpty()) showTag(QString::fromUtf8("⌨ ") + typed_ + "   Enter");  // what is being typed follows the cursor
    update();
  } else if (button_ == Qt::NoButton) {
    if (int vi = ctrlHandleAt(mouse_); vi != vpHot_) { vpHot_ = vi; setCursor(vi >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor); update(); }
    if (int ci = cpAt(mouse_); ci != cpHot_) { cpHot_ = ci; setCursor(ci >= 0 ? Qt::CrossCursor : Qt::ArrowCursor); update(); }
    Handle h = handleAt(mouse_);
    if (h != hot_) { hot_ = h; update(); }
    V3 q;
    if (planePoint(mouse_, q, false)) emit cursorMoved(q, cplane(), QString());
  }
  if (button_ == Qt::NoButton) return;
  if ((e->position() - press_).manhattanLength() > 3) dragged_ = true;
  if (!dragged_) return;

  if (cpDrag_ >= 0) { cpMove(e->position(), !(e->modifiers() & Qt::AltModifier), true); return; }
  if (boxing_) {
    if (!band_) band_ = new QRubberBand(QRubberBand::Rectangle, this);
    band_->setGeometry(QRect(press_.toPoint(), e->position().toPoint()).normalized());
    band_->show();
    return;
  }
  if (vpDrag_ >= 0) {  // Viewport Control Handle: distance along its arrow → parameter
    QPointF s0p = project(vpGrab_.at), s1p = project(vpGrab_.at + vpGrab_.dir * 10.0);
    QPointF dir = s1p - s0p;
    double pxPerMm = std::hypot(dir.x(), dir.y()) / 10.0;
    if (pxPerMm < 1e-6) return;  // arrow points at the camera: use another view
    QPointF total = e->position() - press_;
    double mm = QPointF::dotProduct(total, dir / (pxPerMm * 10.0)) / pxPerMm;
    if (e->modifiers() & Qt::ShiftModifier) mm *= 0.2;  // fine
    emit handleEdited(doc_->editing(), vpGrab_.key, vpGrab_.map(vpV0_, mm), true);
    update();
    return;
  }
  if (drag_ != Handle::None) {  // gumball drag
    Frame f = xf0_;
    double s = s0_;
    QPointF total = e->position() - press_;
    const V3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    if (drag_ == Handle::TX || drag_ == Handle::TY || drag_ == Handle::TZ) {
      V3 a = axes[drag_ == Handle::TX ? 0 : drag_ == Handle::TY ? 1 : 2];
      QPointF s0p = project(pivot_), s1p = project(pivot_ + a * 10.0);
      QPointF dir = s1p - s0p;
      double pxPerMm = std::hypot(dir.x(), dir.y()) / 10.0;
      if (pxPerMm < 1e-6) return;
      double mm = QPointF::dotProduct(total, dir / (pxPerMm * 10.0)) / pxPerMm;
      if (snap_ > 0 && !(e->modifiers() & Qt::AltModifier)) mm = std::round(mm / snap_) * snap_;
      f.o = xf0_.o + a * mm;
    } else if (drag_ == Handle::S) {
      double k = std::max(0.05, 1 + (total.x() - total.y()) / 200.0);
      if (!(e->modifiers() & Qt::AltModifier)) k = std::round(k * 100) / 100;
      s = s0_ * k;
      f.o = pivot_ + (xf0_.o - pivot_) * k;
    } else {
      V3 a = axes[drag_ == Handle::RX ? 0 : drag_ == Handle::RY ? 1 : 2];
      QPointF c = project(pivot_);
      double a0 = std::atan2(press_.y() - c.y(), press_.x() - c.x()), a1 = std::atan2(e->position().y() - c.y(), e->position().x() - c.x());
      V3 toEye{eye().x() - pivot_.x, eye().y() - pivot_.y, eye().z() - pivot_.z};
      double ang = (a0 - a1) * (dot(a, toEye) > 0 ? 1 : -1);
      if (!(e->modifiers() & Qt::ShiftModifier)) ang = std::round(ang / (5 * DEG)) * (5 * DEG);  // 5° steps; Shift = free
      f.x = rotateAbout(xf0_.x, a, ang); f.y = rotateAbout(xf0_.y, a, ang); f.z = rotateAbout(xf0_.z, a, ang);
      f.o = rotateAbout(xf0_.o - pivot_, a, ang) + pivot_;
    }
    emitXforms(f, s, true);
    update();
    return;
  }
  // right-drag (MatrixGold), middle-drag or ⌥-left-drag (Blender) orbit; with Shift they pan; planar views pan
  if (e->modifiers() & Qt::ShiftModifier || (parallel_ && !QSettings().value("nav/autoPerspective", true).toBool())) panBy(d);
  else orbitDrag(d);
}

void Viewport::orbitDrag(QPointF d) {
  // Blender: orbiting a Top / Front / Right view leaves it for a perspective one (Auto Perspective), smoothly from
  // where it was; speed and direction are the user's (Preferences ▸ Navigation)
  QSettings st;
  if (parallel_) { parallel_ = false; kind_ = ViewKind::Perspective; }
  const float k = 0.4f * float(st.value("nav/orbitSpeed", 0.75).toDouble());
  yaw_ -= float(d.x()) * k * (st.value("nav/invertX", false).toBool() ? -1.f : 1.f);
  pitch_ = std::clamp(pitch_ + float(d.y()) * k * (st.value("nav/invertY", false).toBool() ? -1.f : 1.f), -89.9f, 89.9f);
  update();
}

void Viewport::mouseReleaseEvent(QMouseEvent* e) {
  const Qt::MouseButton b = button_;
  button_ = Qt::NoButton;
  if (cpDrag_ >= 0) {
    if (dragged_) cpMove(e->position(), !(e->modifiers() & Qt::AltModifier), false);
    cpDrag_ = -1;
    update();
    return;
  }
  if (boxing_) {
    boxing_ = false;
    if (band_) band_->hide();
    if (dragged_) { boxSelect(QRectF(press_, e->position()).normalized(), e->position().x() < press_.x(), e->modifiers() & Qt::ShiftModifier); update(); return; }
    if (e->modifiers() & Qt::ControlModifier) {  // ⌘-click toggles
      QString id;
      pickHit(e->position(), false, &id, nullptr, nullptr);
      if (!id.isEmpty()) doc_->toggleSelect(id);
      update();
      return;
    }
    // a plain click: selects what is under it (below), like any click
  }
  if (vpDrag_ >= 0) {
    if (dragged_) if (Node* n = doc_->node(doc_->editing())) emit handleEdited(doc_->editing(), vpGrab_.key, n->num(vpGrab_.key), false);
    vpDrag_ = -1;
    update();
    return;
  }
  if (drag_ != Handle::None) {
    if (dragged_) {
      bool ident;
      double s;
      for (auto& [id, f0, s0] : xf0s_) if (Node* n = doc_->node(id)) { Frame f = nodeXform(*n, s, ident); emit xformEdited(id, xformString(f), s, false); }
    }
    drag_ = Handle::None;
    update();
    return;
  }
  if (dragged_) return;
  if (b == Qt::RightButton && (tool_ == Tool::Curve || tool_ == Tool::Polyline)) { finishDrawing(); return; }
  if (b == Qt::RightButton && tool_ == Tool::Select) {  // right-click: what is under the cursor, then its menu
    QString id;
    if (pickHit(e->position(), false, &id, nullptr, nullptr) && !doc_->selection().contains(id)) emit picked(id);
    emit contextMenu(e->globalPosition().toPoint());
    return;
  }
  if (b != Qt::LeftButton) return;
  switch (tool_) {
    case Tool::Select:
    case Tool::Pick: {
      QString id;
      pickHit(e->position(), false, &id, nullptr, nullptr);
      if (tool_ == Tool::Select && (e->modifiers() & Qt::ShiftModifier)) { if (!id.isEmpty()) doc_->toggleSelect(id); }  // Shift-click adds / removes
      else emit picked(id);
      break;
    }
    case Tool::PlaceGems: {
      V3 h, n;
      if (pickHit(e->position(), true, nullptr, &h, &n)) emit surfacePoint(h, n);
      break;
    }
    case Tool::PlaceProngs: {
      V3 h, n;
      if (pickHit(e->position(), true, nullptr, &h, &n)) emit surfacePoint(h, n);
      break;
    }
    case Tool::Thickness: {
      V3 h, n;
      QString id;
      if (!pickHit(e->position(), true, &id, &h, &n)) break;
      // measure the metal as printed (all parts joined): enter just outside the surface, find the far side
      if (shown_ && shown_ != wallFor_) { wallFor_ = shown_; wallBvh_ = std::make_shared<Bvh>(shown_->metalUnion); }
      double best = -1;
      measureA_ = measureB_ = h;
      if (wallBvh_) {
        const V3 from = h + n * 0.01;
        const auto cross = wallBvh_->hits(from, -n, 0);
        if (cross.size() >= 2 && cross[0] < 0.03) best = cross[1] - cross[0], measureA_ = from - n * cross[0], measureB_ = from - n * cross[1];
      }
      hasMeasure_ = best > 0;
      emit measured(best > 0 ? QString("Thickness here: <b>%1 mm</b>%2").arg(best, 0, 'f', 3).arg(best < wallLimit_ ? QString("  <span style='color:#ff8a7a'>⚠ thinner than the %1 mm minimum wall set in Production Check</span>").arg(wallLimit_, 0, 'f', 2) : QString())
                             : QString("Couldn't find the other side of the metal here"));
      update();
      break;
    }
    default: {
      V3 q = hover_;
      if (!hoverOk_ && !planePoint(e->position(), q, !(e->modifiers() & Qt::AltModifier))) break;
      if (tool_ == Tool::Angle) {  // Analyze ▸ Angle: start, vertex, end
        pts_.push_back(q);
        if (pts_.size() == 3) {
          const V3 a = norm(pts_[0] - pts_[1]), b = norm(pts_[2] - pts_[1]);
          const double deg = std::acos(std::clamp(dot(a, b), -1.0, 1.0)) / DEG;
          anglePts_ = pts_;
          emit measured(QString("Angle <b>%1°</b>   ·   (%2° the other way)").arg(deg, 0, 'f', 2).arg(360 - deg, 0, 'f', 2));
          pts_.clear();
        }
        update();
        break;
      }
      if (tool_ == Tool::Measure) {
        pts_.push_back(q);
        if (pts_.size() == 2) {
          measureA_ = pts_[0]; measureB_ = pts_[1]; hasMeasure_ = true;
          V3 d = measureB_ - measureA_;
          emit measured(QString("Distance <b>%1 mm</b>   ·   ΔX %2   ΔY %3   ΔZ %4").arg(len(d), 0, 'f', 3).arg(d.x, 0, 'f', 3).arg(d.y, 0, 'f', 3).arg(d.z, 0, 'f', 3));
          pts_.clear();
        }
        update();
        break;
      }
      // clicking the first point again closes a curve (Rhino behaviour)
      if ((tool_ == Tool::Curve || tool_ == Tool::Polyline) && pts_.size() >= 3) {
        QPointF f0 = project(pts_.front());
        if (std::hypot(f0.x() - e->position().x(), f0.y() - e->position().y()) < 10) {
          pts_.push_back(pts_.front());
          finishDrawing();
          break;
        }
      }
      addPoint(q);
    }
  }
}

void Viewport::addPoint(const V3& q) {
  pts_.push_back(q);
  const size_t need = tool_ == Tool::Arc || tool_ == Tool::DimLinear || tool_ == Tool::DimAngle ? 3 : tool_ == Tool::DimText ? 1
                      : (tool_ == Tool::Curve || tool_ == Tool::Polyline) ? 0 : 2;
  if (need && pts_.size() >= need) {
    auto pts = pts_;
    pts_.clear();
    emit drawn(tool_, pts, cplane());
  }
  update();
}

bool Viewport::typingTool() const {
  return tool_ == Tool::Curve || tool_ == Tool::Polyline || tool_ == Tool::Line || tool_ == Tool::Circle || tool_ == Tool::Arc ||
         tool_ == Tool::Ellipse || tool_ == Tool::Rectangle || tool_ == Tool::Polygon || tool_ == Tool::Measure || tool_ == Tool::DimLinear;
}

// Matrix 9 / Rhino from the keyboard while drawing: "x,y" a point on the drawing plane, "x,y,z" a point in space,
// "@dx,dy" from the last point, a single number a radius / length from the last point towards the cursor,
// "d" before it a diameter. Returns false (with why) when the text can't be used yet.
bool Viewport::applyTyped(QString* why) {
  QString t = typed_.trimmed().toLower();
  typed_.clear();
  showTag({});
  if (t.isEmpty()) return false;
  const Frame pf = planeFrame(cplane().toStdString(), {0, 0, 0});
  const bool rel = t.startsWith('@');
  if (rel) t.remove(0, 1);
  const bool dia = t.startsWith('d');
  if (dia) t.remove(0, 1);
  const QStringList parts = t.split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);
  std::vector<double> v;
  for (const QString& p : parts) {
    bool ok = false;
    const double x = p.toDouble(&ok);
    if (!ok) { if (why) *why = "Type numbers: 0,0 for a point, 8.65 for a radius / length, d17.3 for a diameter, @2,0 from the last point"; return false; }
    v.push_back(x);
  }
  V3 q;
  if (v.size() >= 2) {
    const V3 off = v.size() >= 3 ? V3{v[0], v[1], v[2]} : pf.x * v[0] + pf.y * v[1];
    if (rel && pts_.empty()) { if (why) *why = "@ means from the last point: place a first point"; return false; }
    q = rel ? pts_.back() + off : off;
  } else if (v.size() == 1) {
    if (pts_.empty()) { if (why) *why = "First the point: type x,y (e.g. 0,0) or click"; return false; }
    const V3 base = pts_.back();
    V3 dir = hoverOk_ ? hover_ - base : V3{0, 0, 0};
    dir = dir - pf.z * dot(dir, pf.z);  // along the drawing plane
    if (len(dir) < 1e-9) dir = pf.x;
    const double d = dia ? v[0] / 2 : v[0];
    if (d <= 0 && tool_ == Tool::Circle) { if (why) *why = "A radius must be more than 0"; return false; }
    q = base + norm(dir) * d;
  } else return false;
  addPoint(q);
  return true;
}

void Viewport::showTag(const QString& text) {
  if (!snapTag_) {
    snapTag_ = new QLabel(this);
    snapTag_->setObjectName("snapTag");
    snapTag_->setAttribute(Qt::WA_TransparentForMouseEvents);
    snapTag_->setStyleSheet("QLabel { background: rgba(20,20,22,220); color: #ffd84a; border: 1px solid #c9a24a; border-radius: 3px; padding: 1px 5px; font-size: 11px; }");
  }
  if (text.isEmpty()) { snapTag_->hide(); return; }
  snapTag_->setText(text);
  snapTag_->adjustSize();
  snapTag_->move(int(mouse_.x()) + 14, int(mouse_.y()) + 12);
  snapTag_->show();
  snapTag_->raise();
}

void Viewport::keyPressEvent(QKeyEvent* e) {
  if (!modal_ && cpHot_ >= 0 && (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)) {  // remove the point under the mouse
    QString id; std::vector<V3> pts; Frame f; double sc; bool closed;
    if (editablePoints(id, pts, f, sc, closed) && cpHot_ < int(pts.size()) && pts.size() > (cpGems_ ? 1u : 2u)) {
      pts.erase(pts.begin() + cpHot_);
      if (cpGems_ && cpHot_ < int(cpNormals_.size())) cpNormals_.erase(cpNormals_.begin() + cpHot_);
      cpHot_ = -1;
      emit textParamEdited(id, "points", pointsText(pts, f, sc), false);
    }
    return;
  }
  if (modal_) {
    const int k = e->key();
    if (k == Qt::Key_Escape) { modalEnd(false); return; }
    if (k == Qt::Key_Return || k == Qt::Key_Enter) { modalEnd(true); return; }
    if (k == Qt::Key_X || k == Qt::Key_Y || k == Qt::Key_Z) { int a = k - Qt::Key_X; modalAxis_ = modalAxis_ == a ? -1 : a; modalUpdate(true); return; }
    if ((k >= Qt::Key_0 && k <= Qt::Key_9) || k == Qt::Key_Period || k == Qt::Key_Minus) { typed_ += e->text(); modalUpdate(true); return; }
    if (k == Qt::Key_Backspace) { typed_.chop(1); modalUpdate(true); return; }
    if (k == Qt::Key_G || k == Qt::Key_R || k == Qt::Key_S) { const char nk = char(k); modalEnd(false); startModal(nk); return; }
    return;
  }
  if (typingTool()) {  // numbers typed while drawing (Matrix 9): shown by the cursor, Enter places the point
    const QString t = e->text();
    const bool numChar = t.size() == 1 && (t[0].isDigit() || QString(".,-@dD ").contains(t[0]));
    if (numChar && !(e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier))) {
      typed_ += t;
      showTag(QString::fromUtf8("⌨ ") + typed_ + "   Enter");
      return;
    }
    if (!typed_.isEmpty()) {
      if (e->key() == Qt::Key_Backspace) { typed_.chop(1); showTag(typed_.isEmpty() ? QString() : QString::fromUtf8("⌨ ") + typed_ + "   Enter"); return; }
      if (e->key() == Qt::Key_Escape) { typed_.clear(); showTag({}); return; }
      if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        QString why;
        if (!applyTyped(&why) && !why.isEmpty()) emit modalInfo(why);
        return;
      }
    }
  }
  if (e->key() == Qt::Key_Escape) {
    if (tool_ != Tool::Select) { pts_.clear(); emit cancelTool(); update(); return; }
  }
  if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
    if (tool_ == Tool::Curve || tool_ == Tool::Polyline) { finishDrawing(); return; }
    if (tool_ == Tool::PlaceGems || tool_ == Tool::Pick) { emit finishTool(); return; }
  }
  if (e->key() == Qt::Key_Backspace && !pts_.empty()) { pts_.pop_back(); update(); return; }
  QRhiWidget::keyPressEvent(e);
}

void Viewport::wheelEvent(QWheelEvent* e) {
  // a trackpad (or Magic Mouse) scroll comes with a phase and pixel deltas; a wheel mouse has neither
  const bool trackpad = !e->pixelDelta().isNull() && (e->phase() != Qt::NoScrollPhase || e->source() == Qt::MouseEventSynthesizedBySystem);
  if (trackpad && (e->modifiers() & Qt::ControlModifier)) {  // ⌘-scroll on a trackpad zooms, like pinch
    zoomAt(e->position(), std::pow(0.995f, float(e->pixelDelta().y())));
  } else if (trackpad) {
    // MacBook trackpad: two-finger swipe orbits, Shift pans. The slide macOS adds after the fingers lift is ignored
    // unless asked for, so the view stops exactly where it was put.
    if (e->phase() == Qt::ScrollMomentum && !QSettings().value("nav/momentum", false).toBool()) { e->accept(); return; }
    const QPointF d = QPointF(e->pixelDelta()) * 0.75;
    if (e->modifiers() & Qt::ShiftModifier || (parallel_ && !QSettings().value("nav/autoPerspective", true).toBool())) panBy(-d);
    else orbitDrag(d);
    return;
  } else {
    zoomAt(e->position(), std::pow(0.999f, float(e->angleDelta().y())));
  }
  update();
}

void Viewport::zoomAt(QPointF at, float factor) {
  const float before = dist_;
  dist_ = std::clamp(dist_ * factor, 1.f, 3000.f);
  if (!QSettings().value("nav/zoomToMouse", true).toBool() || before <= 0) { update(); return; }
  // the point under the mouse, on the plane through the target facing the camera, stays under the mouse
  V3 o, d;
  rayAt(at, o, d);
  const QVector3D n = (eye() - target_).normalized();
  const QVector3D O(float(o.x), float(o.y), float(o.z)), D(float(d.x), float(d.y), float(d.z));
  const float den = QVector3D::dotProduct(D, n);
  if (std::fabs(den) < 1e-6f) { update(); return; }
  const QVector3D hit = O + D * (QVector3D::dotProduct(target_ - O, n) / den);
  target_ += (hit - target_) * (1.f - dist_ / before);
  update();
}
bool Viewport::event(QEvent* e) {
  if (e->type() == QEvent::ShortcutOverride && (modal_ || tool_ != Tool::Select)) {  // G/R/S keys and drawing tools see X/Y/Z, digits, Enter, Esc first
    auto* k = static_cast<QKeyEvent*>(e);
    const QString t = k->text();
    if (typingTool() && t.size() == 1 && (t[0].isDigit() || QString(".,-@dD ").contains(t[0])) && !(k->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) { e->accept(); return true; }
    if (modal_ || k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter || k->key() == Qt::Key_Escape || k->key() == Qt::Key_Backspace) { e->accept(); return true; }
  }
  if (e->type() == QEvent::NativeGesture) {
    auto* g = static_cast<QNativeGestureEvent*>(e);
    if (g->gestureType() == Qt::ZoomNativeGesture) { zoomAt(g->position(), 1.f / (1.f + float(g->value()))); return true; }
    if (g->gestureType() == Qt::RotateNativeGesture && !parallel_) { yaw_ += float(g->value()); update(); return true; }  // two-finger twist spins the view
    if (g->gestureType() == Qt::SmartZoomNativeGesture) { frameAll(); return true; }                                   // two-finger double-tap
  }
  return QRhiWidget::event(e);
}

bool Viewport::captureXforms() {
  xf0s_.clear();
  bool ident;
  for (auto& id : doc_->selection()) {
    Node* n = doc_->node(id);
    if (!n || doc_->isLocked(id)) continue;
    double s0;
    Frame f0 = nodeXform(*n, s0, ident);
    xf0s_.push_back({id, f0, s0});
  }
  if (xf0s_.empty()) return false;
  xf0_ = std::get<1>(xf0s_.back());  // the active object (last) drives the maths; the others follow the same motion
  s0_ = std::get<2>(xf0s_.back());
  return true;
}

void Viewport::emitXforms(const Frame& f, double s, bool live) {
  // f / s is the active object's new frame. The motion that took xf0_ to f (about pivot_) is applied to each selected object.
  const double k = s0_ > 1e-12 ? s / s0_ : 1;
  auto toLocal = [&](V3 v) { return V3{dot(v, xf0_.x), dot(v, xf0_.y), dot(v, xf0_.z)}; };
  auto fromNew = [&](V3 l) { return f.x * l.x + f.y * l.y + f.z * l.z; };
  auto rot = [&](V3 v) { return fromNew(toLocal(v)); };  // the rotation part of the motion (frames are orthonormal)
  const V3 newPivot = f.o + rot(pivot_ - xf0_.o) * k;    // where the pivot went
  const V3 mv = newPivot - pivot_;
  for (auto& [id, f0, s0] : xf0s_) {
    Frame g;
    g.x = rot(f0.x); g.y = rot(f0.y); g.z = rot(f0.z);
    g.o = pivot_ + mv + rot(f0.o - pivot_) * k;
    emit xformEdited(id, xformString(g), s0 * k, live);
  }
}

void Viewport::boxSelect(const QRectF& r, bool crossing, bool add) {
  // Rhino / Matrix: dragged to the right selects what is wholly inside; to the left, anything the box touches
  std::map<QString, QRectF> boxes;
  for (auto& p : doc_->result().parts) {
    const QString id = QString::fromStdString(p.nodeId);
    if (doc_->isLocked(id)) continue;
    QRectF& b = boxes[id];
    auto grow = [&](V3 q) { QPointF s = project(q); b = b.isNull() ? QRectF(s, QSizeF(0.01, 0.01)) : b.united(QRectF(s, QSizeF(0.01, 0.01))); };
    if (p.role == Part::Line) { for (size_t i = 0; i < p.lines.size(); i += 3) grow({p.lines[i], p.lines[i + 1], p.lines[i + 2]}); continue; }
    const size_t stride = std::max<size_t>(3, p.mesh.pos.size() / 3 / 400 * 3);  // ~400 points is plenty for a box
    for (auto& f : p.role == Part::Gem ? p.frames : std::vector<Frame>{Frame{}})
      for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += stride) grow(f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}));
  }
  QStringList sel = add ? doc_->selection() : QStringList();
  for (auto& [id, b] : boxes) {
    if (b.isNull() || sel.contains(id)) continue;
    if (crossing ? r.intersects(b) : r.contains(b)) sel << id;
  }
  for (const QString id : QStringList(sel))  // a group comes as a whole
    for (auto& m : doc_->groupMembers(doc_->groupOf(id))) if (!sel.contains(m)) sel << m;
  doc_->setSelection(sel);
}

bool Viewport::editablePoints(QString& id, std::vector<V3>& world, Frame& f, double& sc, bool& closed) {
  if (tool_ != Tool::Select || modal_ || doc_->selection().size() != 1) return false;
  id = doc_->selected();
  Node* n = doc_->node(id);
  // a drawn curve's control points, or (MatrixGold MSR on gems) each hand-placed stone of Gems on Surface
  if (!n || (n->type != "drawnCurve" && n->type != "gemsOnSurface" && n->type != "prongsOnSurface") || !n->visible || doc_->isLocked(id)) return false;
  cpGems_ = n->type != "drawnCurve";  // stones or prongs on a surface (Matrix MSR on gems / Edit Prong): each slides on its surface
  bool ident;
  f = nodeXform(*n, sc, ident);
  closed = !cpGems_ && n->flag("closed");
  world.clear();
  cpNormals_.clear();
  for (const QString& t : QString::fromStdString(n->str("points")).split(';', Qt::SkipEmptyParts)) {
    const QStringList c = t.simplified().split(' ');
    if (c.size() < 3) continue;
    world.push_back(f.apply(V3{c[0].toDouble(), c[1].toDouble(), c[2].toDouble()} * sc));
    if (cpGems_) cpNormals_.push_back(c.size() >= 6 ? V3{c[3].toDouble(), c[4].toDouble(), c[5].toDouble()} : V3{0, 0, 1});
  }
  return world.size() >= (cpGems_ ? 1u : 2u);
}

std::string Viewport::pointsText(const std::vector<V3>& world, const Frame& f, double sc) const {
  QStringList out;  // back into the curve's own coordinates (before its gumball move)
  for (auto& w : world) {
    V3 d = w - f.o;
    V3 l = V3{dot(d, f.x), dot(d, f.y), dot(d, f.z)} * (1 / sc);
    QString t = QString("%1 %2 %3").arg(l.x, 0, 'g', 9).arg(l.y, 0, 'g', 9).arg(l.z, 0, 'g', 9);
    if (cpGems_) {  // stones keep their surface normal
      const size_t i = size_t(out.size());
      const V3 nn = i < cpNormals_.size() ? cpNormals_[i] : V3{0, 0, 1};
      t += QString(" %1 %2 %3").arg(nn.x, 0, 'g', 9).arg(nn.y, 0, 'g', 9).arg(nn.z, 0, 'g', 9);
    }
    out << t;
  }
  return out.join("; ").toStdString();
}

int Viewport::cpAt(QPointF p) {
  QString id; std::vector<V3> pts; Frame f; double sc; bool closed;
  if (!editablePoints(id, pts, f, sc, closed)) return -1;
  int best = -1;
  double bd = 9;
  for (int i = 0; i < int(pts.size()); i++) {
    QPointF q = project(pts[size_t(i)]);
    if (double d = std::hypot(p.x() - q.x(), p.y() - q.y()); d < bd) { bd = d; best = i; }
  }
  return best;
}

void Viewport::cpMove(QPointF p, bool snapIt, bool live) {
  QString id; std::vector<V3> pts; Frame f; double sc; bool closed;
  if (!editablePoints(id, pts, f, sc, closed) || cpDrag_ >= int(pts.size())) return;
  const V3 old = pts[size_t(cpDrag_)];
  V3 q;
  QString lab;
  if (!(snapIt && snapPoint(p, q, lab))) {  // object snaps first, else slide in the plane facing the camera through the point
    V3 o, d;
    rayAt(p, o, d);
    // like Rhino: slide in the construction plane at the point's own height; edge-on, face the camera instead
    V3 nrm = planeFrame(cplane().toStdString(), {0, 0, 0}).z;
    if (cpGems_ && cpDrag_ < int(cpNormals_.size())) { const V3 ln = cpNormals_[size_t(cpDrag_)]; nrm = norm(f.x * ln.x + f.y * ln.y + f.z * ln.z); }  // a stone slides along its surface
    if (std::fabs(dot(d, nrm)) < 0.15) nrm = norm(d);
    const double den = dot(d, nrm);
    if (std::fabs(den) < 1e-9) return;
    q = o + d * (dot(old - o, nrm) / den);
    if (snapIt && snap_ > 0) {  // grid: round in the construction plane, keep the depth
      Frame pf = planeFrame(cplane().toStdString(), {0, 0, 0});
      const double u = std::round(dot(q, pf.x) / snap_) * snap_, v = std::round(dot(q, pf.y) / snap_) * snap_;
      q = pf.x * u + pf.y * v + pf.z * dot(q, pf.z);
    }
  }
  pts[size_t(cpDrag_)] = q;
  emit textParamEdited(id, "points", pointsText(pts, f, sc), live);
  update();
}

bool Viewport::cpInsert(QPointF p) {
  QString id; std::vector<V3> pts; Frame f; double sc; bool closed;
  if (!editablePoints(id, pts, f, sc, closed) || cpGems_) return false;  // stones are added by clicking the metal (Gems on Surface)
  // nearest span of the control polygon on screen; the new point goes there, at the clicked depth
  int best = -1;
  double bd = 14, bt = 0;
  const size_t spans = pts.size() - 1 + (closed ? 1 : 0);
  for (size_t i = 0; i < spans; i++) {
    QPointF a = project(pts[i]), b = project(pts[(i + 1) % pts.size()]), ab = b - a, ap = p - a;
    double t = std::clamp(QPointF::dotProduct(ap, ab) / std::max(1e-9, QPointF::dotProduct(ab, ab)), 0.0, 1.0);
    QPointF c = a + ab * t;
    if (double d = std::hypot(p.x() - c.x(), p.y() - c.y()); d < bd) { bd = d; best = int(i); bt = t; }
  }
  if (best < 0) return false;
  const V3 q = pts[size_t(best)] + (pts[(size_t(best) + 1) % pts.size()] - pts[size_t(best)]) * bt;
  pts.insert(pts.begin() + best + 1, q);
  emit textParamEdited(id, "points", pointsText(pts, f, sc), false);
  return true;
}

bool Viewport::boundsOf(const QStringList& ids, V3& lo, V3& hi) const {
  lo = {1e18, 1e18, 1e18};
  hi = {-1e18, -1e18, -1e18};
  bool any = false;
  auto grow = [&](V3 p) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; any = true; };
  for (auto& p : doc_->result().parts) {
    if (!ids.contains(QString::fromStdString(p.nodeId))) continue;
    if (p.role == Part::Line) for (size_t i = 0; i + 2 < p.lines.size(); i += 3) grow({p.lines[i], p.lines[i + 1], p.lines[i + 2]});
    else for (auto& f : p.role == Part::Gem ? p.frames : std::vector<Frame>{Frame{}}) for (size_t i = 0; i + 2 < p.mesh.pos.size(); i += 3) grow(f.apply({p.mesh.pos[i], p.mesh.pos[i + 1], p.mesh.pos[i + 2]}));
  }
  return any;
}
