// Drawn icons (no image assets to ship) and real-geometry gem thumbnails.
#pragma once
#include <QColor>
#include <QIcon>
#include <QString>
#include <string>

QIcon builderIcon(const std::string& type);
QIcon gemThumb(const std::string& shape, const std::string& cut);
QIcon toolIcon(const QString& name);
/** Tabler (MIT) line icon from the app resources, recoloured for the dark theme. */
QIcon svgIcon(const QString& name, const QColor& color = QColor(214, 214, 214));
/** Best icon for a command / builder: Tabler where one fits, our own drawn jewellery icons otherwise. */
QIcon commandIcon(const std::string& key);
