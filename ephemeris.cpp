#include "ephemeris.h"

#include <algorithm>
#include <cmath>

// Location – persisted in Config.ino
extern double configLatitude;
extern double configLongitude;
// Conversion to local time (defined in Moon.ino)
extern void utcToLocal(time_t t, struct tm& out);

double julianDateFromTm(const struct tm& utc) {
    return astro::calculateJulianDate(
        utc.tm_year + 1900,
        utc.tm_mon  + 1,
        utc.tm_mday,
        utc.tm_hour,
        utc.tm_min,
        utc.tm_sec,
        0
    );
}

time_t timeFromJulianDate(double jd) {
    // JD 2440587.5 = 1970-01-01 00:00 UTC
    return (time_t) llround((jd - 2440587.5) * 86400.0);
}

SkyState computeSky(const struct tm& utc) {
    SkyState s;
    const double latitude = configLatitude * astro::DEG2RAD;

    s.jd = julianDateFromTm(utc);

    // Local sidereal time in radians (GMST + longitude offset)
    s.gmstHours    = astro::calculateSiderealTime(s.jd);
    s.siderealTime = s.gmstHours * M_PI / 12.0 + configLongitude * astro::DEG2RAD;

    // ── Sun position ───────────────────────────────────────────────────────
    s.sunLongitude = astro::calculateEclipticalLength(s.jd);
    s.sunRaDec     = astro::calculateRaDec(s.sunLongitude, 0.0);
    s.sunAzH       = astro::calculateHAzFromRaDec(s.sunRaDec, s.siderealTime, latitude);
    double sunDistance = 149597870;  // in km (1 AU)

    // ── Moon position ─────────────────────────────────────────────────────────
    s.moon = astro::calculateMoon(s.jd);
    s.moonRaDec = astro::calculateRaDec(s.moon.longitude, s.moon.latitude);
    double moonParallax = asin(6378.14 / s.moon.distance);
    s.moonRaDec = astro::calculateParallax(s.moonRaDec, moonParallax, s.siderealTime, latitude);
    s.moonAzH   = astro::calculateHAzFromRaDec(s.moonRaDec, s.siderealTime, latitude);

    // ── Moon axis & libration ────────────────────────────────────────────────
    s.moonAxis = astro::calculateMoonAxis(s.jd, s.moon);

    // ── Moon phase and parallactic angle ──────────────────────────────────
    s.phase  = astro::calculateMoonPhase(s.sunRaDec, sunDistance, s.moonRaDec, s.moon.distance);
    // Waxing while the Moon is less than 180° ahead of the Sun in ecliptic longitude
    s.waxing = fmod(s.moon.longitude - s.sunLongitude + 4 * M_PI, 2 * M_PI) < M_PI;

    // Position angle (midpoint) of the illuminated limb of the Moon
    // Formula 46.5 from "Astronomical Algorithms, 2nd edition" by Jean Meeus.
    s.chi = atan2(cos(s.sunRaDec.dec) * sin(s.sunRaDec.ra - s.moonRaDec.ra),
                  sin(s.sunRaDec.dec) * cos(s.moonRaDec.dec)
                - cos(s.sunRaDec.dec) * sin(s.moonRaDec.dec) * cos(s.sunRaDec.ra - s.moonRaDec.ra));

    // Parallactic angle for the Moon (location-dependent)
    s.q = astro::calculateParallacticAngle(s.moonRaDec, s.siderealTime, latitude);

    return s;
}

// Key for a calendar day (year*1000 + day of year)
int localDayKey(const struct tm& t) {
    return t.tm_year * 1000 + t.tm_yday;
}

// Adopts an event (UT hours since UT midnight jd0) if it falls on the day localDay in local time.
static void takeEvent(double jd0, double utHours, int localDay, bool& found, time_t& out) {
    if (found) return;
    time_t t = timeFromJulianDate(jd0) + (time_t) llround(utHours * 3600.0);
    struct tm lt;
    utcToLocal(t, lt);
    if (localDayKey(lt) == localDay) {
        out = t;
        found = true;
    }
}

// Julian date of the UT midnight of the UT day that contains t.
static double utMidnight(time_t t) {
    return floor(t / 86400.0) + 2440587.5;
}

