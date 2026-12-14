#include "astro.h"
#include <cstring>
#include <utility>

namespace astro {

// ---------------------------------------------------------------
//  Angle normalization
// ---------------------------------------------------------------

/**
 * Normalizes an angle in degrees to the range [0, 360).
 * @param angle Angle in degrees
 * @return Normalized angle [0, 360) in degrees
 */
double normalizeAngleDegree(double angle) {
    angle = fmod(angle, 360.0);
    if (angle < 0) angle += 360.0;
    return angle;
}

/**
 * Normalizes an angle in radians to the range (-π, π].
 * @param angle Angle in radians
 * @return Normalized angle (-π, π] in radians
 */
double normalizeAngleDifferenceRad(double angle) {
    double normalized = fmod(angle, 2 * M_PI);
    if (normalized < 0) normalized += 2 * M_PI;
    if (normalized > M_PI) normalized -= 2 * M_PI;
    return normalized;
}

// ---------------------------------------------------------------
//  Julian date
// ---------------------------------------------------------------

/**
 * Calculates the Julian date for a given date and time.
 * Formulas: 7.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 * Julian day (JD): continuous count of days since 1 January 4712 BC at 12:00 UT
 * Julian ephemeris day (JDE): continuous count of days since 1 January 4712 BC at 12:00 ET
 * @param year Year
 * @param month Month (1-12)
 * @param day Day (1-31)
 * @param hour Hour (0-23)
 * @param minute Minute (0-59)
 * @param second Second (0-59)
 * @param millisecond Millisecond (0-999)
 * @return Julian date as a double
 * 
 * @note Formula 7.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus
 */
double calculateJulianDate(int year, int month, int day,
                           int hour, int minute, int second, int millisecond) {
    if (month <= 2) {
        year -= 1;
        month += 12;
    }

    int A = year / 100;

    // Gregorian calendar
    int B = 2 - A + A / 4;

    // Julian calendar
    if ((year < 1582) ||
        (year == 1582 && month < 10) ||
        (year == 1582 && month == 10 && day <= 4)) {
        B = 0;
    }

    // Julian date (formula 7.1)
    double jd = static_cast<int>(365.25 * (year + 4716))
              + static_cast<int>(30.6001 * (month + 1))
              + day + B - 1524.5
              + (hour + minute / 60.0 + second / 3600.0 + millisecond / 3600000.0) / 24.0;

    return jd;
}

/**
 * Calculates the Julian century since J2000.0.
 * Formula: 
 *  - 11.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 *  - 21.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 * @param jd Julian date
 * @return Julian century
 */
double calculateJulianEpoch(double jd) {
    return (jd - 2451545.0) / 36525.0;
}

// ---------------------------------------------------------------
//  Sidereal time
// ---------------------------------------------------------------

/**
 * Calculates the Greenwich Mean Sidereal Time (GMST) in hours for a given Julian date.
 * Formulas: 11.4 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 * @return GMST in hours, normalized to the range [0, 24)
 */
double calculateSiderealTime(double jd) {

    double T = calculateJulianEpoch(jd);

    // Greenwich Mean Sidereal Time in degrees (formula 11.4)
    double gmstDeg = 280.46061837 + 360.98564736629 * (jd - 2451545.0)
                   + T * T * (0.000387933 - T / 38710000.0);
    // In hours, normalized 0–24
    double gmst = fmod(gmstDeg / 15.0, 24.0);
    if (gmst < 0) gmst += 24.0;
    return gmst;
}

// ---------------------------------------------------------------
//  Sun position
// ---------------------------------------------------------------

inline double gradToRad(double grad, double minute = 0, double second = 0 ) {
    return (grad + minute / 60.0 + second / 3600.0) * DEG2RAD;
}
    // Formula 21.2 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    // gradToRad(23,26,21.448) - T * (gradToRad(0,0,46.8150) + T * (gradToRad(0,0,0.00059) - T * gradToRad(0,0,0.001813)));

/**
 * Calculates the current eccentricity of Earth's orbit for a given Julian date.
 *
 * @param jd Julian date
 * @return Eccentricity of Earth's orbit
 * 
 * @note Formula 24.4 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 */
double calculateCurrentExcentric(double jd) {
    double T = calculateJulianEpoch(jd);
    return 0.016708617 - T * (0.000042037 + 0.0000001236 * T);
}

/**
 * Calculates the ecliptic longitude of the Sun for a given Julian date.
 * True longitude of the Sun relative to the mean equinox of the date
 * Formulas: 24.3 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 * @param jd Julian date
 * @return Ecliptic longitude in radians
 * 
 * @note Formula 24.3 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 */
double calculateEclipticalLength(double jd) {
    double T = calculateJulianEpoch(jd);

    // Mean anomaly of the Sun (formula 24.3)
    double M = (357.52910 + T * (35999.05030 - 0.0001559 * T) - T * T * T * 0.00000048) * DEG2RAD;
    
    // Mean longitude of the Sun relative to the mean equinox of the date (formula 24.3)
    double L0 = normalizeAngleDegree(280.46644567 + T * (36000.76982779 + T * 0.0003032028));

    // Equation of the center - alternative to solving Kepler's equation
    double C = (1.914600 - T * (0.004817 + 0.000014 * T)) * sin(M)
             + (0.019993 - 0.000101 * T) * sin(2 * M)
             + 0.000290 * sin(3 * M);

    return (L0 + C) * DEG2RAD;
}

/**
 * Calculates the true anomaly of the Earth for a given Julian date.
 * 
 * @param jd Julian date
 * @return True anomaly in radians
 */
double calculateTrueAnomaly(double jd) {
    double T = calculateJulianEpoch(jd);

    // Mean anomaly of the Sun (formula 24.3)
    double M = (357.52910 + T * (35999.05030 - T * (0.0001559 + T * 0.00000048))) * DEG2RAD;

    double e_current = calculateCurrentExcentric(jd);

    // Iterative solution of Kepler's equation
    double E = M;
    for (int i = 0; i < 10; i++) {
        E = M + e_current * sin(E);
    }

    // Calculation of the true anomaly (ν) in radians
    // rearranged formula 29.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double nu = 2.0 * atan2(sqrt(1 + e_current) * sin(E / 2),
                             sqrt(1 - e_current) * cos(E / 2));
    return nu;
}

