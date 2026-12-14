// ============================================================================
// WifiSetup.ino - Wi-Fi setup on the device itself (no computer needed)
//
// First start, or when the saved network cannot be reached:
//   1. The display shows a Wi-Fi name + password for a temporary setup network.
//   2. The user joins it with a phone; a setup page opens by itself
//      (or: browse to http://192.168.4.1).
//   3. They pick their home Wi-Fi, type its password, tap Save.
//   4. The device tests it, saves it, restarts, and shows the Moon.
//
// To change Wi-Fi later: hold the knob while powering on.
// Note: all .ino tabs are built as one file, so names here start with "ws"/"wifi".
// ============================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Arduino_GFX_Library.h>

extern Arduino_RGB_Display *gfx;
extern WiFiMulti wifiMulti;
extern bool isEncoderButtonPressed();
extern double configLatitude;
extern double configLongitude;
extern bool configAutoLocation;
extern void saveConfig();

// 1 = setup network is protected by a password shown on the display (recommended:
//     the home Wi-Fi password is sent over this link).
// 0 = open setup network, one tap less for the user.
#define WS_AP_PASSWORD_ENABLED 1

static Preferences wsPrefs;
static bool wsHaveNetwork = false;   // a Wi-Fi network is already known
static bool wsKeepDefault = false;   // opened on purpose (knob): preselect "keep my Wi-Fi"
static const char *WS_NAMESPACE = "moon-wifi";

// ---------------------------------------------------------------------------
// Saved network (stored in flash, separate from credentials.h)
// ---------------------------------------------------------------------------

static bool wsLoadSaved(String &ssid, String &pass) {
  wsPrefs.begin(WS_NAMESPACE, true);
  ssid = wsPrefs.getString("ssid", "");
  pass = wsPrefs.getString("pass", "");
  wsPrefs.end();
  return ssid.length() > 0;
}

static void wsStoreSaved(const String &ssid, const String &pass) {
  wsPrefs.begin(WS_NAMESPACE, false);
  wsPrefs.putString("ssid", ssid);
  wsPrefs.putString("pass", pass);
  wsPrefs.end();
}

// Removes the network saved through the setup page (serial command: wifi_forget).
void wifiForgetSaved() {
  wsPrefs.begin(WS_NAMESPACE, false);
  wsPrefs.clear();
  wsPrefs.end();
}

// Adds the saved network (if any) to the connection list. Returns true if one exists.
bool wifiAddSavedNetwork() {
  String ssid, pass;
  if (!wsLoadSaved(ssid, pass)) return false;
  wifiMulti.addAP(ssid.c_str(), pass.c_str());
  return true;
}

// The address a school/campus network asks for when registering a device.
String wifiMacAddress() {
  return WiFi.macAddress();
}

// ---------------------------------------------------------------------------
// Display helpers (round 480x480 panel: keep text near the middle)
// ---------------------------------------------------------------------------

static uint16_t wsColor(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

static void wsCenter(const char *text, int y, uint8_t size, uint16_t color) {
  int16_t x1, y1;
  uint16_t w, h;
  gfx->setTextSize(size);
  gfx->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  gfx->setTextColor(color);
  gfx->setCursor((480 - (int)w) / 2 - x1, y);
  gfx->print(text);
}

static void wsClearScreen() {
  gfx->fillScreen(0x0000);
}

static void wsDrawConnecting(bool withHint) {
  wsClearScreen();
  wsCenter("Connecting...", 200, 4, 0xFFFF);
  if (withHint) {
    wsCenter("Hold the knob for", 290, 2, wsColor(150, 150, 160));
    wsCenter("Wi-Fi setup", 315, 2, wsColor(150, 150, 160));
  }
}

static void wsDrawPortalScreen(const char *apName, const char *apPass, const char *errorLine1) {
  const uint16_t dim = wsColor(150, 150, 160);
  const uint16_t gold = wsColor(255, 225, 140);

  wsClearScreen();
  wsCenter("Wi-Fi setup", 62, 4, gold);

  wsCenter("1. Join this Wi-Fi", 128, 2, dim);
  wsCenter(apName, 158, 3, 0xFFFF);

#if WS_AP_PASSWORD_ENABLED
  wsCenter("Password", 205, 2, dim);
  wsCenter(apPass, 232, 4, gold);
#endif

  wsCenter("2. Pick your home Wi-Fi", 300, 2, dim);
  wsCenter("on the page that opens", 325, 2, dim);

  if (errorLine1 && errorLine1[0]) {
    wsCenter(errorLine1, 358, 2, wsColor(255, 120, 110));
  } else {
    wsCenter("Device address (MAC)", 358, 2, dim);
  }
  wsCenter(wifiMacAddress().c_str(), 386, 2, wsColor(200, 200, 210));
}

// ---------------------------------------------------------------------------
// Connecting at boot
// ---------------------------------------------------------------------------

// Tries the known networks. Returns false on timeout, or at once if the knob is pressed.
bool wifiConnectAtBoot(uint32_t timeoutMs) {
  wsDrawConnecting(true);
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (isEncoderButtonPressed()) return false;
    if (wifiMulti.run(3000) == WL_CONNECTED) return true;
    delay(100);
  }
  return WiFi.status() == WL_CONNECTED;
}