// Determines the events of the local calendar day that contains the time t.
// Calculation is done in UT: a local day spans up to two UT days, whose events
// are filtered after conversion to local time.
DayEvents eventsForLocalDay(time_t t, bool withMoon) {
    const double lat = configLatitude  * astro::DEG2RAD;
    const double lon = configLongitude * astro::DEG2RAD;

    struct tm lt;
    utcToLocal(t, lt);
    const int localDay = localDayKey(lt);
    const time_t dayStart = t - (lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec);

    // UT midnight of the first and last UT day involved.
    // ±1 h buffer, since dayStart can differ by one hour on days with a daylight-saving change.
    const double jdFirst = utMidnight(dayStart - 3600);
    const double jdLast  = utMidnight(dayStart + 86400 + 3600);

    DayEvents e = {};
    for (double jd0 = jdFirst; jd0 <= jdLast + 0.1; jd0 += 1.0) {
        astro::SunriseSunset sun = astro::calculateSunriseSunset(jd0 + 0.5, lat, lon);
        if (sun.valid) {
            e.sunValid = true;
            takeEvent(jd0, sun.rising,  localDay, e.hasSunrise, e.sunrise);
            takeEvent(jd0, sun.setting, localDay, e.hasSunset,  e.sunset);
        }
        if (withMoon) {
            astro::MoonRiseSet moon = astro::calculateMoonRiseSet(jd0 + 0.5, lon, lat);
            if (moon.hasRise) takeEvent(jd0, moon.riseHours, localDay, e.hasMoonrise, e.moonrise);
            if (moon.hasSet)  takeEvent(jd0, moon.setHours,  localDay, e.hasMoonset,  e.moonset);
        }
    }
    return e;
}

// ── Outlook ─────────────────────────────────────────────────────────────────

constexpr double MOON_MAX_DECLINATION = (23.44 + 5.15) * astro::DEG2RAD; // Major lunar standstill
constexpr double LUNAR_ECLIPSE_LIMIT  = 0.95 * astro::DEG2RAD;  // |β| at full moon: umbra
constexpr double SOLAR_ECLIPSE_LIMIT  = 1.45 * astro::DEG2RAD;  // |β| at new moon: partial or greater
constexpr double SUPER_MOON_DISTANCE  = 360000.0;  // km
constexpr double MINI_MOON_DISTANCE   = 405000.0;  // km
constexpr double OUTLOOK_DAYS         = 14.0;

// Culmination altitude (geocentric) of the Moon on the local calendar day that contains t.
static double culminationHeight(time_t t) {
    const double lat = configLatitude  * astro::DEG2RAD;
    const double lon = configLongitude * astro::DEG2RAD;

    struct tm lt;
    utcToLocal(t, lt);
    const int localDay = localDayKey(lt);
    const time_t dayStart = t - (lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec);

    // Meridian transit of the local day; if there is no transit (about once a month), noon
    bool found = false;
    time_t transit = dayStart + 12 * 3600;
    const double jdFirst = utMidnight(dayStart - 3600);
    const double jdLast  = utMidnight(dayStart + 86400 + 3600);
    for (double jd0 = jdFirst; jd0 <= jdLast + 0.1; jd0 += 1.0) {
        astro::MoonRiseSet moon = astro::calculateMoonRiseSet(jd0 + 0.5, lon, lat);
        if (moon.hasTransit) takeEvent(jd0, moon.transitHours, localDay, found, transit);
    }

    const astro::MoonPosition moon = astro::calculateMoon(transit / 86400.0 + 2440587.5);
    const double dec = astro::calculateRaDec(moon.longitude, moon.latitude).dec;
    return M_PI / 2 - fabs(lat - dec);
}

// Elongation of the Moon (ecliptic longitude of Moon − Sun), -π..π
static double elongation(double jd) {
    const double e = astro::calculateMoon(jd).longitude - astro::calculateEclipticalLength(jd);
    return atan2(sin(e), cos(e));
}

