#include "LayersPanel.h"

#include <QColorDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <set>
#include <QPainter>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "Document.h"
#include "Icons.h"

static QIcon swatch(QColor c) {
  QPixmap pm(16, 16);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.setBrush(c);
  p.setPen(QColor(20, 20, 20));
  p.drawRoundedRect(QRectF(1, 1, 14, 14), 3, 3);
  return QIcon(pm);
}

LayersPanel::LayersPanel(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
  auto* v = new QVBoxLayout(this);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(4);
  tree_ = new QTreeWidget;
  tree_->setColumnCount(4);
  tree_->setHeaderLabels({"Layer", "", "", ""});
  tree_->header()->setStretchLastSection(false);
  tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  for (int c = 1; c < 4; c++) tree_->setColumnWidth(c, 26);
  tree_->setRootIsDecorated(false);
  tree_->setEditTriggers(QAbstractItemView::DoubleClicked);
  v->addWidget(tree_);
  auto* row = new QHBoxLayout;
  row->setContentsMargins(6, 0, 6, 6);
  auto* add = new QPushButton("New");
  auto* del = new QPushButton("Delete");
  auto* assign = new QPushButton("Move Here");  // short: the panel column is 250 px by default
  del->setToolTip("Delete the highlighted layer: its objects go back to their default layer");
  assign->setToolTip("Put the selected object on the highlighted layer");
  row->addWidget(add);
  row->addWidget(del);
  row->addWidget(assign, 1);
  v->addLayout(row);

  auto current = [this]() -> QString {  // highlighted layer, or the current one, or the first
    if (!tree_->currentItem())
      for (int i = 0; i < tree_->topLevelItemCount(); i++)
        if (tree_->topLevelItem(i)->data(0, Qt::UserRole).toString() == doc_->currentLayer() || i + 1 == tree_->topLevelItemCount()) { tree_->setCurrentItem(tree_->topLevelItem(doc_->currentLayer().isEmpty() ? 0 : i)); break; }
    auto* it = tree_->currentItem();
    return it ? it->data(0, Qt::UserRole).toString() : QString();
  };
  connect(add, &QPushButton::clicked, this, [this] {
    bool ok = false;
    QString name = QInputDialog::getText(this, "New layer", "Name", QLineEdit::Normal, "Layer", &ok);
    if (ok && !name.isEmpty()) doc_->addLayer(name, QColor::fromHsv(int(doc_->layers().size()) * 47 % 360, 150, 220));
  });
  connect(del, &QPushButton::clicked, this, [this, current] { if (!current().isEmpty()) doc_->removeLayer(current()); });
  connect(assign, &QPushButton::clicked, this, [this, current] { if (!current().isEmpty()) for (auto& id : doc_->selection()) doc_->assignLayer(id, current()); });
  connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it, int col) {
    QString id = it->data(0, Qt::UserRole).toString();
    for (auto l : doc_->layers()) {
      if (l.id != id) continue;
      if (col == 1) { l.visible = !l.visible; doc_->updateLayer(id, l); }
      if (col == 2) { l.locked = !l.locked; doc_->updateLayer(id, l); }
      if (col == 3) doc_->setCurrentLayer(doc_->currentLayer() == id ? QString() : id);
      if (col == 0 && tree_->visualItemRect(it).left() + 22 > tree_->viewport()->mapFromGlobal(QCursor::pos()).x()) {
        QColor c = QColorDialog::getColor(l.color, this, "Layer colour");
        if (c.isValid()) { l.color = c; doc_->updateLayer(id, l); }
      }
      break;
    }
  });
  connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* it, int col) {
    if (refreshing_) return;
    if (col != 0) return;
    QString id = it->data(0, Qt::UserRole).toString();
    for (auto l : doc_->layers()) if (l.id == id && l.name != it->text(0)) { l.name = it->text(0); doc_->updateLayer(id, l); }
  });
  // MatrixGold: right-click a layer to pick everything on it
  tree_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(tree_, &QWidget::customContextMenuRequested, this, [this](QPoint pt) {
    auto* it = tree_->itemAt(pt);
    if (!it) return;
    tree_->setCurrentItem(it);
    const QString id = it->data(0, Qt::UserRole).toString();
    QMenu m;
    m.addAction("Select Objects on Layer", this, [this, id] { selectLayer(id); });
    m.addAction("Make Current", this, [this, id] { doc_->setCurrentLayer(id); });
    m.addAction("Move Selection Here", this, [this, id] { for (auto& n : doc_->selection()) doc_->assignLayer(n, id); })->setEnabled(!doc_->selection().isEmpty());
    m.addSeparator();
    m.addAction("Colour…", this, [this, id] {
      for (auto l : doc_->layers())
        if (l.id == id) { QColor c = QColorDialog::getColor(l.color, this, "Layer colour"); if (c.isValid()) { l.color = c; doc_->updateLayer(id, l); } }
    });
    m.addAction("Rename", this, [this, it] { tree_->editItem(it, 0); });
    m.exec(tree_->viewport()->mapToGlobal(pt));
  });
  connect(doc_, &Document::layersChanged, this, &LayersPanel::refresh);
  refresh();
}

