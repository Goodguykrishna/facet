#include "Icons.h"

#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QFile>
#include <QIconEngine>
#include <functional>
#include <QSvgRenderer>
#include <cmath>
#include <map>
#include <set>

#include "core/data.h"
#include "core/gems.h"
#include "Preferences.h"

using namespace facet;
static QString qs(const std::string& s) { return QString::fromStdString(s); }

// ---------------------------------------------------------------- icons (drawn: no image assets to ship)

QStringList& missingIcons() { static QStringList l; return l; }

QColor iconInk() { return prefs::lightTheme() ? QColor(58, 58, 64) : QColor(214, 214, 214); }

/** An icon drawn when it is shown, in the theme's ink: switching Appearance recolours every icon without rebuilding the UI. */
class InkEngine : public QIconEngine {
 public:
  explicit InkEngine(std::function<QPixmap(int, QColor)> draw) : draw_(std::move(draw)) {}
  void paint(QPainter* p, const QRect& r, QIcon::Mode mode, QIcon::State state) override {
    const qreal dpr = p->device() ? p->device()->devicePixelRatioF() : 1.0;
    QPixmap pm = pixmap(r.size() * dpr, mode, state);
    pm.setDevicePixelRatio(dpr);
    p->drawPixmap(r, pm);
  }
  QPixmap pixmap(const QSize& sz, QIcon::Mode mode, QIcon::State) override {
    const QColor ink = iconInk();
    const int side = std::max(1, std::min(sz.width(), sz.height()));
    const QString key = QString("%1-%2-%3").arg(ink.rgb()).arg(side).arg(int(mode));
    if (auto it = cache_.find(key); it != cache_.end()) return *it;
    QPixmap base = draw_(side, ink);
    if (mode == QIcon::Disabled) {
      QPixmap faded(base.size());
      faded.fill(Qt::transparent);
      QPainter fp(&faded);
      fp.setOpacity(0.38);
      fp.drawPixmap(0, 0, base);
      fp.end();
      base = faded;
    }
    return cache_[key] = base;
  }
  QIconEngine* clone() const override { return new InkEngine(draw_); }
  QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }

 private:
  std::function<QPixmap(int, QColor)> draw_;
  QMap<QString, QPixmap> cache_;
};
static QIcon inkIcon(std::function<QPixmap(int, QColor)> draw) { return QIcon(new InkEngine(std::move(draw))); }
/** 64-px drawing scaled to the size asked for. */
static QPixmap scaled64(const QPixmap& pm, int side) { return side == 64 ? pm : pm.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation); }

static const std::map<std::string, const char*>& svgNames();
QIcon svgIcon(const QString& name, const QColor& color, bool onView);

static QPixmap builderPixmap(const std::string& type, QColor ink, bool record);
static QIcon renderedIcon(const std::string& key);
// Facet's own drawn command icon (tools/make-cmd-icons.py), if there is one for this key
static QIcon drawnIcon(const std::string& key) {
  static const std::map<std::string, std::string> alias{{"outsideRingRail", "outsideRail"}, {"spline", "drawnCurve"}, {"boolean", "union"},
                                                        {"gemFromScan", "gemFromScan"}, {"linearArray", "linearArray"}};
  const auto it = alias.find(key);
  const QString name = "cmd-" + QString::fromStdString(it != alias.end() ? it->second : key);
  return QFile::exists(":/icons/" + name + ".svg") ? svgIcon(name) : QIcon();
}

