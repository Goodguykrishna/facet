// Blender's interface pieces that Qt has no widget for: the 3D view's navigation gizmo, the toolbar column, the
// view-name overlay, the N sidebar with vertical tabs, collapsible panels, and the four shading icons.
#pragma once
#include <QIcon>
#include <QLabel>
#include <QWidget>
#include <functional>
#include <vector>

class Viewport;
class QToolButton;
class QButtonGroup;
class QTabBar;
class QStackedWidget;
class QVBoxLayout;

/** Top right of a 3D view: the axis ball (click an axis to look along it, drag to orbit) and zoom / pan / view buttons. */
class NavGizmo : public QWidget {
  Q_OBJECT
 public:
  explicit NavGizmo(Viewport* v, QWidget* parent = nullptr);
  QSize sizeHint() const override;

 protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  void leaveEvent(QEvent*) override;

 private:
  struct Dot { QPointF at; QColor colour; QString label; bool positive; float depth; int axis; };
  std::vector<Dot> dots() const;
  QRectF ball() const;
  QRectF button(int i) const;  // 0 zoom, 1 pan, 2 perspective / orthographic, 3 frame all
  Viewport* view_;
  int hot_ = -1, drag_ = -1;   // dot or button under the mouse; what a drag works (10 = orbit)
  QPointF last_;
  bool moved_ = false;
};

/** Blender's toolbar: one column of tool icons floating at the view's left, the active one blue, gaps between groups. */
class ToolStrip : public QWidget {
  Q_OBJECT
 public:
  struct Tool { QString id, label, icon, tip; std::function<void()> run; bool groupStart = false; };
  explicit ToolStrip(const std::vector<Tool>& tools, QWidget* parent = nullptr);
  void setActive(const QString& id);  // highlight without running it
  QString active() const;

 private:
  QButtonGroup* group_;
};

/** Top left of a 3D view: "User Perspective" and "(design) | object". */
class ViewInfo : public QLabel {
 public:
  explicit ViewInfo(QWidget* parent = nullptr);
  void set(const QString& view, const QString& context);
};

/** Blender's collapsible panel: a rounded box whose header (chevron + title) folds it. */
class FoldPanel : public QWidget {
  Q_OBJECT
 public:
  FoldPanel(const QString& title, QWidget* body, bool open = true, QWidget* parent = nullptr);
  bool isOpen() const;

 private:
  QToolButton* head_;
  QWidget* body_;
};

/** The N sidebar: pages chosen by vertical tabs along its right edge (Item, Tool, View, then the jewellery tools). */
class SideBar : public QWidget {
  Q_OBJECT
 public:
  explicit SideBar(QWidget* parent = nullptr);
  /** A page; returns its layout to add FoldPanels to (they stack at the top). */
  QVBoxLayout* addPage(const QString& tab);
  void setCurrent(const QString& tab);
  QString current() const;
  QSize sizeHint() const override { return {260, 400}; }

 private:
  QTabBar* tabs_;
  QStackedWidget* stack_;
};

/** Top centre of a 3D view while a command needs you: what to do now, and Done / Cancel (or the commands that
    would make what it needs). Hidden when nothing is asked. */
class CommandBanner : public QWidget {
  Q_OBJECT
 public:
  explicit CommandBanner(QWidget* parent = nullptr);
  void show(const QString& html, const std::vector<std::pair<QString, std::function<void()>>>& buttons);
  QSize sizeHint() const override;

 private:
  QLabel* text_;
  class QHBoxLayout* buttons_;
};

/** Blender's four shading buttons: 0 wireframe, 1 solid, 2 material preview, 3 rendered. */
QIcon shadingIcon(int kind);
