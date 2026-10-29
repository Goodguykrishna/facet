#include "ScrubField.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <cmath>

ScrubField::ScrubField(double min, double max, double step, QString unit, QWidget* parent)
    : QWidget(parent), min_(min), max_(max), step_(step), unit_(std::move(unit)) {
  setCursor(Qt::SizeHorCursor);
  setMinimumHeight(22);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

double ScrubField::snap(double v) const { return std::clamp(std::round(v / step_) * step_, min_, max_); }
void ScrubField::setValue(double v) { value_ = v; update(); }

QString ScrubField::text() const {
  if (format) return format(value_);
  int dec = std::max(0, int(std::ceil(-std::log10(step_) - 1e-9)));
  QString s = QString::number(value_, 'f', dec);
  if (unit_ == "°") return s + "°";
  return unit_.isEmpty() ? s : s + " " + unit_;
}

void ScrubField::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  QRectF r = rect().adjusted(0.5, 0.5, -0.5, -0.5);
  bool hover = underMouse();
  const QColor btn = palette().color(QPalette::Button);
  const bool light = btn.lightnessF() > 0.5;
  p.setPen(light ? btn.darker(130) : QColor(30, 30, 30));
  p.setBrush(light ? (hover ? btn.lighter(104) : btn.lighter(110)) : (hover ? btn.lighter(164) : btn.lighter(138)));
  p.drawRoundedRect(r, 4, 4);
  double t = (value_ - min_) / (max_ - min_);
  if (t > 0) {
    p.save();
    p.setClipRect(QRectF(r.left(), r.top(), r.width() * std::clamp(t, 0.0, 1.0), r.height()));
    p.setBrush(QColor(201, 162, 74, 110));  // Facet gold: how far along its range the value is
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(r, 4, 4);
    p.restore();
  }
  p.setPen(palette().color(QPalette::ButtonText));
  p.drawText(r, Qt::AlignCenter, text());
}

void ScrubField::mousePressEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return;
  pressed_ = true;
  dragging_ = false;
  press_ = e->position();
  start_ = value_;
}
void ScrubField::mouseMoveEvent(QMouseEvent* e) {
  if (!pressed_) return;
  double dx = e->position().x() - press_.x();
  if (!dragging_ && std::fabs(dx) < 3) return;
  dragging_ = true;
  double per = std::max(step_, (max_ - min_) / 400) * ((e->modifiers() & Qt::ShiftModifier) ? 0.1 : 1);
  double v = snap(start_ + dx * per);
  if (v != value_) { value_ = v; update(); emit changed(v, true); }
}
void ScrubField::mouseReleaseEvent(QMouseEvent*) {
  if (!pressed_) return;
  pressed_ = false;
  if (dragging_) { emit changed(value_, false); return; }
  beginEdit();
}

void ScrubField::beginEdit() {
  edit_ = new QLineEdit(QString::number(value_, 'g', 8), this);
  edit_->setGeometry(rect());
  edit_->setAlignment(Qt::AlignCenter);
  edit_->setStyleSheet("QLineEdit{background:#1f1f1f;color:white;border:1px solid #4772b3;border-radius:4px}");
  edit_->selectAll();
  edit_->show();
  edit_->setFocus();
  auto finish = [this](bool ok) {
    if (!edit_) return;
    QLineEdit* ed = edit_;
    edit_ = nullptr;
    if (ok) {
      bool good = false;
      double v = ed->text().toDouble(&good);
      if (good) { value_ = snap(v); emit changed(value_, false); }
    }
    ed->deleteLater();
    update();
  };
  connect(edit_, &QLineEdit::returnPressed, this, [finish] { finish(true); });
  connect(edit_, &QLineEdit::editingFinished, this, [finish] { finish(true); });
}
