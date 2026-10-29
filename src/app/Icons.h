// Drawn icons (no image assets to ship) and real-geometry gem thumbnails.
#pragma once
#include <QComboBox>
#include <QList>
#include <QPair>
#include <QVariant>
#include <QColor>
#include <QIcon>
#include <QString>
#include <string>

QIcon builderIcon(const std::string& type);
QIcon gemThumb(const std::string& shape, const std::string& cut);
QIcon toolIcon(const QString& name);
/** Icons that had no drawing and fell back to letters (the self-test fails on any). */
QStringList& missingIcons();
/** Tabler (MIT) line icon from the app resources, recoloured for the dark theme. */
/** color left out: the theme's ink (follows Appearance). */
/** onView: drawn over the 3D view (dark in both looks), so the colour is kept in the light look too. */
QIcon svgIcon(const QString& name, const QColor& color = QColor(), bool onView = false);
QColor iconInk();
/** Best icon for a command / builder: Tabler where one fits, our own drawn jewellery icons otherwise. */
QIcon commandIcon(const std::string& key);

// Replace a combo's items without clear(): only changed rows are touched (clearing a list makes
// macOS accessibility clients query rows that just vanished, and flickers).
inline void syncCombo(QComboBox* c, const QList<QPair<QString, QVariant>>& items) {
  while (c->count() > items.size()) c->removeItem(c->count() - 1);
  for (int i = 0; i < items.size(); i++) {
    if (i < c->count()) {
      if (c->itemText(i) != items[i].first) c->setItemText(i, items[i].first);
      c->setItemData(i, items[i].second);
    } else c->addItem(items[i].first, items[i].second);
  }
}
