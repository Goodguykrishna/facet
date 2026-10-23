// Layers: colour-coded groups you can hide, lock, make current and assign objects to (Rhino/Matrix style).
#pragma once
#include <QWidget>

class Document;
class QTreeWidget;

class LayersPanel : public QWidget {
  Q_OBJECT
 public:
  explicit LayersPanel(Document* doc, QWidget* parent = nullptr);
  void refresh();
  int selectLayer(const QString& id);  // select every visible, unlocked object on it; returns how many

 private:
  Document* doc_;
  QTreeWidget* tree_;
  bool refreshing_ = false;
};
