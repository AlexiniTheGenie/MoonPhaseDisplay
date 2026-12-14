#ifndef EPHEMERIS_H
#define EPHEMERIS_H

#include <time.h>
#include "astro.h"

// Snapshot of the Sun and Moon for the configured location.
// Angles in radians, Moon topocentric (parallax-corrected).
struct SkyState {
    double jd;
    double gmstHours;               // Greenwich sidereal time in hours
    double siderealTime;            // Local sidereal time in radians
    double sunLongitude;            // Ecliptic longitude of the Sun
    astro::RaDec sunRaDec;
    astro::AzimuthHeight sunAzH;
    astro::MoonPosition moon;       // Geocentric, distance in km
    astro::RaDec moonRaDec;         // Topocentric
    astro::AzimuthHeight moonAzH;
    astro::MoonAxis moonAxis;
    double phase;                   // Illuminated fraction 0..1
    bool waxing;                    // Waxing
    double chi;                     // Position angle of the bright limb of the Moon
    double q;                       // Parallactic angle of the Moon
};

// Rises and sets of a local calendar day as UTC times.
struct DayEvents {
    bool sunValid;          // Sun rises/sets on at least one of the UT days involved
    bool hasSunrise, hasSunset, hasMoonrise, hasMoonset;
    time_t sunrise, sunset, moonrise, moonset;
};

// Outlook for the daily report: moon altitude and events over the next 14 days.
struct MoonOutlook {
    int  heightLevel;       // Culmination altitude today, 0 (very low) .. 4 (very high)
    bool heightRising;      // Higher tomorrow than today
    // Next full/new moon within 14 days from the start of the local day (UTC)
    bool hasFullMoon, hasNewMoon;
    time_t fullMoon, newMoon;
    bool lunarEclipse;      // Umbral lunar eclipse at full moon
    bool lunarEclipseVisible; // Moon above the horizon at mid-eclipse
    bool solarEclipse;      // Solar eclipse at new moon (somewhere on Earth)
    bool superMoon, miniMoon;
};

double julianDateFromTm(const struct tm& utc);
time_t timeFromJulianDate(double jd);
SkyState computeSky(const struct tm& utc);
int localDayKey(const struct tm& t);
DayEvents eventsForLocalDay(time_t t, bool withMoon);
MoonOutlook moonOutlookFor(time_t t);
const char* moonPhaseName(double phase, bool waxing);
const char* moonPhaseEmoji(double phase, bool waxing);

#endif // EPHEMERIS_H
