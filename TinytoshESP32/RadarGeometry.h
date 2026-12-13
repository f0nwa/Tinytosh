#ifndef RADAR_GEOMETRY_H
#define RADAR_GEOMETRY_H

#include <cmath>

namespace RadarGeometry {

inline float normalizeDeltaLonDeg(float originLon, float targetLon) {
  float dLon = std::fmod(targetLon - originLon + 180.0f, 360.0f);
  if (dLon < 0.0f) dLon += 360.0f;
  return dLon - 180.0f;
}

inline void computeRadarOffsetKm(
    float originLat,
    float originLon,
    float targetLat,
    float targetLon,
    float cosLat,
    float kmPerDegree,
    float& outNorthKm,
    float& outEastKm) {
  outNorthKm = (targetLat - originLat) * kmPerDegree;
  outEastKm = normalizeDeltaLonDeg(originLon, targetLon) * kmPerDegree * cosLat;
}

inline bool isInsideRadarView(float northKm, float eastKm, float halfHeightKm, float halfWidthKm) {
  return std::fabs(northKm) <= halfHeightKm && std::fabs(eastKm) <= halfWidthKm;
}

}  // namespace RadarGeometry

#endif
