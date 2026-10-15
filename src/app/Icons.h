// Drawn icons (no image assets to ship) and real-geometry gem thumbnails.
#pragma once
#include <QIcon>
#include <QString>
#include <string>

QIcon builderIcon(const std::string& type);
QIcon gemThumb(const std::string& shape, const std::string& cut);
QIcon toolIcon(const QString& name);