// Finds the first time in [jdStart, jdEnd] at which the elongation reaches target (0 or π).
static bool findElongation(double jdStart, double jdEnd, double target, double& jdOut) {
    auto diff = [&](double jd) {
        const double d = elongation(jd) - target;
        return atan2(sin(d), cos(d));
    };
    double a = jdStart;
    double da = diff(a);
    for (double b = a + 0.25; a < jdEnd; a = b, b += 0.25) {
        const double db = diff(b);
        // Sign change from − to + near 0 (not the jump at ±π)
        if (da < 0 && db >= 0 && db - da < M_PI) {
            for (int i = 0; i < 20; i++) {
                const double m = (a + b) / 2;
                if (diff(m) < 0) a = m; else b = m;
            }
            jdOut = (a + b) / 2;
            return jdOut <= jdEnd;
        }
        da = db;
    }
    return false;
}

MoonOutlook moonOutlookFor(time_t t) {
    MoonOutlook o = {};
    const double lat = configLatitude * astro::DEG2RAD;

    // Altitude range at the location at maximum lunar declination
    const double hA = M_PI / 2 - fabs(lat - MOON_MAX_DECLINATION);
    const double hB = M_PI / 2 - fabs(lat + MOON_MAX_DECLINATION);
    const double hMin = std::min(hA, hB);
    const double hMax = fabs(lat) < MOON_MAX_DECLINATION ? M_PI / 2 : std::max(hA, hB);

    const double today    = culminationHeight(t);
    const double tomorrow = culminationHeight(t + 86400);
    // The declination follows roughly a sine curve, so the Moon lingers near the extremes for a long time.
    // asin() turns this into a time-uniform scale u (-1..1); the outer levels are
    // narrow, so ▁ and ▇ only appear on the days around the extreme (about 10 % each at a major lunar standstill).
    const double x = std::max(-1.0, std::min(1.0, 2 * (today - hMin) / (hMax - hMin) - 1));
    const double u = asin(x) / (M_PI / 2);
    o.heightLevel = u < -0.8 ? 0 : u < -0.3 ? 1 : u <= 0.3 ? 2 : u <= 0.8 ? 3 : 4;
    o.heightRising = tomorrow > today;

    struct tm lt;
    utcToLocal(t, lt);
    const time_t dayStart = t - (lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec);
    const double jdStart = dayStart / 86400.0 + 2440587.5;
    const double jdEnd   = jdStart + OUTLOOK_DAYS;

    double jd;
    if (findElongation(jdStart, jdEnd, M_PI, jd)) {
        o.hasFullMoon = true;
        o.fullMoon = timeFromJulianDate(jd);
        const astro::MoonPosition moon = astro::calculateMoon(jd);
        o.lunarEclipse = fabs(moon.latitude) < LUNAR_ECLIPSE_LIMIT;
        o.superMoon = moon.distance < SUPER_MOON_DISTANCE;
        o.miniMoon  = moon.distance > MINI_MOON_DISTANCE;
        if (o.lunarEclipse) {
            struct tm utc;
            gmtime_r(&o.fullMoon, &utc);
            o.lunarEclipseVisible = computeSky(utc).moonAzH.height > 0;
        }
    }
    if (findElongation(jdStart, jdEnd, 0.0, jd)) {
        o.hasNewMoon = true;
        o.newMoon = timeFromJulianDate(jd);
        o.solarEclipse = fabs(astro::calculateMoon(jd).latitude) < SOLAR_ECLIPSE_LIMIT;
    }
    return o;
}

const char* moonPhaseName(double phase, bool waxing) {
    if (phase < 0.03) return "New Moon";
    if (phase > 0.97) return "Full Moon";
    if (fabs(phase - 0.5) < 0.03) return waxing ? "First Quarter" : "Last Quarter";
    if (phase < 0.5) return waxing ? "Waxing Crescent" : "Waning Crescent";
    return waxing ? "Waxing Gibbous" : "Waning Gibbous";
}

const char* moonPhaseEmoji(double phase, bool waxing) {
    if (phase < 0.03) return "🌑";
    if (phase > 0.97) return "🌕";
    if (fabs(phase - 0.5) < 0.03) return waxing ? "🌓" : "🌗";
    if (phase < 0.5) return waxing ? "🌒" : "🌘";
    return waxing ? "🌔" : "🌖";
}
