// Areas (after Blender): the centre of the window is a tree of 3D views. Any area splits side by side or top and
// bottom, joins back into its neighbour, or is maximised; the layout is saved as JSON with the workspace.
#pragma once
#include <QFrame>
#include <QJsonObject>
#include <functional>
#include <vector>

class Viewport;
class QToolButton;
class QSplitter;
class QVBoxLayout;
class QMenu;
class QHBoxLayout;

class ViewArea : public QFrame {
  Q_OBJECT
 public:
  explicit ViewArea(Viewport* v, QWidget* parent = nullptr);
  Viewport* view() const { return view_; }
  void setActive(bool on);
  void refreshTitle();  // after the view kind changed elsewhere
  /** One area alone: its header moves into the window's prompt row (the same menu), giving the view that height. */
  void setHeaderShown(bool on);
  QMenu* menu() const;
  QString title() const;
  /** Blender's 3D-view header: the window adds its mode, menus, snapping and shading controls here. */
  QHBoxLayout* headerBar() const { return bar_; }
  /** A widget floating over the view in one corner (toolbar, navigation gizmo, view name), kept there on resize. */
  void addOverlay(QWidget* w, Qt::Alignment corner, QPoint margin);
  /** The N sidebar: a panel at the view's right edge, inside the area. */
  void setSidebar(QWidget* w);
  void relayoutOverlays();  // after an overlay changed its size (the command banner)
  QWidget* sidebar() const { return sidebar_; }

 signals:
  void splitRequested(ViewArea* area, Qt::Orientation o);
  void closeRequested(ViewArea* area);
  void maximizeRequested(ViewArea* area);
  void titleChanged(ViewArea* area);

 protected:
  bool eventFilter(QObject* o, QEvent* e) override;
  void resizeEvent(QResizeEvent* e) override;

 private:
  void placeOverlays();
  Viewport* view_;
  QToolButton* title_;
  QWidget* head_;
  QHBoxLayout* bar_ = nullptr;
  QHBoxLayout* body_ = nullptr;
  QWidget* sidebar_ = nullptr;
  QWidget* grip_ = nullptr;  // the sidebar's draggable edge
  struct Overlay { QWidget* w; Qt::Alignment corner; QPoint margin; };
  std::vector<Overlay> overlays_;
};

class AreaHost : public QWidget {
  Q_OBJECT
 public:
  using MakeView = std::function<Viewport*()>;          // a new, wired 3D view
  using RetireView = std::function<void(Viewport*)>;    // a view about to be deleted
  AreaHost(MakeView make, RetireView retire, QWidget* parent = nullptr);

  /** A new area beside `a` (Qt::Horizontal = side by side), showing the same kind of view; space shared evenly. */
  ViewArea* split(ViewArea* a, Qt::Orientation o);
  /** Join `a` into its neighbour. The last area stays. */
  bool close(ViewArea* a);
  /** Show only `a` (nullptr: show all again). */
  void maximize(ViewArea* a);
  ViewArea* maximized() const { return maximized_; }
  /** Every area, in reading order (left to right, top to bottom). */
  std::vector<ViewArea*> areas() const;
  ViewArea* areaOf(const Viewport* v) const;

  QJsonObject save() const;
  /** Rebuild from a saved layout; existing views are reused in order, extra ones made or retired. */
  void load(const QJsonObject& layout);
  /** Built-in layouts: "single" (one perspective), "four" (Top, Perspective / Front, Right), "pair" (Perspective | Top). */
  static QJsonObject preset(const QString& name);

 signals:
  void changed();  // areas added, removed or rearranged
  void titleChanged(ViewArea* area);
  void areaMade(ViewArea* area);  // a new area: the window fills in its header, overlays and sidebar

 private:
  ViewArea* makeArea(Viewport* v);
  QWidget* build(const QJsonObject& node, std::vector<Viewport*>& pool);
  void replace(QWidget* old, QWidget* now);  // put `now` where `old` sits (root or splitter slot)
  QWidget* root() const;

  MakeView make_;
  RetireView retire_;
  QVBoxLayout* layout_;
  ViewArea* maximized_ = nullptr;
};