/**
 * Calculates the Earth-Sun distance for a given true anomaly.
 * @param nu True anomaly in radians
 * @return Distance in AU
 */
double calculateOrbitRadiusEarth(double nu) {
    return SEMI_MAJOR_AXIS * (1 - ECCENTRICITY * ECCENTRICITY) / (1 + ECCENTRICITY * cos(nu));
}

/**
 * Calculates the equation of time for a given Julian date.
 * @param jd Julian date
 * @param withEarthTilt Whether the obliquity of the ecliptic should be taken into account
 * @return Equation of time in minutes
 */
double calculateEquationOfTime(double jd, bool withEarthTilt) {
    double T = calculateJulianEpoch(jd);

    // Mean anomaly of the Sun (formula 24.3)
    double M = (357.52910 + T * (35999.05030 - 0.0001559 * T) - T * T * T * 0.00000048) * DEG2RAD;
    
    // Mean longitude of the Sun relative to the mean equinox of the date (formula 24.3)
    double L0 = normalizeAngleDegree(280.46644567 + T * (36000.76982779 + T * 0.0003032028));

    // Equation of the center
    double C = (1.914600 - T * (0.004817 + 0.000014 * T)) * sin(M)
             + (0.019993 - 0.000101 * T) * sin(2 * M)
             + 0.000290 * sin(3 * M);

    // True longitude of the Sun relative to the mean equinox of the date
    double L = L0 + C;

    double eps = 0;
    if (withEarthTilt) {
        // Obliquity of the ecliptic (formula 21.2) - caution, not valid for very large T ()
        eps = 23.439292 - 0.013004167 * T - 0.0000001639 * T * T + 0.0000005036 * T * T * T;
    }

    // Calculate the right ascension of the Sun
    double alpha = atan2(cos(eps * DEG2RAD) * sin(L * DEG2RAD), cos(L * DEG2RAD)) * RAD2DEG;
    alpha = normalizeAngleDegree(alpha);

    // Equation of time (formula 27.1) without nutation, converted to minutes
    double E = (L0 - 0.0057183 - alpha) * 4; // minutes

    /*
    * The range of E must lie between -20 minutes and 20 minutes
    * Multiples of 24 hours can be added or subtracted
    */
    if (E > 60 * 12) E -= 24 * 60;
    else if (E < -60 * 12) E += 24 * 60;

    return E;
}

// ---------------------------------------------------------------
//  Coordinate transformation
// ---------------------------------------------------------------

/**
 * Transforms ecliptic coordinates into equatorial coordinates (RA, Dec).
 * @param eclipticalLongitude Ecliptic longitude in radians
 * @param eclipticalLatitude Ecliptic latitude in radians
 * @return Equatorial coordinates (RA in radians, Dec in radians, distance 0)
 */
RaDec calculateRaDec(double eclipticalLongitude, double eclipticalLatitude) {
    // Formula 12.3 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double ra = atan2(
        cos(EPSILON * DEG2RAD) * sin(eclipticalLongitude) - tan(eclipticalLatitude) * sin(EPSILON * DEG2RAD),
        cos(eclipticalLongitude));
    // Formula 12.4 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double dec = asin(
        sin(eclipticalLatitude) * cos(EPSILON * DEG2RAD)
      + cos(eclipticalLatitude) * sin(EPSILON * DEG2RAD) * sin(eclipticalLongitude));
    return {ra, dec};
}

/**
 * Transforms equatorial coordinates into horizontal coordinates (azimuth, altitude).
 * @param radec Equatorial coordinates
 * @param siderealTime Sidereal time in hours
 * @param latitude Latitude in degrees
 * @return Horizontal coordinates (azimuth in radians, altitude in radians)
 */
AzimuthHeight calculateHAzFromRaDec(const RaDec& radec, double siderealTime, double latitude) {
    double H = siderealTime - radec.ra;
    // Formula 12.5 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double A = atan2(sin(H),
                     cos(H) * sin(latitude)
                   - tan(radec.dec) * cos(latitude));
    
    // Formula 12.6 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double h = asin(sin(latitude) * sin(radec.dec)
                  + cos(latitude) * cos(radec.dec) * cos(H));
    return {A, h};
}

/**
 * Calculates the parallactic angle for an object.
 * @param radec Equatorial coordinates of the object
 * @param siderealTime Sidereal time in hours
 * @param latitude Latitude in degrees
 * @return Parallactic angle in radians
 * 
 * @note Formula 13.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
 */
double calculateParallacticAngle(const RaDec& radec, double siderealTime, double latitude) {
    return atan2(sin(siderealTime - radec.ra),
                 tan(latitude) * cos(radec.dec) - sin(radec.dec) * cos(siderealTime - radec.ra));
}

/**
 * Calculates the parallax correction for equatorial coordinates.
 * @param objRaDec Equatorial coordinates of the object
 * @param parallax Parallax in radians
 * @param direction Direction of the parallax
 * @param latitude Latitude in degrees
 * @return Corrected equatorial coordinates
 */
RaDec calculateParallax(const RaDec& objRaDec, double parallax, double direction, double latitude) {
    
    // Chapter 10 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    constexpr double ba = 0.99664719;
    constexpr double H = 0; // Height above sea level

    double u = atan(ba * tan(latitude));
    double rhoSinPhi = ba * sin(u) + H / 6378140.0 * sin(latitude);
    double rhoCosPhi = cos(u) + H / 6378140.0 * cos(latitude);

    // Formula 39.2 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double alpha = atan(-rhoCosPhi * sin(parallax) * sin(direction - objRaDec.ra)
                       / (cos(objRaDec.dec) - rhoCosPhi * sin(parallax) * cos(direction - objRaDec.ra)));

    // Formula 39.3 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double dec = atan2(
        (sin(objRaDec.dec) - rhoSinPhi * sin(parallax)) * cos(alpha),
         cos(objRaDec.dec) - rhoCosPhi * sin(parallax) * cos(direction - objRaDec.ra));

    return {objRaDec.ra + alpha, dec};
}

