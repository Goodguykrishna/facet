#include "RenderSettings.h"

#include <algorithm>

namespace {
double number(const QJsonObject& object, const char* key, double fallback) {
  return object.contains(key) && object.value(key).isDouble() ? object.value(key).toDouble() : fallback;
}
int integer(const QJsonObject& object, const char* key, int fallback) {
  return object.contains(key) && object.value(key).isDouble() ? object.value(key).toInt() : fallback;
}
}  // namespace

QJsonObject RenderSettings::toJson() const {
  return {{"width", width},
          {"height", height},
          {"samples", samples},
          {"denoise", denoise},
          {"exposure", exposure},
          {"preset", preset},
          {"outputFormat", outputFormat},
          {"yaw", yaw},
          {"pitch", pitch},
          {"distance", distance},
          {"targetX", targetX},
          {"targetY", targetY},
          {"targetZ", targetZ},
          {"focalLength", focalLength}};
}

RenderSettings RenderSettings::fromJson(const QJsonObject& object) {
  RenderSettings settings;
  settings.width = std::clamp(integer(object, "width", settings.width), 320, 8192);
  settings.height = std::clamp(integer(object, "height", settings.height), 240, 8192);
  settings.samples = std::clamp(integer(object, "samples", settings.samples), 1, 4096);
  settings.denoise = object.contains("denoise") ? object.value("denoise").toBool(settings.denoise) : settings.denoise;
  settings.exposure = std::clamp(number(object, "exposure", settings.exposure), -16.0, 16.0);
  settings.preset = object.value("preset").toString(settings.preset);
  settings.outputFormat = object.value("outputFormat").toString(settings.outputFormat);
  settings.yaw = std::clamp(number(object, "yaw", settings.yaw), -100000.0, 100000.0);
  settings.pitch = std::clamp(number(object, "pitch", settings.pitch), -89.0, 89.0);
  settings.distance = std::clamp(number(object, "distance", settings.distance), 0.1, 100000.0);
  settings.targetX = std::clamp(number(object, "targetX", settings.targetX), -100000.0, 100000.0);
  settings.targetY = std::clamp(number(object, "targetY", settings.targetY), -100000.0, 100000.0);
  settings.targetZ = std::clamp(number(object, "targetZ", settings.targetZ), -100000.0, 100000.0);
  settings.focalLength = std::clamp(number(object, "focalLength", settings.focalLength), 10.0, 300.0);
  return settings;
}