QIcon builderIcon(const std::string& type) {
  static std::map<std::string, QIcon> cache;
  if (auto it = cache.find(type); it != cache.end()) return it->second;
  if (QIcon d = drawnIcon(type); !d.isNull()) return cache[type] = d;
  if (QIcon r = renderedIcon(type); !r.isNull()) return cache[type] = r;
  if (builderPixmap(type, iconInk(), false).isNull()) {  // no drawing of its own: the command's SVG, else letters (and noted)
    if (auto it = svgNames().find(type); it != svgNames().end()) return cache[type] = svgIcon(it->second);
    builderPixmap(type, iconInk(), true);
  }
  return cache[type] = inkIcon([type](int side, QColor ink) { return scaled64(builderPixmap(type, ink, true), side); });
}
static QPixmap builderPixmap(const std::string& type, QColor ink, bool record) {
  QPixmap pm(64, 64);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QPen pen(ink, 4.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  QPen accent(QColor(110, 160, 240), 4.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  p.setPen(pen);
  auto gem = [&](QPointF c, double s) { QPolygonF g{{c.x() - s, c.y() - s * 0.25}, {c.x() - s * 0.6, c.y() - s * 0.8}, {c.x() + s * 0.6, c.y() - s * 0.8}, {c.x() + s, c.y() - s * 0.25}, {c.x(), c.y() + s}}; p.drawPolygon(g); };
  const std::string& t = type;
  if (t == "ringRail") { p.drawEllipse(QPointF(32, 32), 22, 22); p.setPen(accent); p.drawLine(32, 4, 32, 14); }
  else if (t == "profilePlacer") { p.drawEllipse(QPointF(32, 34), 20, 20); p.setBrush(ink); p.drawRoundedRect(QRectF(25, 6, 14, 14), 5, 5); }
  else if (t == "sweep1") { p.drawEllipse(QPointF(32, 32), 24, 24); p.drawEllipse(QPointF(32, 32), 15, 15); }
  else if (t == "gemOnRail") { p.drawEllipse(QPointF(32, 40), 18, 18); p.setPen(accent); gem({32, 14}, 9); }
  else if (t == "gem") { p.setPen(accent); gem({32, 30}, 18); }
  else if (t == "gemsOnCurve") { QPainterPath c; c.moveTo(6, 48); c.quadTo(32, 8, 58, 48); p.drawPath(c); p.setPen(accent); for (QPointF q : {QPointF(12, 38), QPointF(32, 24), QPointF(52, 38)}) p.drawEllipse(q, 5, 5); }
  else if (t == "halo") { p.setPen(accent); for (int i = 0; i < 12; i++) { double a = i * 30 * DEG; p.drawEllipse(QPointF(32 + 22 * std::cos(a), 32 + 22 * std::sin(a)), 3.5, 3.5); } p.setPen(pen); gem({32, 31}, 11); }
  else if (t == "head") { p.drawLine(18, 52, 22, 18); p.drawLine(46, 52, 42, 18); p.drawLine(26, 52, 29, 22); p.drawLine(38, 52, 35, 22); p.drawEllipse(QPointF(32, 22), 9, 6); }
  else if (t == "prongPlacer") { p.setPen(accent); for (int x : {14, 32, 50}) p.drawEllipse(QPointF(x, 32), 7, 7); p.setPen(pen); for (int x : {23, 41}) { p.drawLine(x, 18, x, 46); } }
  else if (t == "bezel") { p.drawRoundedRect(QRectF(12, 16, 40, 32), 14, 14); p.setPen(accent); gem({32, 30}, 10); }
  else if (t == "bail") { p.drawEllipse(QRectF(22, 4, 20, 26)); p.setPen(accent); gem({32, 44}, 13); }
  else if (t == "jumpRing") { p.drawEllipse(QPointF(32, 32), 18, 18); p.drawEllipse(QPointF(32, 32), 12, 12); }
  else if (t == "earringPost") { p.setPen(accent); gem({32, 20}, 12); p.setPen(pen); p.drawLine(32, 34, 32, 60); }
  else if (t == "chain") { for (int i = 0; i < 4; i++) p.drawEllipse(QRectF(4 + i * 14, i % 2 ? 26 : 22, 18, i % 2 ? 12 : 20)); }
  else if (t == "sphere") { p.drawEllipse(QPointF(32, 32), 20, 20); p.drawArc(QRectF(12, 24, 40, 16), 0, -180 * 16); }
  else if (t == "box") { p.drawRect(QRectF(12, 22, 30, 28)); p.drawLine(12, 22, 22, 12); p.drawLine(42, 22, 52, 12); p.drawLine(22, 12, 52, 12); p.drawLine(52, 12, 52, 40); p.drawLine(42, 50, 52, 40); }
  else if (t == "cylinder") { p.drawEllipse(QRectF(14, 8, 36, 12)); p.drawLine(14, 14, 14, 50); p.drawLine(50, 14, 50, 50); p.drawArc(QRectF(14, 44, 36, 12), 0, -180 * 16); }
  else if (t == "torus") { p.drawEllipse(QRectF(6, 18, 52, 28)); p.drawEllipse(QRectF(20, 27, 24, 10)); }
  else if (t == "pipe") { QPainterPath c; c.moveTo(8, 50); c.cubicTo(20, 0, 44, 64, 56, 14); QPen w(ink, 8, Qt::SolidLine, Qt::RoundCap); p.setPen(w); p.drawPath(c); }
  else if (t == "text") { QFont f("Georgia", 34, QFont::Bold); p.setFont(f); p.drawText(QRectF(0, 0, 64, 64), Qt::AlignCenter, "Aa"); }
  else if (t == "boolean") { p.drawEllipse(QPointF(24, 32), 16, 16); p.setPen(accent); p.drawEllipse(QPointF(40, 32), 16, 16); }
  else if (t == "transform") { p.drawLine(32, 6, 32, 58); p.drawLine(6, 32, 58, 32); p.drawLine(32, 6, 26, 12); p.drawLine(32, 6, 38, 12); p.drawLine(58, 32, 52, 26); p.drawLine(58, 32, 52, 38); }
  else if (t == "mirror") { p.setPen(accent); p.drawLine(32, 4, 32, 60); p.setPen(pen); gem({16, 30}, 9); gem({48, 30}, 9); }
  else if (t == "polarArray") { for (int i = 0; i < 6; i++) { double a = i * 60 * DEG; p.drawEllipse(QPointF(32 + 18 * std::cos(a), 32 + 18 * std::sin(a)), 6, 6); } }
  else if (t == "linearArray") { for (int i = 0; i < 4; i++) p.drawEllipse(QPointF(10 + i * 15, 32), 6, 6); }
  else if (t == "twist") { QPainterPath c; c.moveTo(20, 6); c.cubicTo(50, 20, 14, 44, 44, 58); p.drawPath(c); QPainterPath d; d.moveTo(44, 6); d.cubicTo(14, 20, 50, 44, 20, 58); p.drawPath(d); }
  else if (t == "taper") { QPolygonF q{{14, 56}, {50, 56}, {40, 8}, {24, 8}}; p.drawPolygon(q); }
  else if (t == "circle") { p.setPen(accent); p.drawEllipse(QPointF(32, 32), 22, 22); }
  else if (t == "ellipse") { p.setPen(accent); p.drawEllipse(QRectF(6, 16, 52, 32)); }
  else if (t == "rectangle") { p.setPen(accent); p.drawRoundedRect(QRectF(8, 16, 48, 32), 8, 8); }
  else if (t == "polygon") { p.setPen(accent); QPolygonF h; for (int i = 0; i < 6; i++) { double a = (90 + i * 60) * DEG; h << QPointF(32 + 22 * std::cos(a), 32 + 22 * std::sin(a)); } p.drawPolygon(h); }
  else if (t == "arc") { p.setPen(accent); p.drawArc(QRectF(10, 10, 44, 44), 30 * 16, 210 * 16); }
  else if (t == "line") { p.setPen(accent); p.drawLine(10, 54, 54, 10); }
  else if (t == "spline") { p.setPen(accent); QPainterPath c; c.moveTo(6, 44); c.cubicTo(20, 0, 40, 64, 58, 18); p.drawPath(c); }
  else if (t == "offsetCurve") { p.drawEllipse(QPointF(32, 32), 14, 14); p.setPen(accent); p.drawEllipse(QPointF(32, 32), 24, 24); }
  else if (t == "drawnCurve") { p.setPen(accent); QPainterPath c; c.moveTo(6, 50); c.cubicTo(18, 4, 46, 60, 58, 12); p.drawPath(c); p.setPen(pen); for (QPointF q : {QPointF(6, 50), QPointF(32, 32), QPointF(58, 12)}) p.drawRect(QRectF(q.x() - 3, q.y() - 3, 6, 6)); }
  else if (t == "extrude") { p.drawRect(QRectF(12, 30, 30, 22)); p.drawLine(12, 30, 24, 18); p.drawLine(42, 30, 54, 18); p.drawLine(24, 18, 54, 18); p.drawLine(54, 18, 54, 40); p.drawLine(42, 52, 54, 40); p.setPen(accent); p.drawLine(32, 14, 32, 2); }
  else if (t == "revolve") { p.drawEllipse(QRectF(10, 40, 44, 14)); p.drawEllipse(QRectF(18, 10, 28, 10)); p.drawLine(10, 47, 18, 15); p.drawLine(54, 47, 46, 15); p.setPen(accent); p.drawLine(32, 2, 32, 62); }
  else if (t == "loft") { p.drawEllipse(QRectF(8, 44, 48, 14)); p.drawEllipse(QRectF(20, 6, 24, 10)); p.drawLine(8, 51, 20, 11); p.drawLine(56, 51, 44, 11); }
  else if (t == "ringFromCurve") { p.setPen(accent); p.drawEllipse(QPointF(32, 32), 24, 24); p.setPen(QPen(ink, 6)); p.drawEllipse(QPointF(32, 32), 17, 17); }
  else if (t == "customGem") { p.setPen(accent); QPolygonF st; for (int i = 0; i < 10; i++) { double a = (90 + 36 * i) * DEG, r = i % 2 ? 11 : 26; st << QPointF(32 + r * std::cos(a), 34 - r * std::sin(a)); } p.drawPolygon(st); }
  else if (t == "gemsOnSurface") { p.drawArc(QRectF(4, 26, 56, 40), 0, 180 * 16); p.setPen(accent); for (QPointF q : {QPointF(18, 30), QPointF(32, 26), QPointF(46, 30)}) p.drawEllipse(q, 6, 6); }
  else if (t == "autoPave") { p.setPen(accent); for (int r = 0; r < 3; r++) for (int c = 0; c < 4 - (r % 2); c++) p.drawEllipse(QPointF(12 + c * 13 + (r % 2) * 6.5, 16 + r * 13), 5.5, 5.5); }
  else if (t == "paveBeads") { p.setPen(accent); for (QPointF q : {QPointF(20, 22), QPointF(44, 22), QPointF(32, 44)}) p.drawEllipse(q, 10, 10); p.setBrush(ink); p.setPen(pen); p.drawEllipse(QPointF(32, 30), 3.5, 3.5); }
  else if (t == "gemCutter") { p.setPen(QPen(QColor(230, 90, 80), 3.2)); p.drawRect(QRectF(18, 8, 28, 20)); QPolygonF c{{18, 28}, {46, 28}, {32, 52}}; p.drawPolygon(c); }
  else if (t == "channelCutter") { p.setPen(QPen(QColor(230, 90, 80), 3.2)); p.drawRect(QRectF(6, 20, 52, 18)); p.setPen(accent); for (int x : {16, 32, 48}) p.drawEllipse(QPointF(x, 29), 6, 6); }
  else if (t == "galleryRail") { p.setPen(accent); gem({32, 22}, 16); p.setPen(pen); p.drawLine(10, 48, 54, 48); p.drawLine(16, 56, 48, 56); }
  else if (t == "underBezel") { p.setPen(accent); gem({32, 20}, 16); p.setPen(pen); QPolygonF cup{{12, 28}, {52, 28}, {42, 52}, {22, 52}}; p.drawPolygon(cup); }
  else if (t == "bangleRail") { p.drawEllipse(QPointF(32, 32), 26, 20); p.setPen(accent); p.drawLine(32, 6, 32, 16); }
  else if (t == "matchingBand") { p.drawEllipse(QPointF(26, 36), 16, 18); p.setPen(accent); p.drawEllipse(QPointF(40, 36), 16, 18); p.drawLine(18, 12, 30, 12); }
  else if (t == "paveCutter") { p.setPen(QPen(QColor(230, 90, 80), 3.2)); p.drawLine(6, 22, 58, 22); for (int x : {14, 32, 50}) p.drawArc(QRectF(x - 8, 14, 16, 18), 180 * 16, 180 * 16); p.setPen(accent); for (int x : {14, 32, 50}) p.drawEllipse(QPointF(x, 12), 5, 5); }
  else if (t == "shank") { p.drawEllipse(QPointF(32, 36), 22, 20); p.drawEllipse(QPointF(32, 36), 14, 12); p.setPen(accent); QPainterPath c; c.moveTo(18, 18); c.quadTo(32, 2, 46, 18); p.drawPath(c); }
  else if (t == "signet") { p.drawEllipse(QPointF(32, 38), 18, 18); p.setBrush(ink); p.drawRoundedRect(QRectF(19, 8, 26, 16), 4, 4); }
  else {
    if (!record) return QPixmap();  // asked "is there a drawing?": no
    if (!missingIcons().contains(qs(type))) missingIcons() << qs(type);
    p.setFont(QFont("Helvetica", 28, QFont::Bold));
    p.drawText(QRectF(0, 0, 64, 64), Qt::AlignCenter, qs(type.substr(0, 1)).toUpper());
  }
  return pm;
}

/** Top-view drawing of a real gem template: outline + crown facet edges (Matrix-style shape picker). */
QIcon gemThumb(const std::string& shape, const std::string& cut) {
  static std::map<std::string, QIcon> cache;
  std::string key = shape + "|" + cut;
  if (auto it = cache.find(key); it != cache.end()) return it->second;
  const GemShape& gs = gemShape(shape);
  auto [L, W] = gs.presets[gs.presets.size() / 2];
  GemSpec spec;
  spec.cut = resolveCut(cut, shape);
  spec.shape = shape;
  spec.L = L; spec.W = W;
  spec.depth = cutStyle(spec.cut).faceted && (spec.cut == "brilliant" || spec.cut == "step") ? gs.depth : cutStyle(spec.cut).depth;
  if (spec.cut == "briolette") { spec.depth = 100; }
  const GemTemplate& t = gemTemplate(spec);
  QPixmap pm(72, 72);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  double s = 58 / std::max(L, W);
  const bool side = spec.cut == "briolette";  // drop: show from the side
  auto P = [&](uint32_t i) { return QPointF(36 + t.mesh.pos[i * 3] * s, 36 - t.mesh.pos[i * 3 + (side ? 1 : 1)] * s); };
  QPolygonF outline;
  for (auto& q : t.outline) outline << QPointF(36 + q.x * s, 36 - q.y * s);
  QLinearGradient g(0, 0, 72, 72);
  g.setColorAt(0, QColor(236, 242, 252));
  g.setColorAt(1, QColor(150, 175, 215));
  p.setBrush(g);
  p.setPen(QPen(QColor(250, 250, 255), 1.4));
  p.drawPolygon(outline);
  p.setPen(QPen(QColor(55, 80, 130, 230), 1.1));
  // facet junctions on the crown side only: the triangulation inside a facet is not a cut line
  std::set<std::pair<uint32_t, uint32_t>> facetLines, drawn;
  for (size_t k = 0; k + 1 < t.edges.size(); k += 2) facetLines.insert({t.edges[k], t.edges[k + 1]});
  for (size_t k = 0; k < t.mesh.tri.size(); k += 3) {
    auto a = t.mesh.tri[k], b = t.mesh.tri[k + 1], c = t.mesh.tri[k + 2];
    double nz = (t.mesh.pos[b * 3] - t.mesh.pos[a * 3]) * (t.mesh.pos[c * 3 + 1] - t.mesh.pos[a * 3 + 1]) - (t.mesh.pos[b * 3 + 1] - t.mesh.pos[a * 3 + 1]) * (t.mesh.pos[c * 3] - t.mesh.pos[a * 3]);
    if (nz <= 0) continue;  // crown-facing triangles only
    for (auto [u, v] : {std::pair{a, b}, std::pair{b, c}, std::pair{c, a}}) {
      std::pair e{std::min(u, v), std::max(u, v)};
      if (facetLines.count(e) && drawn.insert(e).second) p.drawLine(P(u), P(v));
    }
  }
  return cache[key] = QIcon(pm);
}


static QPixmap toolPixmap(const QString& name, QColor ink, bool record);
QIcon toolIcon(const QString& name) {
  static QMap<QString, QIcon> cache;
  if (cache.contains(name)) return cache[name];
  toolPixmap(name, iconInk(), true);
  return cache[name] = inkIcon([name](int side, QColor ink) { return scaled64(toolPixmap(name, ink, false), side); });
}
static QPixmap toolPixmap(const QString& name, QColor ink, bool record) {
  QPixmap pm(64, 64);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QPen pen(ink, 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  QPen acc(QColor(122, 162, 232), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  p.setPen(pen);
  if (name == "select") { QPolygonF a{{18, 8}, {18, 50}, {29, 40}, {37, 56}, {44, 52}, {36, 37}, {50, 36}}; p.setBrush(ink); p.drawPolygon(a); }
  else if (name == "polyline") { p.setPen(acc); p.drawPolyline(QPolygonF{{8, 52}, {22, 14}, {40, 40}, {56, 10}}); }
  else if (name == "union") { p.setBrush(QColor(122, 162, 232, 120)); p.drawEllipse(QPointF(24, 32), 16, 16); p.drawEllipse(QPointF(40, 32), 16, 16); }
  else if (name == "difference") { p.setBrush(QColor(122, 162, 232, 120)); p.drawEllipse(QPointF(24, 32), 16, 16); p.setBrush(QColor(40, 40, 40)); p.drawEllipse(QPointF(40, 32), 16, 16); }
  else if (name == "intersection") { QPainterPath a, b; a.addEllipse(QPointF(24, 32), 16, 16); b.addEllipse(QPointF(40, 32), 16, 16); p.drawPath(a); p.drawPath(b); p.fillPath(a.intersected(b), QColor(122, 162, 232, 160)); }
  else if (name == "gumball") { p.setPen(QPen(QColor(240, 80, 80), 4)); p.drawLine(32, 32, 58, 32); p.setPen(QPen(QColor(100, 220, 90), 4)); p.drawLine(32, 32, 32, 6); p.setPen(QPen(QColor(90, 140, 255), 4)); p.drawLine(32, 32, 14, 50); }
  else if (name == "library") { p.setPen(acc); for (int i = 0; i < 4; i++) { QPointF c(18 + (i % 2) * 28, 18 + (i / 2) * 28); p.drawEllipse(c, 10, 10); } }
  else if (name == "place") { p.drawEllipse(QRectF(6, 34, 52, 22)); p.setPen(acc); QPolygonF g{{22, 22}, {26, 14}, {38, 14}, {42, 22}, {32, 36}}; p.drawPolygon(g); }
  else { if (record && !missingIcons().contains(name)) missingIcons() << name; p.setFont(QFont("Helvetica", 26, QFont::Bold)); p.drawText(QRectF(0, 0, 64, 64), Qt::AlignCenter, name.left(2)); }
  return pm;
}

QIcon svgIcon(const QString& name, const QColor& asked, bool onView) {
  static QMap<QString, QIcon> cache;
  // interface glyphs asked for in light grey (made for the dark look) turn dark grey in the light look, or they
  // vanish against light panels
  QColor color = asked;
  if (!onView && color.isValid() && color.hslSaturation() < 40 && color.lightness() > 170 && prefs::lightTheme()) color = QColor(58, 58, 64);
  const QString key = name + (color.isValid() ? color.name() : QString("ink"));
  if (cache.contains(key)) return cache[key];
  QFile f(":/icons/" + name + ".svg");
  if (!f.open(QIODevice::ReadOnly)) return cache[key] = toolIcon(name);
  QByteArray svg = f.readAll();
  if (!color.isValid())  // the theme's ink, drawn when shown
    return cache[key] = inkIcon([svg](int side, QColor ink) {
      QByteArray s = svg;
      s.replace("currentColor", ink.name().toUtf8());
      QSvgRenderer r(s);
      QPixmap pm(side, side);
      pm.fill(Qt::transparent);
      QPainter p(&pm);
      p.setRenderHint(QPainter::Antialiasing);
      r.render(&p, QRectF(0, 0, side, side));
      return pm;
    });
  svg.replace("currentColor", color.name().toUtf8());
  QSvgRenderer r(svg);
  QIcon icon;
  for (int sz : {16, 24, 32, 48, 64}) {
    QPixmap pm(sz, sz);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    r.render(&p, QRectF(0, 0, sz, sz));
    icon.addPixmap(pm);
  }
  return cache[key] = icon;
}

static const std::map<std::string, const char*>& svgNames() {
  static const std::map<std::string, const char*> svg = {
      {"select", "pointer"}, {"drawnCurve", "vector-spline"}, {"polyline", "vector-triangle"}, {"line", "line"}, {"circle", "circle"}, {"ellipse", "oval"},
      {"rectangle", "rectangle"}, {"polygon", "hexagon"}, {"arc", "circle-half-2"}, {"offsetCurve", "border-outer"}, {"curveOnObject", "route-2"},
      {"extrude", "cube-plus"}, {"revolve", "rotate-3d"}, {"loft", "cone-2"}, {"pipe", "vector-bezier"}, {"sphere", "sphere"}, {"box", "cube"},
      {"cylinder", "cylinder"}, {"torus", "circle-dot"}, {"text", "typography"}, {"textOnCurve", "typography"}, {"union", "layers-union"}, {"difference", "layers-subtract"},
      {"intersection", "layers-intersect"}, {"boolean", "layers-difference"}, {"transform", "arrows-move"}, {"mirror", "flip-vertical"},
      {"polarArray", "rotate-360"}, {"linearArray", "dimensions"}, {"twist", "spiral"}, {"taper", "triangle"}, {"bend", "arrow-bear-right"},
      {"flowCurve", "wave-sine"}, {"measure", "ruler-measure"}, {"angle", "angle"}, {"dimLinear", "dim-linear"}, {"dimAngle", "dim-angle"}, {"dimRadius", "dim-radius"}, {"dimDiameter", "dim-diameter"}, {"dimText", "dim-text"}, {"dimension", "dim-linear"}, {"meshRepair", "mesh-repair"}, {"shear", "shear"}, {"centerObjects", "center-objects"}, {"mirrorCutter", "mirror-cutter"}, {"cutToRail", "cut-to-rail"}, {"ringResizer", "ring-resizer"}, {"objectsOnSurface", "object-surface"}, {"cone", "cone-2"}, {"filletCorners", "fillet-corners"}, {"blendCurves", "blend-curves"}, {"curveFrom2Views", "curve-2views"}, {"projectCurve", "project-curve"}, {"changeSeam", "change-seam"}, {"rebuildCurve", "rebuild-curve"}, {"flipCurve", "flip-curve"}, {"meshReduce", "mesh-reduce"}, {"meshSmooth", "sphere"}, {"meshCheck", "mesh-check"}, {"sprue", "sprue"}, {"ringSupport", "ring-support"}, {"length", "curve-length"}, {"areaVolume", "box-model"}, {"render", "camera"}, {"thickness", "ruler-2"}, {"clash", "target"}, {"production", "clipboard-list"}, {"jobDetails", "id-badge"}, {"gemMap", "gem-map"}, {"thicknessMap", "thickness-map"}, {"smartFlow", "wave-sine"}, {"techReport", "file-certificate"},
      {"gemReport", "report"}, {"metalWeights", "report-analytics"}, {"new", "file-plus"}, {"open", "folder-open"}, {"save", "device-floppy"},
      {"undo", "arrow-back-up"}, {"redo", "arrow-forward-up"}, {"search", "search"}, {"export", "file-export"}, {"import", "file-import"},
      {"image", "camera"}, {"layers", "stack-2"}, {"library", "diamonds"}, {"gem", "diamond"}, {"fourViews", "layout-grid"}, {"oneView", "app-window"},
      {"frame", "focus-centered"}, {"gumball", "arrows-move"}, {"duplicate", "copy"}, {"delete", "trash"}, {"milgrain", "grain"}, {"rope", "ripple"},
      {"objectsOnCurve", "playlist-add"}, {"scoop", "droplet"}, {"material", "palette"}, {"studio", "bulb"}, {"clay", "shape"}, {"ghosted", "layers-intersect"}, {"wireframe", "cube"}, {"templates", "artboard"},
      {"outsideRail", "circles"}, {"gemOffsetCurve", "circle-dashed"}, {"gemsBetweenCurves", "ease-in-out"}, {"prongsOnSurface", "needle"},
      {"pearlCup", "sphere-plus"}, {"rotate", "rotate"},
      // step types whose name differs from their command
      {"importedMesh", "file-import"}, {"outsideRingRail", "circles"}, {"gemFromScan", "diamond"},
  };
  return svg;
}

/** The rendered icon for a command or step type, if Facet --icons made one (aliases for types named differently). */
static QIcon renderedIcon(const std::string& key) {
  static const std::map<std::string, std::string> alias{{"outsideRingRail", "outsideRail"}, {"linearArray", "dimensions"}, {"flowCurve", "wave-sine"},
                                                        {"gemFromScan", "customGem"}, {"importedMesh", ""}, {"spline", "drawnCurve"}, {"boolean", "difference"}};
  std::string k = key;
  if (auto it = alias.find(key); it != alias.end()) k = it->second;
  static std::map<std::string, QIcon> cache;
  if (auto it = cache.find(k); it != cache.end()) return it->second;
  const QString f = ":/icons3d/" + QString::fromStdString(k) + ".png";
  return cache[k] = QFile::exists(f) ? QIcon(f) : QIcon();
}

QIcon commandIcon(const std::string& k) {
  if (QIcon d = drawnIcon(k); !d.isNull()) return d;  // one drawn family for every command
  if (QIcon r = renderedIcon(k); !r.isNull()) return r;
  const auto& svg = svgNames();
  if (auto it = svg.find(k); it != svg.end()) return svgIcon(it->second);
  return builderIcon(k);
}