// ---------------------------------------------------------------
//  Interpolation
// ---------------------------------------------------------------

/**
 * Interpolates a value between three points.
 * @param y1 First value
 * @param y2 Second value
 * @param y3 Third value
 * @param n Interpolation factor
 * @return Interpolated value
 */
double interpolate(double y1, double y2, double y3, double n) {
    // Formula 3.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double a = y2 - y1;
    double b = y3 - y2;
    double c = b - a;
    // Formula 3.3 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    return y2 + n / 2.0 * (a + b + n * c);
}

// ---------------------------------------------------------------
//  Sunrise/sunset
// ---------------------------------------------------------------

/**
 * Calculates sunrise and sunset for a given date and location.
 * @param jd Julian date
 * @param latitude Latitude in degrees
 * @param longitude Longitude in degrees
 * @return Structure with rise, set and validity
 */
SunriseSunset calculateSunriseSunset(double jd, double latitude, double longitude) {
    constexpr double h0 = -0.8333;

    jd = round(jd) - 0.5; // midnight

    double length2 = calculateEclipticalLength(jd);
    RaDec radec2 = calculateRaDec(length2, 0);
    double siderealTime = calculateSiderealTime(jd) * 180.0 / 12.0;

    // Formula 14.1 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double cH0 = (sin(h0 * DEG2RAD) - sin(latitude) * sin(radec2.dec))
               / (cos(latitude) * cos(radec2.dec));

    if (cH0 < -1 || cH0 > 1) {
        return {0, 0, 0, false};
    }

    double H0 = acos(cH0) * RAD2DEG;

    // Formula 14.2 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    double m0 = fmod((radec2.ra * RAD2DEG - longitude*RAD2DEG - siderealTime) / 360.0, 1.0);
    m0 = fmod(m0 + 1.0, 1.0);

    double m1 = fmod(m0 - H0 / 360.0 + 1.0, 1.0);
    double m2 = fmod(m0 + H0 / 360.0 + 1.0, 1.0);

    return {m0 * 24.0, m1 * 24.0, m2 * 24.0, true};
}

// ---------------------------------------------------------------
//  Solstices and equinoxes
// ---------------------------------------------------------------

/**
 * Calculates the Julian date for solstices or equinoxes in a year.
 * @param year Year
 * @param type Type of point (spring, summer, autumn, winter)
 * @return Julian date of the event
 */
double calculateJDOfPoint(int year, EquinoxType type) {

    //Chapter 26 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    
    //Table 26.3 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    static const double factors[][3] = {
        {485, 324.96,   1934.136},
        {203, 337.23,  32964.467},
        {199, 342.08,     20.186},
        {182,  27.85, 445267.112},
        {156,  73.14,  45036.886},
        {136, 171.52,  22518.443},
        { 77, 222.54,  65928.934},
        { 74, 296.72,   3034.906},
        { 70, 243.58,   9037.513},
        { 58, 119.81,  33718.147},
        { 52, 297.17,    150.678},
        { 50,  21.02,   2281.226},
        { 45, 247.54,  29929.562},
        { 44, 325.15,  31555.956},
        { 29,  60.93,   4443.417},
        { 18, 155.12,  67555.328},
        { 17, 288.79,   4562.452},
        { 16, 198.04,  62894.029},
        { 14, 199.76,  31436.921},
        { 12,  95.39,  14577.848},
        { 12, 287.11,  31931.756},
        { 12, 320.81,  34777.259},
        {  9, 227.73,   1222.114},
        {  8,  15.45,  16859.074},
    };

    // Table 26.2 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    // The values for the years 1000–3000 were centered on 2000 here to improve accuracy.
    static const double parameters[4][5] = {
        {2451623.80984, 365242.37404,  0.05169, -0.00411, -0.00057}, // Spring
        {2451716.56767, 365241.62603,  0.00325, 0.00888, -0.00030}, // Summer
        {2451810.21715, 365242.01767,  -0.11575, 0.00337, 0.00078}, // Autumn
        {2451900.05952, 365242.74049,  -0.06223, -0.00823, 0.00032}, // Winter
    };

    int idx = static_cast<int>(type);
    double y = (year - 2000) / 1000.0;

    double JDE0 = parameters[idx][0] +
                y * ( parameters[idx][1] +
                y * ( parameters[idx][2] +
                y * ( parameters[idx][3] +
                y * ( parameters[idx][4] ))));

    double T = calculateJulianEpoch(JDE0);
    double W = 35999.373 * T - 2.47;
    double lambda = 1 + 0.0334 * cos(W * DEG2RAD) + 0.0007 * cos(2 * W * DEG2RAD);

    double S = 0;
    for (int i = 0; i < 24; i++) {
        S += factors[i][0] * cos((factors[i][1] + factors[i][2] * T) * DEG2RAD);
    }

    return JDE0 + 0.00001 * S / lambda;
}

// ---------------------------------------------------------------
//  Perihelion / aphelion
// ---------------------------------------------------------------

/**
 * Calculates the Julian date for perihelion or aphelion in a year.
 * @param year Year
 * @param month Month
 * @param type Type (perihelion or aphelion)
 * @return Julian date of the event
 */
double calculatePerihelAphel(int year, int month, PerihelType type) {
    double y = year + month / 12.0;

    double k = 0.99997 * (y - 2000.01);

    static const double correctionFactorsA[5][2] = {
        {328.41, 132.788585},
        {316.13, 584.903153},
        {346.20, 450.380738},
        {136.95, 659.306737},
        {249.52, 329.653368}
    };

    static const double correctionPerihel[5] = { 1.278, -0.055, -0.091, -0.056, -0.045};
    static const double correctionAphel[5]   = {-1.352,  0.061,  0.062,  0.029,  0.031};

    if (k < 0) k = ceil(k);
    else        k = floor(k);

    if (type == PerihelType::Aphel) k += 0.5;

    const double* cf = (type == PerihelType::Perihel) ? correctionPerihel : correctionAphel;

    double correction = 0;
    for (int i = 0; i < 5; i++) {
        correction += cf[i] * sin((correctionFactorsA[i][0] + correctionFactorsA[i][1] * k) * DEG2RAD);
    }

    double JDE = 2451547.507 + k * (365.2596358 + 0.0000000158 * k);
    return JDE + correction;
}

