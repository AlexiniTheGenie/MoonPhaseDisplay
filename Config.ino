#include <Arduino.h>
#include <Preferences.h>

// Persistent configuration (RAM copy of the NVS values).
// Defaults are used when nothing has been saved in flash yet.
double configLatitude       = 41.9981;
double configLongitude      =  21.4254;
// Default: OPTION_DARKEN_UNLIT (1) | OPTION_USE_LIBRATION (8) = 9
int    configDisplayOptions = 9;
// true = the display looks up its approximate location itself (see LocationAuto.ino)
bool   configAutoLocation   = true;

static Preferences prefs;
static constexpr const char* PREFS_NAMESPACE = "moon-cfg";

void loadConfig() {
    prefs.begin(PREFS_NAMESPACE, true);
    configLatitude       = prefs.getDouble("lat",  configLatitude);
    configLongitude      = prefs.getDouble("lon",  configLongitude);
    configDisplayOptions = prefs.getInt   ("opts", configDisplayOptions);
    configAutoLocation   = prefs.getBool  ("autoloc", configAutoLocation);
    prefs.end();
}

void saveConfig() {
    prefs.begin(PREFS_NAMESPACE, false);
    prefs.putDouble("lat",  configLatitude);
    prefs.putDouble("lon",  configLongitude);
    prefs.putInt   ("opts", configDisplayOptions);
    prefs.putBool  ("autoloc", configAutoLocation);
    prefs.end();
}
