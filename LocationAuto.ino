// ============================================================================
// LocationAuto.ino - keeps the Moon's location up to date by itself
//
// After the clock is set (and then once a day) the display asks ipwho.is, a free
// service that needs no account, for the APPROXIMATE position of its internet
// connection (city level). The Moon only needs a rough position, so this is plenty.
//
//  - Only the public IP address leaves the device; nothing else is sent.
//  - If the lookup fails (offline, service down, VPN ...) the saved location is kept.
//  - The saved location only changes when the new one is more than ~25 km away,
//    to avoid pointless flash writes.
//  - Turn it off with the serial command  auto_location off  or in the setup page.
//
// All .ino tabs are built as one file, so names here start with "loc".
// ============================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <math.h>
#include "LocationCompat.h"   // certificate-check helper (kept in a header, see there)

extern double configLatitude;
extern double configLongitude;
extern bool   configAutoLocation;
extern void   saveConfig();

// Reads the number after a JSON key such as "latitude": in a short reply.
static bool locJsonNumber(const String &body, const char *key, double &out) {
  int i = body.indexOf(key);
  if (i < 0) return false;
  i += strlen(key);
  while (i < (int)body.length() && (body[i] == ' ' || body[i] == ':')) i++;
  if (i >= (int)body.length()) return false;
  char c = body[i];
  if (!(c == '-' || c == '+' || (c >= '0' && c <= '9'))) return false;   // e.g. null
  out = body.substring(i).toDouble();
  return true;
}

// One lookup. verified = check the server certificate (if this core supports it).
// Returns the HTTP-level result: true when lat/lon were read.
static bool locRequest(bool verified, double &lat, double &lon, int &httpCode) {
  NetworkClientSecure client;
  if (!verified || !locUseBundle(client, 0)) {
    client.setInsecure();   // public, non-secret data: only the rough position comes back
  }
  client.setHandshakeTimeout(10000);   // ms

  HTTPClient http;
  http.setTimeout(8000);
  http.setConnectTimeout(8000);
  if (!http.begin(client, "https://ipwho.is/?fields=success,latitude,longitude")) {
    httpCode = -100;
    return false;
  }
  httpCode = http.GET();
  if (httpCode != 200) {
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();

  if (body.indexOf("\"success\":true") < 0 && body.indexOf("\"success\": true") < 0) return false;
  if (!locJsonNumber(body, "\"latitude\"", lat)) return false;
  if (!locJsonNumber(body, "\"longitude\"", lon)) return false;
  if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) return false;
  if (lat == 0.0 && lon == 0.0) return false;
  return true;
}

// Looks up the approximate location. Returns true on success.
bool locationLookup(double &lat, double &lon) {
  if (WiFi.status() != WL_CONNECTED) return false;
  int code = 0;
  if (locRequest(true, lat, lon, code)) return true;
  // A failed handshake with the certificate check: try once more without it.
  if (code < 0 && locRequest(false, lat, lon, code)) return true;
  Serial.printf("Auto location: lookup failed (code %d), keeping the saved location\n", code);
  return false;
}

// Looks up and applies the location if "auto location" is on. verbose = also print
// the result when nothing changes.
void locationAutoUpdate(bool verbose) {
  if (!configAutoLocation) {
    if (verbose) Serial.println("Auto location: off");
    return;
  }
  double lat, lon;
  if (!locationLookup(lat, lon)) return;

  if (fabs(lat - configLatitude) > 0.25 || fabs(lon - configLongitude) > 0.25) {
    configLatitude = lat;
    configLongitude = lon;
    saveConfig();
    Serial.printf("Auto location: updated to %.4f / %.4f\n", lat, lon);
  } else if (verbose) {
    Serial.printf("Auto location: %.4f / %.4f, saved location is still right\n", lat, lon);
  }
}