// ---------------------------------------------------------------
//  Moon
// ---------------------------------------------------------------

/**
 * Calculates the position of the Moon for a given Julian date.
 * @param jd Julian date
 * @return Moon position (longitude, latitude, distance)
 */
MoonPosition calculateMoon(double jd) {
    double T = calculateJulianEpoch(jd);

    double l = normalizeAngleDegree(218.3164591 + T * (481267.88134236 - 0.0013268 * T)
             + T * T * T / 538841.0 - T * T * T * T / 65194000.0) * DEG2RAD;
    double D = normalizeAngleDegree(297.8502042 + T * (445267.1115168 - T * 0.0016300)
             + T * T * T / 545868.0 - T * T * T * T / 113065000.0) * DEG2RAD;
    double M = normalizeAngleDegree(357.5291092 + T * (35999.0502909 + T * (-0.0001536 + T / 24490000.0))) * DEG2RAD;
    double m = normalizeAngleDegree(134.9634114 + T * (477198.8676313 + 0.0089970 * T)
             + T * T * T / 69699.0 - T * T * T * T / 14712000.0) * DEG2RAD;
    double F = normalizeAngleDegree(93.2720993 + T * (483202.0175273 - 0.0034029 * T)
             - T * T * T / 3526000.0 + T * T * T * T / 863310000.0) * DEG2RAD;

    double A1 = normalizeAngleDegree(119.75 + 131.849 * T) * DEG2RAD;
    double A2 = normalizeAngleDegree(53.09 + 479264.290 * T) * DEG2RAD;
    double A3 = normalizeAngleDegree(313.45 + 481266.484 * T) * DEG2RAD;

    double E = 1 + T * (-0.002516 - 0.0000074 * T);

    // Table 45.1: D, M, m, F, suml, sumr
    static const double ta[][6] = {
        {0, 0, 1, 0, 6288774, -20905355},
        {2, 0, -1, 0, 1274027, -3699111},
        {2, 0, 0, 0, 658314, -2955968},
        {0, 0, 2, 0, 213618, -569925},
        {0, 1, 0, 0, -185116, 48888},
        {0, 0, 0, 2, -114332, -3149},
        {2, 0, -2, 0, 58793, 246158},
        {2, -1, -1, 0, 57066, -152138},
        {2, 0, 1, 0, 53322, -170733},
        {2, -1, 0, 0, 45758, -204586},
        {0, 1, -1, 0, -40923, -129620},
        {1, 0, 0, 0, -34720, 108743},
        {0, 1, 1, 0, -30383, 104755},
        {2, 0, 0, -2, 15327, 10321},
        {0, 0, 1, 2, -12528, 0},
        {0, 0, 1, -2, 10980, 79661},
        {4, 0, -1, 0, 10675, -34782},
        {0, 0, 3, 0, 10034, -23210},
        {4, 0, -2, 0, 8548, -21636},
        {2, 1, -1, 0, -7888, 24208},
        {2, 1, 0, 0, -6766, 30824},
        {1, 0, -1, 0, -5163, -8379},
        {1, 1, 0, 0, 4987, -16675},
        {2, -1, 1, 0, 4036, -12831},
        {2, 0, 2, 0, 3994, -10445},
        {4, 0, 0, 0, 3861, -11650},
        {2, 0, -3, 0, 3665, 14403},
        {0, 1, -2, 0, -2689, -7003},
        {2, 0, -1, 2, -2602, 0},
        {2, -1, -2, 0, 2390, 10056},
        {1, 0, 1, 0, -2348, 6322},
        {2, -2, 0, 0, 2236, -9884},
        {0, 1, 2, 0, -2120, 5751},
        {0, 2, 0, 0, -2069, 0},
        {2, -2, -1, 0, 2048, -4950},
        {2, 0, 1, -2, -1773, 4130},
        {2, 0, 0, 2, -1595, 0},
        {4, -1, -1, 0, 1215, -3958},
        {0, 0, 2, 2, -1110, 0},
        {3, 0, -1, 0, -892, 3258},
        {2, 1, 1, 0, -810, 2616},
        {4, -1, -2, 0, 759, -1897},
        {0, 2, -1, 0, -713, -2117},
        {2, 2, -1, 0, -700, 2354},
        {2, 1, -2, 0, 691, 0},
        {2, -1, 0, -2, 596, 0},
        {4, 0, 1, 0, 549, -1423},
        {0, 0, 4, 0, 537, -1117},
        {4, -1, 0, 0, 520, -1571},
        {1, 0, -2, 0, -487, -1739},
        {2, 1, 0, -2, -399, 0},
        {0, 0, 2, -2, -381, -4421},
        {1, 1, 1, 0, 351, 0},
        {3, 0, -2, 0, -340, 0},
        {4, 0, -3, 0, 330, 0},
        {2, -1, 2, 0, 327, 0},
        {0, 2, 1, 0, -323, 1165},
        {1, 1, -1, 0, 299, 0},
        {2, 0, 3, 0, 294, 0},
        {2, 0, -1, -2, 0, 8752}
    };

    // Table 45.2: D, M, m, F, sumb
    static const double tb[][5] = {
        {0, 0, 0, 1, 5128122},
        {0, 0, 1, 1, 280602},
        {0, 0, 1, -1, 277693},
        {2, 0, 0, -1, 173237},
        {2, 0, -1, 1, 55413},
        {2, 0, -1, -1, 46271},
        {2, 0, 0, 1, 32573},
        {0, 0, 2, 1, 17198},
        {2, 0, 1, -1, 9266},
        {0, 0, 2, -1, 8822},
        {2, -1, 0, -1, 8216},
        {2, 0, -2, -1, 4324},
        {2, 0, 1, 1, 4200},
        {2, 1, 0, -1, -3359},
        {2, -1, -1, 1, 2463},
        {2, -1, 0, 1, 2211},
        {2, -1, -1, -1, 2065},
        {0, 1, -1, -1, -1870},
        {4, 0, -1, -1, 1828},
        {0, 1, 0, 1, -1794},
        {0, 0, 0, 3, -1749},
        {0, 1, -1, 1, -1565},
        {1, 0, 0, 1, -1491},
        {0, 1, 1, 1, -1475},
        {0, 1, 1, -1, -1410},
        {0, 1, 0, -1, -1344},
        {1, 0, 0, -1, -1335},
        {0, 0, 3, 1, 1107},
        {4, 0, 0, -1, 1021},
        {4, 0, -1, 1, 833},
        {0, 0, 1, -3, 777},
        {4, 0, -2, 1, 671},
        {2, 0, 0, -3, 607},
        {2, 0, 2, -1, 596},
        {2, -1, 1, -1, 491},
        {2, 0, -2, 1, -451},
        {0, 0, 3, -1, 439},
        {2, 0, 2, 1, 422},
        {2, 0, -3, -1, 421},
        {2, 1, -1, 1, -366},
        {2, 1, 0, 1, -351},
        {4, 0, 0, 1, 331},
        {2, -1, 1, 1, 315},
        {2, -2, 0, -1, 302},
        {0, 0, 1, 3, -283},
        {2, 1, 1, -1, -229},
        {1, 1, 0, -1, 223},
        {1, 1, 0, 1, 223},
        {0, 1, -2, -1, -220},
        {2, 1, -1, -1, -220},
        {1, 0, 1, 1, -185},
        {2, -1, -2, -1, 181},
        {0, 1, 2, 1, -177},
        {4, 0, -2, -1, 176},
        {4, -1, -1, -1, 166},
        {1, 0, 1, -1, -164},
        {4, 0, 1, -1, 132},
        {1, 0, -1, -1, -119},
        {4, -1, 0, -1, 115},
        {2, -2, 0, 1, 107}
    };

    double suml = 0, sumr = 0;

    for (int i = 0; i < 60; i++) {
        double arg = ta[i][0] * D + ta[i][1] * M + ta[i][2] * m + ta[i][3] * F;
        double sl = ta[i][4] * sin(arg);
        double sr = ta[i][5] * cos(arg);
        int mCoeff = static_cast<int>(ta[i][1]);
        int absM = (mCoeff < 0) ? -mCoeff : mCoeff;
        if (absM == 1) {
            sl *= E; sr *= E;
        } else if (absM == 2) {
            sl *= E * E; sr *= E * E;
        }
        suml += sl;
        sumr += sr;
    }

    suml += 3958 * sin(A1);        // Influence of Venus
    suml += 1962 * sin(l - F);     // Influence of Earth's flattening
    suml += 318 * sin(A2);         // Influence of Jupiter

    double sumb = 0;
    for (int i = 0; i < 60; i++) {
        double arg = tb[i][0] * D + tb[i][1] * M + tb[i][2] * m + tb[i][3] * F;
        double sb = tb[i][4] * sin(arg);
        int mCoeff = static_cast<int>(tb[i][1]);
        int absM = (mCoeff < 0) ? -mCoeff : mCoeff;
        if (absM == 1) {
            sb *= E;
        } else if (absM == 2) {
            sb *= E * E;
        }
        sumb += sb;
    }

    sumb += -2235 * sin(l);
    sumb += 382 * sin(A3);
    sumb += 175 * sin(A1 - F);
    sumb += 175 * sin(A1 + F);
    sumb += 127 * sin(l - m);
    sumb += -115 * sin(l + m);

    return {
        l + (suml / 1000000.0) * DEG2RAD,
        (sumb / 1000000.0) * DEG2RAD,
        385000.56 + sumr / 1000.0
    };
}