// ---------------------------------------------------------------------------
// Setup page
// ---------------------------------------------------------------------------

static String wsHtmlEscape(const String &in) {
  String out;
  out.reserve(in.length() + 8);
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else if (c == '\'') out += "&#39;";
    else out += c;
  }
  return out;
}

// True for plain decimal numbers such as 32.4487 or -99.7331.
static bool wsLooksNumeric(const String &v) {
  if (v.length() == 0 || v.length() > 14) return false;
  bool digit = false;
  for (size_t i = 0; i < v.length(); i++) {
    char c = v[i];
    if (c >= '0' && c <= '9') digit = true;
    else if ((c == '-' || c == '+') && i == 0) continue;
    else if (c == '.') continue;
    else return false;
  }
  return digit;
}

// Saves the location choices from the setup page.
static void wsApplyLocation(const String &latS, const String &lonS, bool autoLoc) {
  bool changed = (autoLoc != configAutoLocation);
  configAutoLocation = autoLoc;
  if (wsLooksNumeric(latS) && wsLooksNumeric(lonS)) {
    double lat = latS.toDouble();
    double lon = lonS.toDouble();
    if (lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0 &&
        (lat != configLatitude || lon != configLongitude)) {
      configLatitude = lat;
      configLongitude = lon;
      changed = true;
    }
  }
  if (changed) saveConfig();
}

static String wsNetworkOptions() {
  String options;
  int n = WiFi.scanNetworks();   // sorted by signal strength
  int added = 0;
  for (int i = 0; i < n && added < 20; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;
    bool duplicate = false;
    for (int j = 0; j < i; j++) {
      if (WiFi.SSID(j) == ssid) { duplicate = true; break; }
    }
    if (duplicate) continue;
    String e = wsHtmlEscape(ssid);
    options += "<option value=\"" + e + "\">" + e + "</option>";
    added++;
  }
  WiFi.scanDelete();
  return options;
}

static const char WS_PAGE_HEAD[] PROGMEM =
  "<!doctype html><html><head><meta charset=utf-8>"
  "<meta name=viewport content='width=device-width,initial-scale=1'>"
  "<title>Moon display setup</title><style>"
  "body{font-family:system-ui,sans-serif;background:#0b0d14;color:#e8e8ee;margin:0;padding:24px;max-width:460px;margin:auto}"
  "h1{font-size:22px;color:#ffe08c}label{display:block;margin:16px 0 6px;font-size:14px;color:#aab}"
  "select,input{width:100%;box-sizing:border-box;padding:12px;font-size:16px;border-radius:8px;border:1px solid #445;background:#161a26;color:#fff}"
  "button{margin-top:22px;width:100%;padding:14px;font-size:17px;border:0;border-radius:8px;background:#ffe08c;color:#111;font-weight:600}"
  "details{margin-top:18px;color:#aab}.err{background:#4a1d1d;border-radius:8px;padding:10px;margin-top:14px}"
  ".small{font-size:13px;color:#889}</style></head><body>";