void LayersPanel::refresh() {
  refreshing_ = true;  // guard, not QSignalBlocker (that leaves Qt's accessibility cache stale)
  // keep a row highlighted (the current layer by default) so Delete / Move always have a target
  const QString keep = tree_->currentItem() ? tree_->currentItem()->data(0, Qt::UserRole).toString() : doc_->currentLayer();
  // reuse rows (wiping the tree makes macOS accessibility query rows that are gone)
  const int nl = int(doc_->layers().size());
  while (tree_->topLevelItemCount() > nl) delete tree_->takeTopLevelItem(tree_->topLevelItemCount() - 1);
  while (tree_->topLevelItemCount() < nl) new QTreeWidgetItem(tree_);
  QTreeWidgetItem* highlight = nullptr;
  int row = 0;
  for (auto& l : doc_->layers()) {
    auto* it = tree_->topLevelItem(row++);
    if (l.id == keep) highlight = it;
    it->setIcon(0, swatch(l.color));
    it->setText(0, l.name);
    it->setData(0, Qt::UserRole, l.id);
    it->setFlags(it->flags() | Qt::ItemIsEditable);
    const QColor on, off(110, 110, 118), gold(240, 200, 90);  // on: the theme's ink
    it->setIcon(1, svgIcon(l.visible ? "eye" : "eye-off", l.visible ? on : off));
    it->setToolTip(1, l.visible ? "Hide layer" : "Show layer");
    it->setIcon(2, svgIcon(l.locked ? "lock" : "lock-open", l.locked ? on : off));
    it->setToolTip(2, l.locked ? "Unlock" : "Lock (can't be picked)");
    it->setIcon(3, doc_->currentLayer() == l.id ? svgIcon("star-filled", gold) : svgIcon("star", off));
    it->setToolTip(3, "Current layer: new objects go here");
    for (int c = 1; c < 4; c++) it->setTextAlignment(c, Qt::AlignCenter);
  }
  if (tree_->isVisible()) tree_->setCurrentItem(highlight ? highlight : tree_->topLevelItem(0));  // hidden: macOS accessibility trips over it
  refreshing_ = false;
}

int LayersPanel::selectLayer(const QString& id) {
  // the objects you can see in the view (curves eaten by a later step have no part of their own)
  std::set<std::string> shown;
  for (auto& part : doc_->result().parts) shown.insert(part.nodeId);
  QStringList ids;
  for (auto& n : doc_->nodes())
    if (n.visible && shown.count(n.id) && doc_->layerOf(n) == id && !doc_->isLocked(QString::fromStdString(n.id))) ids << QString::fromStdString(n.id);
  doc_->setSelection(ids);
  return int(ids.size());
}