/**
 * Calculates the ascending node of the Moon for a given Julian date.
 * @param jd Julian date
 * @return Ascending node in radians
 */
double calculateRisingKnotMoon(double jd) {
    double T = calculateJulianEpoch(jd);
    double risingKnot = 125.0445550 - 1934.1361849 * T + 0.0020762 * T * T
                      + T * T * T / 467410.0 - T * T * T * T / 60616000.0;
    return normalizeAngleDegree(risingKnot) * DEG2RAD;
}

/**
 * Calculates the moon phase based on the positions of the Sun and the Moon.
 * @param sunRaDec Equatorial coordinates of the Sun
 * @param sunDistance Distance of the Sun
 * @param moonRaDec Equatorial coordinates of the Moon
 * @param moonDistance Distance of the Moon
 * @return Moon phase (0 = new moon, 1 = full moon)
 */
double calculateMoonPhase(const RaDec& sunRaDec, double sunDistance,
                          const RaDec& moonRaDec, double moonDistance) {
    // Geocentric elongation between the Sun and the Moon
    // Formula 46.2 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.                        
    double cosPsi = sin(sunRaDec.dec) * sin(moonRaDec.dec)
                  + cos(sunRaDec.dec) * cos(moonRaDec.dec) * cos(sunRaDec.ra - moonRaDec.ra);

    double i = atan2(sunDistance * sin(acos(cosPsi)), moonDistance - sunDistance * cosPsi);
    return (1 + cos(i)) / 2.0;
}

/**
 * Calculates the libration of the Moon for a given Julian date and Moon position.
 * @param jd Julian date
 * @param moon Moon position
 * @return Moon axis with libration
 */
