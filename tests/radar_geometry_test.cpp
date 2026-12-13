#include <cassert>
#include <cmath>
#include <iostream>

#include "RadarGeometry.h"

static bool approxEqual(float a, float b, float eps = 0.01f) {
  return std::fabs(a - b) <= eps;
}

static void testNormalizeDeltaLon() {
  assert(approxEqual(RadarGeometry::normalizeDeltaLonDeg(179.9f, -179.9f), 0.2f));
  assert(approxEqual(RadarGeometry::normalizeDeltaLonDeg(-179.9f, 179.9f), -0.2f));
  assert(approxEqual(RadarGeometry::normalizeDeltaLonDeg(179.9f, 179.7f), -0.2f));
  assert(approxEqual(RadarGeometry::normalizeDeltaLonDeg(37.6f, 37.6f), 0.0f));
  assert(approxEqual(RadarGeometry::normalizeDeltaLonDeg(-10.0f, 10.0f), 20.0f));
}

static void testAntimeridianRadarVisibility() {
  const float originLat = 51.0f;
  const float originLon = 179.9f;
  const float cosLat = std::cos(originLat * 3.14159265f / 180.0f);
  const float kmPerDeg = 111.32f;
  const float radiusKm = 30.0f * 1.852f;
  const float halfHeightKm = radiusKm / std::sqrt(5.0f);
  const float halfWidthKm = halfHeightKm * 2.0f;

  // Aircraft just across the antimeridian to the east (179.9W == -179.9).
  float northKm = 0.0f;
  float eastKm = 0.0f;
  RadarGeometry::computeRadarOffsetKm(
      originLat, originLon, 51.0f, -179.9f, cosLat, kmPerDeg, northKm, eastKm);

  assert(approxEqual(northKm, 0.0f, 0.01f));
  assert(eastKm > 13.5f && eastKm < 14.5f);
  assert(RadarGeometry::isInsideRadarView(northKm, eastKm, halfHeightKm, halfWidthKm));

  // Symmetric case: observer on -179.9, aircraft on +179.9 (to the west).
  RadarGeometry::computeRadarOffsetKm(
      originLat, -179.9f, 51.0f, 179.9f, cosLat, kmPerDeg, northKm, eastKm);
  assert(eastKm < -13.5f && eastKm > -14.5f);
  assert(RadarGeometry::isInsideRadarView(northKm, eastKm, halfHeightKm, halfWidthKm));
}

int main() {
  testNormalizeDeltaLon();
  testAntimeridianRadarVisibility();
  std::cout << "radar_geometry_test: PASSED\n";
  return 0;
}