static String wsSetupPage(const String &options, const String &error) {
  String html = FPSTR(WS_PAGE_HEAD);
  html += "<h1>Moon display setup</h1><p>Choose your home Wi-Fi so the Moon can keep the right time.</p>";
  if (error.length()) html += "<div class=err>" + wsHtmlEscape(error) + "</div>";
  bool hideOther = options.length() > 0 || wsHaveNetwork;
  html += "<form method=POST action=/save>"
          "<label>Wi-Fi network</label><select name=ssid id=ssid onchange=\"o.style.display=this.value?'none':'block'\">";
  if (wsHaveNetwork) {
    html += String("<option value='__keep__'") + (wsKeepDefault ? " selected" : "") +
            ">Keep my current Wi-Fi (change location only)</option>";
  }
  html += options;
  html += "<option value=''>Other (type the name)...</option></select>"
          "<input name=ssid_other id=o placeholder='Network name' style='" + String(hideOther ? "display:none;" : "") + "margin-top:8px'>"
          "<label>Wi-Fi password <span class=small>(leave empty for an open network or to keep your current Wi-Fi)</span></label><input name=pass type=password id=p autocomplete=off>"
          "<label class=small><input type=checkbox style='width:auto' onclick=\"p.type=this.checked?'text':'password'\"> Show password</label>"
          "<label>Location</label>"
          "<label class=small><input type=checkbox name=auto value=1 style='width:auto' " + String(configAutoLocation ? "checked" : "") +
          "> Find it automatically (recommended)</label>"
          "<details" + String(wsKeepDefault ? " open" : "") + "><summary>Or enter it yourself</summary>"
          "<label>Latitude</label><input name=lat inputmode=decimal value='" + String(configLatitude, 4) + "'>"
          "<label>Longitude (west is negative)</label><input name=lon inputmode=decimal value='" + String(configLongitude, 4) + "'>"
          "<p class=small>Tip: in Google Maps, press and hold your spot. The two numbers shown are the latitude and longitude. "
          "Untick &ldquo;Find it automatically&rdquo; to use your own numbers.</p></details>"
          "<button type=submit>Save</button></form>"
          "<p class=small>Automatic location sends only this display's internet address to ipwho.is and gets back an approximate position (city level).</p>"
          "<p class=small>This display's Wi-Fi address (MAC): <b>" + wifiMacAddress() + "</b><br>Some school networks ask you to register it first.</p>"
          "<p class=small>This Wi-Fi only exists for setup. Your password stays on the display.</p></body></html>";
  return html;
}

static String wsKeepPage() {
  String html = FPSTR(WS_PAGE_HEAD);
  html += "<h1>Saved</h1><p>Your location settings are saved. The display restarts now and shows the Moon again.</p></body></html>";
  return html;
}

static String wsDonePage(const String &ssid) {
  String html = FPSTR(WS_PAGE_HEAD);
  html += "<h1>Saved</h1><p>The display is now connecting to <b>" + wsHtmlEscape(ssid) + "</b>.</p>"
          "<p>If it shows the Moon, you are done and can close this page.</p>"
          "<p>If it shows the setup screen again, the password was probably wrong. "
          "Join the setup Wi-Fi again and retry.</p></body></html>";
  return html;
}

// ---------------------------------------------------------------------------
// Setup portal (blocks until the device is online, then restarts)
// ---------------------------------------------------------------------------

static bool wsTryConnect(const String &ssid, const String &pass, uint32_t timeoutMs) {
  WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : nullptr);   // empty = open network
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (WiFi.status() == WL_CONNECTED) return true;
    delay(250);
  }
  WiFi.disconnect();
  return false;
}

// haveNetwork: a network is already known (saved or in credentials.h). The portal then
// also keeps retrying it in the background, e.g. after a power cut when the router
// is still starting up.
void wifiRunSetupPortal(bool haveNetwork, bool userRequested) {
  wsHaveNetwork = haveNetwork;
  wsKeepDefault = haveNetwork && userRequested;
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP_STA);

  wsClearScreen();
  wsCenter("Looking for Wi-Fi...", 220, 3, 0xFFFF);
  String options = wsNetworkOptions();

  uint8_t mac[6];
  WiFi.macAddress(mac);
  char apName[24];
  snprintf(apName, sizeof(apName), "MoonDisplay-%02X%02X", mac[4], mac[5]);
  char apPass[12];
  snprintf(apPass, sizeof(apPass), "%08lu", (unsigned long)(esp_random() % 100000000UL));

#if WS_AP_PASSWORD_ENABLED
  WiFi.softAP(apName, apPass);
#else
  WiFi.softAP(apName);