MoonAxis calculateMoonAxis(double jd, const MoonPosition& moon) {
    double T = calculateJulianEpoch(jd);

    double risingKnot = calculateRisingKnotMoon(jd);
    constexpr double I = 1.54242 * DEG2RAD;

    double lambda = moon.longitude;
    double beta = moon.latitude;

    double E = 1 + T * (-0.002516 - 0.0000074 * T);

    double l = normalizeAngleDegree(218.3164591 + T * (481267.88134236 - 0.0013268 * T)
             + T * T * T / 538841.0 - T * T * T * T / 65194000.0) * DEG2RAD;
    double D = normalizeAngleDegree(297.8502042 + T * (445267.1115168 - T * 0.0016300)
             + T * T * T / 545868.0 - T * T * T * T / 113065000.0) * DEG2RAD;
    double M = normalizeAngleDegree(357.5291092 + T * (35999.0502909 + T * (-0.0001536 + T / 24490000.0))) * DEG2RAD;
    double m = normalizeAngleDegree(134.9634114 + T * (477198.8676313 + 0.0089970 * T)
             + T * T * T / 69699.0 - T * T * T * T / 14712000.0) * DEG2RAD;
    double F = normalizeAngleDegree(93.2720993 + T * (483202.0175273 - 0.0034029 * T)
             - T * T * T / 3526000.0 + T * T * T * T / 863310000.0) * DEG2RAD;

    double W = lambda - risingKnot;

    // Formula 51.1
    double A = atan2(sin(W) * cos(beta) * cos(I) - sin(beta) * sin(I), cos(W) * cos(beta));

    // Optical libration
    double l1 = A - F;
    double b1 = asin(-sin(W) * cos(beta) * sin(I) - sin(beta) * cos(I));

    double K1 = 119.75 + 131.849 * T;
    double K2 = 72.56 + 20.186 * T;

    double rho = (-.02752 * cos(m)
                + -.02245 * sin(F)
                +  .00684 * cos(m - 2 * F)
                + -.00293 * cos(2 * F)
                + -.00085 * cos(2 * (F - D))
                + -.00054 * cos(m - 2 * D)
                + -.0002 * sin(m + F)
                + -.0002 * cos(m + 2 * F)
                + -.0002 * cos(m - F)
                + .00014 * cos(m + 2 * (F - D))) * DEG2RAD;

    double sigma = (-.02816 * sin(m)
                  + .02244 * cos(F)
                  + -.00682 * sin(m - 2 * F)
                  + -.00279 * sin(2 * F)
                  + -.00083 * sin(2 * (F - D))
                  + .00069 * sin(m - 2 * D)
                  + .0004 * cos(m + F)
                  + -.00025 * sin(2 * m)
                  + -.00023 * sin(m + 2 * F)
                  + .0002 * cos(m - F)
                  + .00019 * sin(m - F)
                  + .00013 * sin(m + 2 * (F - D))
                  + -.0001 * cos(m - 3 * F)) * DEG2RAD;

    double tau = (.0252 * sin(M) * E
                + .00473 * sin(2 * (m - F))
                + -.00467 * sin(m)
                + .00396 * sin(K1 * DEG2RAD)
                + .00276 * sin(2 * (m - D))
                + .00196 * sin(risingKnot)
                + -.00183 * cos(m - F)
                + .00115 * sin(m - 2 * D)
                + -.00096 * sin(m - D)
                + .00046 * sin(2 * (F - D))
                + -.00039 * sin(m - F)
                + -.00032 * sin(m - M - D)
                + .00027 * sin(2 * (m - D) - M)
                + .00023 * sin(K2 * DEG2RAD)
                + -.00014 * sin(2 * D)
                + .00014 * cos(2 * (m - F))
                + -.00012 * sin(m - 2 * F)
                + -.00012 * sin(2 * m)
                + .00011 * sin(2 * (m - M - D))) * DEG2RAD;

    double l2 = -tau + (rho * cos(A) + sigma * sin(A)) * tan(b1);
    double b2 = sigma * cos(A) - rho * sin(A);

    RaDec moonRadec = calculateRaDec(moon.longitude, moon.latitude);

    double V = risingKnot + sigma / sin(I);
    double X = sin(I + rho) * sin(V);
    double Y = sin(I + rho) * cos(V) * cos(EPSILON * DEG2RAD) - cos(I + rho) * sin(EPSILON * DEG2RAD);

    double w = atan2(X, Y);
    double P = asin(sqrt(X * X + Y * Y) * cos(moonRadec.ra - w) / cos(moon.latitude));

    return {{l1 + l2, b1 + b2}, P};
}

// Helper functions for moonrise/moonset
namespace {

// Coefficients of the parabola p(u) = A*u^2 + B*u + C through the points (0, y0), (1, y1), (2, y2).
// Derived via the Lagrange form
//   p(u) = y0*(u-1)(u-2)/2 - y1*u(u-2) + y2*u(u-1)/2
// and expanding in powers of u.
void parabolaCoefficients(double y0, double y1, double y2, double& A, double& B, double& C) {
    A = 0.5 * (y0 - 2.0 * y1 + y2);
    B = 0.5 * (-3.0 * y0 + 4.0 * y1 - y2);
    C = y0;
}

// Real roots of the parabola p(u) = A*u^2 + B*u + C (A != 0), sorted in ascending order.
// Returns false if there are no real roots.
bool parabolaRoots(double A, double B, double C, double& r1, double& r2) {
    const double discriminant = B * B - 4.0 * A * C;
    if (discriminant < 0.0) {
        return false;
    }
    // Cancellation-free form of the quadratic formula
    const double q = -0.5 * (B + copysign(sqrt(discriminant), B));
    r1 = q / A;
    r2 = (q != 0.0) ? C / q : r1;
    if (r1 > r2) std::swap(r1, r2);
    return true;
}

// Finds a root of the parabola p(u) = A*u^2 + B*u + C in the interval [0, 1].
// Precondition: p(0) and p(1) have opposite signs.
double parabolaRootInUnitInterval(double A, double B, double C) {
    // Fallback: linear interpolation between the interval limits
    const double p1 = A + B + C;
    const double linear = C / (C - p1);

    if (fabs(A) < 1e-12) {
        return (fabs(B) < 1e-12) ? linear : -C / B;
    }
    double r1, r2;
    if (!parabolaRoots(A, B, C, r1, r2)) {
        return linear;
    }
    for (double r : { r1, r2 }) {
        if (r >= -1e-9 && r <= 1.0 + 1e-9) {
            return r;
        }
    }
    return linear;
}

// State of the Moon at a point in time, relative to the horizon and the meridian.
struct MoonSample {
    double altitude;    // Altitude above the rising altitude h0 in radians (> 0: visible)
    double hourAngle;   // Hour angle in radians, (-π, π]
};

MoonSample sampleMoon(double jd, double longitude, double latitude) {
    MoonPosition moon = calculateMoon(jd);
    RaDec radec = calculateRaDec(moon.longitude, moon.latitude);
    double siderealTime = calculateSiderealTime(jd) * M_PI / 12.0 + longitude;
    AzimuthHeight azh = calculateHAzFromRaDec(radec, siderealTime, latitude);

    // Rising altitude for the geocentric Moon position, formula from chapter 15 of
    // "Astronomical Algorithms, 2nd edition" by Jean Meeus: h0 = 0.7275*π - 34'
    // (π = horizontal parallax; accounts for parallax, semi-diameter and refraction).
    double parallax = asin(EARTH_RADIUS / moon.distance);
    double h0 = 0.7275 * parallax - 0.5667 * DEG2RAD;

    return { azh.height - h0, normalizeAngleDifferenceRad(siderealTime - radec.ra) };
}

} // namespace

