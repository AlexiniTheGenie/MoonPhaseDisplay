#ifndef ASTRO_H
#define ASTRO_H

#include <cmath>
#include <cstdint>

namespace astro {

// Constants
constexpr double AE_TO_KM = 149597870.7;
constexpr double ECCENTRICITY = 0.016708634;    // Eccentricity of Earth's orbit
constexpr double SEMI_MAJOR_AXIS = 1.000001018; // Semi-major axis in AU
constexpr double EPSILON = 23.439292;           // Mean obliquity of Earth's axis
constexpr double EARTH_RADIUS = 6378.137;       // Earth radius in km
constexpr double MOON_RADIUS = 1738.1;          // Moon radius in km
constexpr double MOON_ORBIT_RADIUS = 384400.0;  // Average Earth-Moon distance in km

constexpr double DEG2RAD = M_PI / 180.0;
constexpr double RAD2DEG = 180.0 / M_PI;

// Data structures

struct RaDec {
    double ra;
    double dec;
};

struct AzimuthHeight {
    double azimuth;
    double height;
};

struct MoonPosition {
    double longitude;
    double latitude;
    double distance;
};

struct Libration {
    double longitude;
    double latitude;
};

struct MoonAxis {
    Libration libration;
    double axis;
};

struct SunriseSunset {
    double zenit;
    double rising;
    double setting;
    bool valid;
};

// Moonrise/moonset, meridian transit and highest altitude of a UT day.
// Times in UT hours since midnight.
struct MoonRiseSet {
    bool   hasRise;          // Rise on this UT day
    bool   hasSet;           // Set on this UT day
    bool   hasTransit;       // Meridian transit (hour angle 0) on this UT day
    bool   aboveAtStart;     // Moon above the horizon at 0:00 UT
    double riseHours;
    double setHours;
    double transitHours;
    double maxAltitude;      // Highest altitude above the rising altitude, in radians
    double maxAltitudeHours;
};

struct Vec3 {
    double x, y, z;
};

// 3x3 matrix as an array
struct Mat3 {
    double m[3][3];
};

struct MoonPhasePixel {
    uint8_t r, g, b, a;
};

// Angle normalization
double normalizeAngleDegree(double angle);
double normalizeAngleDifferenceRad(double angle);

// Julian date
double calculateJulianDate(int year, int month, int day,
                           int hour = 0, int minute = 0,
                           int second = 0, int millisecond = 0);
double calculateJulianEpoch(double jd);

// Sidereal time
double calculateSiderealTime(double jd);

// Sun position
double calculateEclipticalLength(double jd);
double calculateTrueAnomaly(double jd);
double calculateOrbitRadiusEarth(double nu);
double calculateCurrentExcentric(double jd);
double calculateEquationOfTime(double jd, bool withEarthTilt = true);

// Coordinate transformation
RaDec calculateRaDec(double eclipticalLongitude, double eclipticalLatitude);
AzimuthHeight calculateHAzFromRaDec(const RaDec& radec, double siderealTime, double latitude);
double calculateParallacticAngle(const RaDec& radec, double siderealTime, double latitude);
RaDec calculateParallax(const RaDec& objRaDec, double parallax, double direction, double latitude);

// Interpolation
double interpolate(double y1, double y2, double y3, double n);

// Sunrise/sunset
SunriseSunset calculateSunriseSunset(double jd, double latitude, double longitude);

// Solstices and equinoxes
enum class EquinoxType { Spring, Summer, Autumn, Winter };
double calculateJDOfPoint(int year, EquinoxType type);

// Perihelion/aphelion
enum class PerihelType { Perihel, Aphel };
double calculatePerihelAphel(int year, int month, PerihelType type);

// Moon
MoonPosition calculateMoon(double jd);
double calculateRisingKnotMoon(double jd);
double calculateMoonPhase(const RaDec& sunRaDec, double sunDistance,
                          const RaDec& moonRaDec, double moonDistance);
MoonAxis calculateMoonAxis(double jd, const MoonPosition& moon);
MoonRiseSet calculateMoonRiseSet(double jd, double longitude, double latitude);

// Matrix operations
Mat3 createRotationMatrix(const Vec3& axis, double angle);
Mat3 multiplyMatrix(const Mat3& m1, const Mat3& m2);
Vec3 applyMatrix(const Vec3& point, const Mat3& matrix);

// Moon phase rendering
// Renders the moon phase into an RGBA pixel buffer of size (2*radius) x (2*radius).
// moonTexture: optional pointer to a texture (RGBA, square, texSize x texSize), or nullptr.
// Returns the number of lit pixels.
int drawMoonPhase(const RaDec& sunRaDec, const RaDec& moonRaDec,
                  double moonAxisAngle, const Libration& libration,
                  double siderealTime, double latitude,
                  int radius,
                  MoonPhasePixel* outputBuffer,
                  const MoonPhasePixel* moonTexture = nullptr,
                  int texSize = 0);

} // namespace astro

#endif // ASTRO_H
