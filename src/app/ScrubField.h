// Blender-style number field: drag left/right to scrub, click to type, Shift = fine.
#pragma once
#include <QLineEdit>
#include <QWidget>
#include <functional>

class ScrubField : public QWidget {
  Q_OBJECT
 public:
  ScrubField(double min, double max, double step, QString unit, QWidget* parent = nullptr);
  void setValue(double v);
  double value() const { return value_; }
  std::function<QString(double)> format;  // optional custom display (e.g. UK ring letters)

 signals:
  void changed(double v, bool live);  // live = mid-drag (no undo step yet)

 protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;
  QSize sizeHint() const override { return {120, 22}; }

 private:
  double snap(double v) const;
  QString text() const;
  void beginEdit();
  double min_, max_, step_, value_ = 0, start_ = 0;
  QString unit_;
  QPointF press_;
  bool dragging_ = false, pressed_ = false;
  QLineEdit* edit_ = nullptr;
};