/**
 * Calculates moonrise and moonset, meridian transit and highest altitude for the UT day
 * that contains the Julian date.
 * The moon altitude is calculated hourly. For each hourly interval [k, k+1], a
 * parabola is fitted through the sample points k, k+1, k+2, which is used to determine horizon and meridian crossings
 * as well as the vertex within the interval.
 * @param jd Julian date
 * @param longitude Geographic longitude in radians (east positive)
 * @param latitude Geographic latitude in radians
 * @return Events in UT hours since midnight
 */
MoonRiseSet calculateMoonRiseSet(double jd, double longitude, double latitude) {
    const double midnight = round(jd) - 0.5;
    auto sampleAt = [&](int hour) {
        return sampleMoon(midnight + hour / 24.0, longitude, latitude);
    };

    // Sliding window of three consecutive hours k, k+1, k+2
    MoonSample s0 = sampleAt(0);
    MoonSample s1 = sampleAt(1);

    MoonRiseSet result = {};
    result.aboveAtStart = s0.altitude > 0.0;
    result.maxAltitude = s0.altitude;
    result.maxAltitudeHours = 0.0;

    for (int k = 0; k < 24; k++) {
        const MoonSample s2 = sampleAt(k + 2);

        double A, B, C;
        parabolaCoefficients(s0.altitude, s1.altitude, s2.altitude, A, B, C);

        // Horizon in [k, k+1]. The number of crossings depends on the signs of the
        // sample points, so that roots at the interval boundary are neither counted twice nor missed.
        const bool belowAtStart = s0.altitude < 0.0;
        if (belowAtStart != (s1.altitude < 0.0)) {
            // Sign change: exactly one crossing
            const double hours = k + parabolaRootInUnitInterval(A, B, C);
            if (belowAtStart && !result.hasRise) {
                result.hasRise = true;
                result.riseHours = hours;
            } else if (!belowAtStart && !result.hasSet) {
                result.hasSet = true;
                result.setHours = hours;
            }
        } else if (fabs(A) > 1e-12) {
            // Same sign at both ends: two crossings if the vertex in the interval
            // lies on the other side of the horizon (Moon grazes the horizon)
            const double u = -B / (2.0 * A);
            const double vertex = (A * u + B) * u + C;
            double r1, r2;
            if (u > 0.0 && u < 1.0 && (vertex < 0.0) != belowAtStart && parabolaRoots(A, B, C, r1, r2)) {
                const double riseHours = k + (belowAtStart ? r1 : r2);
                const double setHours  = k + (belowAtStart ? r2 : r1);
                if (!result.hasRise) {
                    result.hasRise = true;
                    result.riseHours = riseHours;
                }
                if (!result.hasSet) {
                    result.hasSet = true;
                    result.setHours = setHours;
                }
            }
        }

        // Meridian: hour angle changes from negative to positive (not the jump at ±π)
        if (!result.hasTransit && s0.hourAngle < 0.0 && s1.hourAngle >= 0.0
            && fabs(s0.hourAngle) < M_PI / 2 && fabs(s1.hourAngle) < M_PI / 2) {
            // Continue the hour angle continuously relative to the middle sample point
            const double w0 = s1.hourAngle + normalizeAngleDifferenceRad(s0.hourAngle - s1.hourAngle);
            const double w2 = s1.hourAngle + normalizeAngleDifferenceRad(s2.hourAngle - s1.hourAngle);
            double tA, tB, tC;
            parabolaCoefficients(w0, s1.hourAngle, w2, tA, tB, tC);
            result.hasTransit = true;
            result.transitHours = k + parabolaRootInUnitInterval(tA, tB, tC);
        }

        // Highest altitude: sample point k+1 and parabola vertex within the window (and the day)
        if (s1.altitude > result.maxAltitude) {
            result.maxAltitude = s1.altitude;
            result.maxAltitudeHours = k + 1;
        }
        if (A < 0.0) {
            const double u = -B / (2.0 * A);
            const double vertex = (A * u + B) * u + C;
            if (u > 0.0 && u < 2.0 && k + u <= 24.0 && vertex > result.maxAltitude) {
                result.maxAltitude = vertex;
                result.maxAltitudeHours = k + u;
            }
        }

        s0 = s1;
        s1 = s2;
    }
    return result;
}

// ---------------------------------------------------------------
//  Matrix operations
// ---------------------------------------------------------------

/**
 * Creates a rotation matrix about a given axis.
 * @param axis Rotation axis
 * @param angle Rotation angle in radians
 * @return Rotation matrix
 */
Mat3 createRotationMatrix(const Vec3& axis, double angle) {
    double cosA = cos(angle);
    double sinA = sin(angle);

    double len = sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
    double nx = axis.x / len;
    double ny = axis.y / len;
    double nz = axis.z / len;

    double f = 1 - cosA;
    Mat3 rot;
    rot.m[0][0] = nx * nx * f + cosA;
    rot.m[0][1] = nx * ny * f - nz * sinA;
    rot.m[0][2] = nx * nz * f + ny * sinA;
    rot.m[1][0] = nx * ny * f + nz * sinA;
    rot.m[1][1] = ny * ny * f + cosA;
    rot.m[1][2] = ny * nz * f - nx * sinA;
    rot.m[2][0] = nx * nz * f - ny * sinA;
    rot.m[2][1] = ny * nz * f + nx * sinA;
    rot.m[2][2] = nz * nz * f + cosA;
    return rot;
}

/**
 * Multiplies two 3x3 matrices.
 * @param m1 First matrix
 * @param m2 Second matrix
 * @return Product matrix
 */
