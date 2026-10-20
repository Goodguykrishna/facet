#pragma once

#include <QJsonObject>
#include <QString>

/** Persistent, renderer-neutral settings stored inside a .facet design.
    The interactive RHI viewport may preview these values; a production backend
    can consume the same contract without coupling the document to Qt widgets. */
struct RenderSettings {
  int width = 1920;
  int height = 1080;
  int samples = 64;
  bool denoise = true;
  double exposure = 0.0;
  QString preset = "White Studio";
  QString outputFormat = "PNG";

  // Turntable camera expressed in the same orbit terms as the interactive view.
  double yaw = -60.0;
  double pitch = 18.0;
  double distance = 70.0;
  double targetX = 0.0;
  double targetY = 0.0;
  double targetZ = 4.0;
  double focalLength = 50.0;

  QJsonObject toJson() const;
  static RenderSettings fromJson(const QJsonObject& object);
};
