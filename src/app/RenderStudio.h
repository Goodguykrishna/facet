// The Render workspace (KeyShot's layout, in Facet's look): the top bar stays, everything under it becomes a photo
// studio. Library on the left (metals, stones, finishes, environments, favourites: click one to apply it), the live
// path-traced view in the centre (the camera you see is the camera that renders), the Project panel on the right
// (Scene, Material, Environment, Lighting, Camera, Image), saved cameras and the Render button along the bottom.
// Every choice is a render/* setting, so the live view, F12 and the Render Output window all agree.
#pragma once
#include <QWidget>

class Document;
class Viewport;
class SideBar;
class QComboBox;
class QSlider;
class QLabel;
class QListWidget;
class QTreeWidget;
class QSpinBox;
class QHBoxLayout;
class QCheckBox;
class FrameGuides;

class RenderStudio : public QWidget {
  Q_OBJECT
 public:
  explicit RenderStudio(Document* doc, QWidget* parent = nullptr);
  Viewport* view() const { return view_; }
  /** Entering the workspace: the first time the studio's camera starts where `from` looks; the live render starts. */
  void activate(Viewport* from);
  void deactivate();  // leaving: the live render stops (nothing traces in the background)
  /** For tests and the Library: apply a library item ("metal:gold18y", "stone:ruby", "finish:satin", "env:1"). */
  bool apply(const QString& item);
  void saveCamera(const QString& name);
  bool recallCamera(const QString& name);
  QStringList cameraNames() const;
  void setLensMM(double mm);
  /** KeyShot's Studios: the whole look (materials, environment, lighting, output) and the camera under one name. */
  void saveStudio(const QString& name);
  bool applyStudio(const QString& name);
  QStringList studioNames() const;
  double lensMM() const;

 signals:
  void renderRequested();      // Render (F12): the final picture in the Render Output window
  void batchRequested();       // the four standard views
  void turntableRequested();   // a full turn as frames
  void outputRequested();      // open the Render Output window without starting

 private:
  QWidget* buildToolbar();
  QWidget* buildLibrary();
  QWidget* buildProject();
  QWidget* buildBottom();
  void fillLibrary();
  void refreshScene();
  void refreshCameras();
  void syncControls();  // controls show the current render/* settings
  void changed();       // a setting changed: the live view starts again with it
  void refreshStatus();

  Document* doc_;
  Viewport* view_;
  FrameGuides* guides_;
  bool started_ = false, syncing_ = false;
  // library
  QComboBox* libKind_;
  QListWidget* lib_;
  class QLineEdit* libSearch_;
  class QTabBar* libTabs_;
  // project panel
  SideBar* project_;
  QTreeWidget* scene_;
  QComboBox *metal_, *finish_, *stone_, *envBox_, *rigBox_, *sizeBox_, *quality_, *preview_, *format_;
  QSlider *rough_, *exposure_, *bounces_, *lens_, *envRot_;
  QLabel *roughVal_, *exposureVal_, *bouncesVal_, *lensVal_, *stoneInfo_, *status_, *resLabel_;
  QSpinBox *width_, *height_;
  QListWidget* cams_;
  QListWidget* studios_;
  void refreshStudios();
  QHBoxLayout* camStrip_;
  QCheckBox *thirds_, *frame_;
};