Mat3 multiplyMatrix(const Mat3& m1, const Mat3& m2) {
    Mat3 result;
    memset(&result, 0, sizeof(Mat3));
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) {
            for (int j = 0; j < 3; j++) {
                result.m[i][k] += m1.m[i][j] * m2.m[j][k];
            }
        }
    }
    return result;
}

/**
 * Applies a matrix to a vector.
 * @param point Input vector
 * @param matrix Matrix
 * @return Transformed vector
 */
Vec3 applyMatrix(const Vec3& point, const Mat3& matrix) {
    return {
        point.x * matrix.m[0][0] + point.y * matrix.m[0][1] + point.z * matrix.m[0][2],
        point.x * matrix.m[1][0] + point.y * matrix.m[1][1] + point.z * matrix.m[1][2],
        point.x * matrix.m[2][0] + point.y * matrix.m[2][1] + point.z * matrix.m[2][2]
    };
}

// // ---------------------------------------------------------------
// //  Moon phase rendering
// // ---------------------------------------------------------------

// /**
//  * Renders the moon phase into a pixel buffer.
//  * @param sunRaDec Equatorial coordinates of the Sun
//  * @param moonRaDec Equatorial coordinates of the Moon
//  * @param moonAxisAngle Axis angle of the Moon
//  * @param libration Libration of the Moon
//  * @param siderealTime Sidereal time in hours
//  * @param latitude Latitude in degrees
//  * @param radius Radius of the Moon in pixels
//  * @param outputBuffer Output buffer for pixels
//  * @param moonTexture Moon texture (optional)
//  * @param texSize Size of the texture
//  * @return Number of lit pixels
//  */
// int drawMoonPhase(const RaDec& sunRaDec, const RaDec& moonRaDec,
//                   double moonAxisAngle, const Libration& libration,
//                   double siderealTime, double latitude,
//                   int radius,
//                   MoonPhasePixel* outputBuffer,
//                   const MoonPhasePixel* moonTexture,
//                   int texSize) {

//     double cosPsi = sin(sunRaDec.dec) * sin(moonRaDec.dec)
//                   + cos(sunRaDec.dec) * cos(moonRaDec.dec) * cos(sunRaDec.ra - moonRaDec.ra);

//     double i = atan2(sunRaDec.distance * sin(acos(cosPsi)),
//                      moonRaDec.distance - sunRaDec.distance * cosPsi);
//     double k = (1 + cos(i)) / 2.0;

//     double chi = atan2(cos(sunRaDec.dec) * sin(sunRaDec.ra - moonRaDec.ra),
//                        sin(sunRaDec.dec) * cos(moonRaDec.dec)
//                      - cos(sunRaDec.dec) * sin(moonRaDec.dec) * cos(sunRaDec.ra - moonRaDec.ra));

//     double q = atan2(sin(siderealTime - moonRaDec.ra),
//                      tan(latitude * DEG2RAD) * cos(moonRaDec.dec)
//                    - sin(moonRaDec.dec) * cos(siderealTime - moonRaDec.ra));

//     // Rotation matrices for texture mapping
//     Mat3 axisRot = createRotationMatrix({0, 0, 1}, -moonAxisAngle + q + 0.389615);
//     Mat3 libLongitudeRot = createRotationMatrix({0, 1, 0}, libration.longitude - 2.009 * DEG2RAD);
//     Mat3 libLatitudeRot = createRotationMatrix({1, 0, 0}, libration.latitude - 0.64 * DEG2RAD);
//     Mat3 rotMatrix = multiplyMatrix(libLongitudeRot, libLatitudeRot);
//     rotMatrix = multiplyMatrix(axisRot, rotMatrix);

//     double mask = chi - q + M_PI / 2.0;
//     int r = radius;
//     double bb = static_cast<double>(r) * r;
//     double aa = static_cast<double>(r) * r;

//     if (k > 0.5) {
//         double f = k * 2 - 1;
//         aa *= f * f;
//     } else {
//         double f = 1 - k * 2;
//         aa *= f * f;
//     }

//     double cosMask = cos(-mask);
//     double sinMask = sin(-mask);

//     int width = 2 * r;
//     int litPixels = 0;

//     // Moon color for pixels without a texture
//     constexpr MoonPhasePixel moonColor = {175, 168, 156, 255}; // #afa89c
//     constexpr MoonPhasePixel black = {0, 0, 0, 0};

//     for (int y = -r; y < r; y++) {
//         for (int x = -r; x < r; x++) {
//             int bufIdx = (y + r) * width + (x + r);

//             double circle = static_cast<double>(x) * x + static_cast<double>(y) * y - static_cast<double>(r) * r;
//             if (circle > 0) {
//                 outputBuffer[bufIdx] = black;
//                 continue;
//             }

//             double conditionX = x * cosMask + y * sinMask;
//             double conditionY = -x * sinMask + y * cosMask;
//             double ellipse = conditionX * conditionX * bb + conditionY * conditionY * aa - aa * bb;
//             bool pixelActive = false;

//             if (k > 0.5) {
//                 pixelActive = conditionX >= 0 || ellipse <= 0;
//             } else {
//                 pixelActive = conditionX >= 0 && ellipse > 0;
//             }

//             if (pixelActive) {
//                 double z = sqrt(static_cast<double>(r) * r - static_cast<double>(x) * x - static_cast<double>(y) * y);
//                 Vec3 point = applyMatrix({static_cast<double>(x), static_cast<double>(-y), z}, rotMatrix);

//                 if (moonTexture && texSize > 0 && point.z > 0) {
//                     int texX = static_cast<int>(point.x + r);
//                     int texY = static_cast<int>(-point.y + r);
//                     if (texX >= 0 && texX < texSize && texY >= 0 && texY < texSize) {
//                         outputBuffer[bufIdx] = moonTexture[texY * texSize + texX];
//                     } else {
//                         outputBuffer[bufIdx] = moonColor;
//                     }
//                 } else {
//                     outputBuffer[bufIdx] = moonColor;
//                 }
//                 litPixels++;
//             } else {
//                 outputBuffer[bufIdx] = black;
//             }
//         }
//     }

//     return litPixels;
// }

} // namespace astro