#endif
  delay(300);
  IPAddress apIP = WiFi.softAPIP();
  Serial.printf("Wi-Fi setup: join '%s'%s%s, then open http://%s\n", apName,
                WS_AP_PASSWORD_ENABLED ? " password " : "", WS_AP_PASSWORD_ENABLED ? apPass : "",
                apIP.toString().c_str());

  DNSServer dns;
  dns.start(53, "*", apIP);

  WebServer server(80);
  String errorText;
  String pendingSsid, pendingPass, pendingLat, pendingLon;
  bool pendingAuto = true;
  bool havePending = false;

  server.on("/", HTTP_GET, [&]() {
    server.send(200, "text/html", wsSetupPage(options, errorText));
  });

  server.on("/save", HTTP_POST, [&]() {
    String ssid = server.arg("ssid");
    if (ssid == "__keep__") {
      // Only the location settings change; the saved Wi-Fi stays as it is.
      wsApplyLocation(server.arg("lat"), server.arg("lon"), server.hasArg("auto"));
      server.send(200, "text/html", wsKeepPage());
      delay(800);
      ESP.restart();
      return;
    }
    if (ssid.length() == 0) ssid = server.arg("ssid_other");
    ssid.trim();
    if (ssid.length() == 0) {
      errorText = "Please choose or type a Wi-Fi network.";
      server.send(200, "text/html", wsSetupPage(options, errorText));
      return;
    }
    pendingSsid = ssid;
    pendingPass = server.arg("pass");
    pendingLat = server.arg("lat");
    pendingLon = server.arg("lon");
    pendingAuto = server.hasArg("auto");
    errorText = "";
    havePending = true;
    server.send(200, "text/html", wsDonePage(ssid));
  });

  // Phones probe well-known addresses to detect a login page: send everything to "/".
  server.onNotFound([&]() {
    server.sendHeader("Location", String("http://") + apIP.toString() + "/", true);
    server.send(302, "text/plain", "");
  });

  server.begin();
  wsDrawPortalScreen(apName, apPass, "");

  uint32_t lastRetry = millis();

  for (;;) {
    dns.processNextRequest();
    server.handleClient();

    if (havePending) {
      havePending = false;
      delay(600);  // let the browser receive the "Saved" page first

      char shown[40];
      snprintf(shown, sizeof(shown), "%.30s", pendingSsid.c_str());
      wsClearScreen();
      wsCenter("Connecting to", 190, 3, 0xFFFF);
      wsCenter(shown, 240, 2, wsColor(255, 225, 140));

      if (wsTryConnect(pendingSsid, pendingPass, 20000)) {
        wsStoreSaved(pendingSsid, pendingPass);

        wsApplyLocation(pendingLat, pendingLon, pendingAuto);

        wsClearScreen();
        wsCenter("Connected!", 215, 4, wsColor(140, 230, 160));
        delay(1500);
        ESP.restart();
      }

      errorText = "Could not connect to \"" + pendingSsid + "\". Check the password and try again.";
      wsDrawPortalScreen(apName, apPass, "Could not connect");
      lastRetry = millis();
    }

    // Known network (e.g. router still booting after a power cut): retry now and then,
    // but never while someone is using the setup page.
    if (haveNetwork && WiFi.softAPgetStationNum() == 0 && millis() - lastRetry > 45000) {
      lastRetry = millis();
      if (wifiMulti.run(8000) == WL_CONNECTED) {
        ESP.restart();
      }
    }

    delay(2);
  }
}

// ---------------------------------------------------------------------------
// After connecting: wait for the clock (NTP). Some school networks let a device join
// but give no internet until it has been registered - say so on the display.
// ---------------------------------------------------------------------------

static void wsDrawNoInternet() {
  const uint16_t dim = wsColor(150, 150, 160);
  wsClearScreen();
  wsCenter("No internet access", 92, 3, wsColor(255, 120, 110));
  wsCenter("On a school network,", 150, 2, dim);
  wsCenter("register this address:", 175, 2, dim);
  wsCenter(wifiMacAddress().c_str(), 215, 3, wsColor(255, 225, 140));
  wsCenter("Still trying...", 285, 2, dim);
  wsCenter("Hold the knob to", 340, 2, dim);
  wsCenter("change Wi-Fi", 365, 2, dim);
}

// Returns once the clock is set. Never gives up (the network may start working later).
void wifiWaitForTime(bool haveNetwork) {
  wsClearScreen();
  wsCenter("Getting the time...", 220, 3, 0xFFFF);

  struct tm t;
  uint32_t t0 = millis();
  bool helpShown = false;

  for (;;) {
    if (getLocalTime(&t, 1000)) return;

    if (!helpShown && millis() - t0 > 20000) {
      helpShown = true;
      wsDrawNoInternet();
    }
    if (isEncoderButtonPressed()) {
      wifiRunSetupPortal(haveNetwork, true);   // restarts when done
    }
    if (WiFi.status() != WL_CONNECTED) {
      wifiMulti.run(1000);
    }
  }
}
