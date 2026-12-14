/**
 * MoonCrowPanel480.ino – CrowPanel 2.1" ESP32-S3 480x480 Moon Display
 *
 * Port of kmio42/moon-display to Elecrow CrowPanel 2.1" HMI ESP32 Rotary Display.
 * Uses Arduino_GFX RGB/ST7701 display layer and framebuffer from the working Avionics project.
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <time.h>
#include <sys/time.h>
#include <Wire.h>
#include <Arduino_GFX_Library.h>
#include <SerialCommands.h>

// ── Configuration ────────────────────────────────────────────────────────────

#include "credentials.h"

WiFiMulti wifiMulti;

// NTP
constexpr long   GMT_OFFSET_SEC  = 0;       // System time = UTC (the astronomy works in UTC)
constexpr int    DAYLIGHT_OFFSET = 0;
constexpr char   NTP_SERVER[]    = "pool.ntp.org";

// Moon rendering
extern void calculateMoon(const struct tm& timeinfo, bool printInfo, bool drawToDisplay);

// Persistent configuration (defined in Config.ino)
extern double configLatitude;
extern double configLongitude;
extern int    configDisplayOptions;
extern void   loadConfig();
extern void   saveConfig();

// Wi-Fi setup on the device (WifiSetup.ino)
extern bool wifiAddSavedNetwork();
extern bool wifiConnectAtBoot(uint32_t timeoutMs);
extern void wifiRunSetupPortal(bool haveNetwork, bool userRequested);
extern void wifiForgetSaved();

// Automatic location (LocationAuto.ino)
extern bool configAutoLocation;
extern void locationAutoUpdate(bool verbose);
extern void wifiWaitForTime(bool haveNetwork);
extern String wifiMacAddress();

// ── CrowPanel 2.1" 480x480 Display ───────────────────────────────────────────

#define DISPLAY_WIDTH  480
#define DISPLAY_HEIGHT 480
#define CX 240
#define CY 240

#define BL_PIN     6
#define PANEL_CS   16
#define PANEL_SCK  2
#define PANEL_SDA  1
#define PCLK_NEG   0

#define I2C_SDA 38
#define I2C_SCL 39
#define PCF8574_ADDR 0x21

#define ENCODER_CLK 4
#define ENCODER_DT  42

volatile int lastEncoded = 0;
volatile long encoderValue = 0;
long lastEncoderValue = 0;

Arduino_DataBus       *panelBus = nullptr;
Arduino_ESP32RGBPanel *rgbpanel = nullptr;
Arduino_RGB_Display   *gfx      = nullptr;
uint16_t              *fb       = nullptr;

int brightnessLevel = 255;

bool manualPhaseMode = false;
float manualPhase = 0.50f;


extern const uint8_t st7701_type7_init_operations[];

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

void putpix(int x, int y, uint16_t c) {
  if ((unsigned)x < DISPLAY_WIDTH && (unsigned)y < DISPLAY_HEIGHT) {
    fb[y * DISPLAY_WIDTH + x] = c;
  }
}

void pcf8574_init() {
  Wire.begin(I2C_SDA, I2C_SCL);

  Wire.beginTransmission(PCF8574_ADDR);
  Wire.write(0xFF);
  Wire.endTransmission();
}

uint8_t pcf8574_read() {
  Wire.requestFrom(PCF8574_ADDR, (uint8_t)1);

  if (Wire.available()) {
    return Wire.read();
  }

  return 0xFF;
}

bool isEncoderButtonPressed() {
  uint8_t state = pcf8574_read();

  // P5 low = button pressed
  return !(state & (1 << 5));
}

void clearFB(uint16_t color = 0x0000) {
  if (!fb) return;
  for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++) {
    fb[i] = color;
  }
}

void flushFB() {
  if (gfx && fb) {
    gfx->draw16bitRGBBitmap(0, 0, fb, DISPLAY_WIDTH, DISPLAY_HEIGHT);
  }
}

void init_display() {
  pinMode(BL_PIN, OUTPUT);
  ledcAttach(BL_PIN, 5000, 8);
  ledcWrite(BL_PIN, brightnessLevel);

  panelBus = new Arduino_SWSPI(
    GFX_NOT_DEFINED, PANEL_CS, PANEL_SCK, PANEL_SDA, GFX_NOT_DEFINED
  );

  rgbpanel = new Arduino_ESP32RGBPanel(
      40, 7, 15, 41,
      46, 3, 8, 18, 17,
      14, 13, 12, 11, 10, 9,
      5, 45, 48, 47, 21,
      1, 50, 10, 50,
      1, 30, 10, 30,
      PCLK_NEG, 6000000UL
  );

  gfx = new Arduino_RGB_Display(
    DISPLAY_WIDTH, DISPLAY_HEIGHT, rgbpanel, 0, true,
    panelBus, GFX_NOT_DEFINED,
    st7701_type7_init_operations, sizeof(st7701_type7_init_operations)
  );

  gfx->begin(8000000);

  fb = (uint16_t*)ps_malloc(DISPLAY_WIDTH * DISPLAY_HEIGHT * 2);
  if (!fb) {
    Serial.println("Framebuffer allocation failed!");
    while (1);
  }

  clearFB(0x0000);
  flushFB();
}

void renderMoonToDisplay(const struct tm& tm, bool printInfo) {
  clearFB(0x0000);
  calculateMoon(tm, printInfo, true);
  flushFB();
}

// Display mode
enum mode { MODE_MOON, MODE_STATIC, MODE_DISPLAY, MODE_CLOCK };
mode currentMode = MODE_MOON;

bool wifiOn = true;

// -- Serial Commands

char serial_command_buffer_[100];
SerialCommands serial_commands_(&Serial, serial_command_buffer_, sizeof(serial_command_buffer_), "\r\n", " ");

//This is the default handler, and gets called when no other command matches.
// Note: It does not get called for one_key commands that do not match
void cmd_unrecognized(SerialCommands* sender, const char* cmd)
{
  sender->GetSerial()->print("Unrecognized command [");
  sender->GetSerial()->print(cmd);
  sender->GetSerial()->println("]");
  sender->GetSerial()->println("Type 'help' for a list of commands.");
}

bool parseDateTime(const char* arg, struct tm& tm) {
    memset(&tm, 0, sizeof(tm));
    char* parsed = strptime(arg, "%d.%m.%Y %H:%M:%S", &tm);
    if (parsed == nullptr) {
        // Time only: HH:MM – use the current date
        struct tm now;
        if (!getLocalTime(&now)) {
            return false;
        }
        tm = now;
        parsed = strptime(arg, "%H:%M:%S", &tm);
    }
    if (parsed == nullptr) {
        return false;
    }
    return true;
}

void cmd_moon(SerialCommands* sender)
{
    struct tm tm;
    const char* arg0 = sender->Next();

    if (arg0 != nullptr) {
        char datetime[50];
        // First try a full date + time: DD.MM.YYYY HH:MM:SS
        const char* arg1 = sender->Next();
        if (arg1 != nullptr) {
            snprintf(datetime, sizeof(datetime), "%s %s", arg0, arg1);
        } else {
            snprintf(datetime, sizeof(datetime), "%s", arg0);
        }
        if (!parseDateTime(datetime, tm)) {
            sender->GetSerial()->println("Invalid format:");
            sender->GetSerial()->println(datetime);
            sender->GetSerial()->println("Expected: HH:MM:SS or DD.MM.YYYY HH:MM:SS");
            return;
        }
    } else {
        if (!getLocalTime(&tm)) {
            sender->GetSerial()->println("No valid NTP time available.");
            return;
        }
    }

    sender->GetSerial()->println("Calculating moon position...");
    currentMode = MODE_STATIC;
    renderMoonToDisplay(tm, true);
    sender->GetSerial()->println("Done.");
}
SerialCommand cmd_moon_("moon", cmd_moon);

void cmd_moon_run_(SerialCommands* sender)
{
    sender->GetSerial()->println("Starting dynamic moon display...");
    currentMode = MODE_MOON;
}
SerialCommand cmd_moon_run("moon_run", cmd_moon_run_);

void cmd_set_time_(SerialCommands* sender)
{
    const char* arg0 = sender->Next();
    const char* arg1 = sender->Next();
    if (arg0 == nullptr || (arg1 != nullptr && sender->Next() != nullptr)) {
        sender->GetSerial()->println("Invalid format. Expected: DD.MM.YYYY HH:MM:SS");
        return;
    }

    char datetime[50];
    if (arg1 != nullptr) {
        snprintf(datetime, sizeof(datetime), "%s %s", arg0, arg1);
    } else {
        snprintf(datetime, sizeof(datetime), "%s", arg0);
    }

    struct tm tm;
    if (!parseDateTime(datetime, tm)) {
        sender->GetSerial()->println("Invalid format. Expected: DD.MM.YYYY HH:MM:SS");
        return;
    }
    time_t t = mktime(&tm);
    struct timeval now = { .tv_sec = t };
    settimeofday(&now, nullptr);
    sender->GetSerial()->println("Time updated.");
}
SerialCommand cmd_set_time("set_time", cmd_set_time_);

void cmd_wifi_(SerialCommands* sender)
{
    sender->GetSerial()->println("Current Wi-Fi connections:");
    sender->GetSerial()->print(WiFi.SSID());
    sender->GetSerial()->print(" (");
    sender->GetSerial()->print(WiFi.RSSI());
    sender->GetSerial()->println(" dBm)");

    const char *arg0 = sender->Next();
    if (arg0 != nullptr) {
        if(strcmp(arg0, "on") == 0) {
            sender->GetSerial()->println("Turning Wi-Fi on...");
            wifiOn = true;
        } else if (strcmp(arg0, "off") == 0) {
            sender->GetSerial()->println("Turning Wi-Fi off...");
            WiFi.disconnect(true);
            wifiOn = false;
        } else {
            sender->GetSerial()->println("Invalid argument. Expected: on or off");
        }
    }
}
SerialCommand cmd_wifi("wifi", cmd_wifi_);

void cmd_set_location_(SerialCommands* sender)
{
    const char* arg0 = sender->Next();
    const char* arg1 = sender->Next();
    if (arg0 == nullptr || arg1 == nullptr) {
        sender->GetSerial()->println("Invalid format. Expected: set_location <lat> <lon>");
        return;
    }
    char* endLat = nullptr;
    char* endLon = nullptr;
    double lat = strtod(arg0, &endLat);
    double lon = strtod(arg1, &endLon);
    if (endLat == arg0 || endLon == arg1 || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        sender->GetSerial()->println("Invalid values. Lat: -90..90, Lon: -180..180");
        return;
    }
    configLatitude  = lat;
    configLongitude = lon;
    saveConfig();
    sender->GetSerial()->printf("Location saved: %.6f / %.6f\n", configLatitude, configLongitude);
}
SerialCommand cmd_set_location("set_location", cmd_set_location_);

void cmd_set_options_(SerialCommands* sender)
{
    const char* arg0 = sender->Next();
    if (arg0 == nullptr) {
        sender->GetSerial()->println("Invalid format. Expected: set_options <value>");
        return;
    }
    char* end = nullptr;
    long value = strtol(arg0, &end, 0); // 0 = autodetect dec/hex/oct
    if (end == arg0 || value < 0 || value > 0x7FFFFFFF) {
        sender->GetSerial()->println("Invalid value for options.");
        return;
    }
    configDisplayOptions = (int) value;
    saveConfig();
    sender->GetSerial()->printf("Display options saved: %d\n", configDisplayOptions);
}
SerialCommand cmd_set_options("set_options", cmd_set_options_);

void cmd_config_(SerialCommands* sender)
{
    sender->GetSerial()->println("Current configuration:");
    sender->GetSerial()->printf("  Latitude:  %.6f\n", configLatitude);
    sender->GetSerial()->printf("  Longitude: %.6f\n", configLongitude);
    sender->GetSerial()->printf("  Auto location: %s\n", configAutoLocation ? "on" : "off");
    sender->GetSerial()->printf("  Options:   %d (0x%X)\n", configDisplayOptions, configDisplayOptions);
    sender->GetSerial()->printf("    [%c] darken_unlit    (1)\n",   (configDisplayOptions & 1) ? 'x' : ' ');
    sender->GetSerial()->printf("    [%c] bluish_tint     (2)\n",   (configDisplayOptions & 2) ? 'x' : ' ');
    sender->GetSerial()->printf("    [%c] use_nasa_model  (4)\n",   (configDisplayOptions & 4) ? 'x' : ' ');
    sender->GetSerial()->printf("    [%c] use_libration   (8)\n",   (configDisplayOptions & 8) ? 'x' : ' ');
}
SerialCommand cmd_config("config", cmd_config_);

void cmd_help(SerialCommands* sender)
{
  sender->GetSerial()->println("Available commands:");
  sender->GetSerial()->println("  help - Show this help message");
  sender->GetSerial()->println("  moon [HH:MM:SS | DD.MM.YYYY HH:MM:SS] - Display moon phase for given time (or current time if no argument)");
  sender->GetSerial()->println("  moon_run - Start dynamic moon display (updates every minute)");
  sender->GetSerial()->println("  wifi [on|off] - Turn WiFi on or off");
  sender->GetSerial()->println("  wifi_forget - Remove the Wi-Fi saved via the setup screen");
  sender->GetSerial()->println("  mac         - Show the Wi-Fi MAC address (for school network registration)");
  sender->GetSerial()->println("  auto_location on|off - Find the location automatically from the internet");
  sender->GetSerial()->println("  locate      - Look up the approximate location now");
  sender->GetSerial()->println("  set_time DD.MM.YYYY HH:MM:SS - Set system time (UTC)");
  sender->GetSerial()->println("  set_location <lat> <lon> - Save the location permanently (decimal degrees)");
  sender->GetSerial()->println("  set_options <value> - Save the display options permanently (bit field)");
  sender->GetSerial()->println("    Bits: 1=darken_unlit, 2=bluish_tint, 4=use_nasa_model, 8=use_libration");
  sender->GetSerial()->println("  config - Show the current configuration");
}
void cmd_wifi_forget_(SerialCommands* sender)
{
    wifiForgetSaved();
    sender->GetSerial()->println("Saved Wi-Fi network removed. The setup screen appears on the next start.");
}
SerialCommand cmd_wifi_forget("wifi_forget", cmd_wifi_forget_);

void cmd_mac_(SerialCommands* sender)
{
    sender->GetSerial()->printf("Wi-Fi MAC address: %s\n", WiFi.macAddress().c_str());
}
SerialCommand cmd_mac("mac", cmd_mac_);

void cmd_auto_location_(SerialCommands* sender)
{
    char* arg = sender->Next();
    if (arg == NULL) {
        sender->GetSerial()->printf("Auto location is %s. Use: auto_location on|off\n", configAutoLocation ? "on" : "off");
        return;
    }
    if (strcmp(arg, "on") == 0)       configAutoLocation = true;
    else if (strcmp(arg, "off") == 0) configAutoLocation = false;
    else {
        sender->GetSerial()->println("Use: auto_location on|off");
        return;
    }
    saveConfig();
    sender->GetSerial()->printf("Auto location is now %s\n", configAutoLocation ? "on" : "off");
}
SerialCommand cmd_auto_location("auto_location", cmd_auto_location_);

void cmd_locate_(SerialCommands* sender)
{
    sender->GetSerial()->println("Looking up the approximate location...");
    locationAutoUpdate(true);
}
SerialCommand cmd_locate("locate", cmd_locate_);

SerialCommand cmd_help_("help", cmd_help);

void setupSerialCommands() {
    serial_commands_.AddCommand(&cmd_help_);
    serial_commands_.AddCommand(&cmd_moon_);
    serial_commands_.AddCommand(&cmd_moon_run);
    serial_commands_.AddCommand(&cmd_set_time);
    serial_commands_.AddCommand(&cmd_wifi);
    serial_commands_.AddCommand(&cmd_wifi_forget);
    serial_commands_.AddCommand(&cmd_mac);
    serial_commands_.AddCommand(&cmd_auto_location);
    serial_commands_.AddCommand(&cmd_locate);
    serial_commands_.AddCommand(&cmd_set_location);
    serial_commands_.AddCommand(&cmd_set_options);
    serial_commands_.AddCommand(&cmd_config);
    serial_commands_.SetDefaultHandler(cmd_unrecognized);
}

// ── Setup & Loop ─────────────────────────────────────────────────────────────

void IRAM_ATTR updateEncoder() {
  int MSB = digitalRead(ENCODER_CLK);
  int LSB = digitalRead(ENCODER_DT);

  int encoded = (MSB << 1) | LSB;
  int sum = (lastEncoded << 2) | encoded;

  if (sum == 0b1101 || sum == 0b0100 || sum == 0b0010 || sum == 0b1011)
    encoderValue++;

  if (sum == 0b1110 || sum == 0b0111 || sum == 0b0001 || sum == 0b1000)
    encoderValue--;

  lastEncoded = encoded;
}

unsigned long lastMoonCalc = 60000;
unsigned long lastWifiCheck = 0;

void setup() {
    Serial.begin(115200);
    delay(300);

    loadConfig();

    init_display();

    pcf8574_init();

    pinMode(ENCODER_CLK, INPUT_PULLUP);
    pinMode(ENCODER_DT, INPUT_PULLUP);

    attachInterrupt(digitalPinToInterrupt(ENCODER_CLK), updateEncoder, CHANGE);
    attachInterrupt(digitalPinToInterrupt(ENCODER_DT), updateEncoder, CHANGE);

    // ---------- WIFI ----------
    WiFi.mode(WIFI_STA);
    Serial.printf("Wi-Fi MAC address: %s\n", WiFi.macAddress().c_str());

    // Network saved through the on-screen setup + optional fixed networks from credentials.h
    bool haveNetwork = wifiAddSavedNetwork();
    if (strlen(WIFI_SSID_1) > 0) { wifiMulti.addAP(WIFI_SSID_1, WIFI_PASSWORD_1); haveNetwork = true; }
    if (strlen(WIFI_SSID_2) > 0) { wifiMulti.addAP(WIFI_SSID_2, WIFI_PASSWORD_2); haveNetwork = true; }
    if (strlen(WIFI_SSID_3) > 0) { wifiMulti.addAP(WIFI_SSID_3, WIFI_PASSWORD_3); haveNetwork = true; }

    // Knob held while powering on = go straight to Wi-Fi setup.
    bool forceSetup = isEncoderButtonPressed();

    bool connected = haveNetwork && !forceSetup && wifiConnectAtBoot(25000);
    if (!connected) {
        wifiRunSetupPortal(haveNetwork, forceSetup);   // returns only by restarting once online
    }

    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET, NTP_SERVER);
    wifiWaitForTime(haveNetwork);   // shows a hint if the network gives no internet
    locationAutoUpdate(true);       // approximate location from the internet connection

    // ---------- TITLE SCREEN ----------
    gfx->fillScreen(0x0000);
    gfx->setTextColor(0xFFFF);
    gfx->setTextSize(4);

    gfx->setCursor(150, 150);
    gfx->print("Virtual");

    gfx->setCursor(130, 220);
    gfx->print("Moonphase");

    gfx->setCursor(150, 290);
    gfx->print("Display");

    delay(3000);

    setupSerialCommands();

    clearFB(rgb565(4, 4, 10));
    flushFB();
}

void loop() {
  static bool lastBtn = false;

  bool btn = isEncoderButtonPressed();

  if (btn && !lastBtn) {
    manualPhaseMode = !manualPhaseMode;

    if (manualPhaseMode) {
      manualPhase = 0.50f;

      noInterrupts();
      lastEncoderValue = encoderValue;
      interrupts();

      struct tm manualTm;
      memset(&manualTm, 0, sizeof(manualTm));

      clearFB(0x0000);
      calculateMoon(manualTm, false, true);
      flushFB();

      Serial.println("Manual phase mode ON");
    } else {
      currentMode = MODE_MOON;
      lastMoonCalc = 60000;
      Serial.println("Manual phase mode OFF");
    }

    delay(250);
  }

  lastBtn = btn;

  if (manualPhaseMode) {
    noInterrupts();
    long enc = encoderValue;
    interrupts();

    if (enc != lastEncoderValue) {
      int diff = enc - lastEncoderValue;
      lastEncoderValue = enc;

      manualPhase += diff * 0.005f;

      if (manualPhase < 0.0f) manualPhase = 0.0f;
      if (manualPhase > 1.0f) manualPhase = 1.0f;

      struct tm manualTm;
      memset(&manualTm, 0, sizeof(manualTm));

      clearFB(0x0000);
      calculateMoon(manualTm, false, true);
      flushFB();
    }

    serial_commands_.ReadSerial();
    delay(30);
    return;
  }

  if (wifiOn && millis() - lastWifiCheck > 1000) {
    wifiMulti.run(1000);
    lastWifiCheck = millis();
  }

  serial_commands_.ReadSerial();

  // Once a day: refresh the approximate location (e.g. after the display was moved).
  static unsigned long lastLocationCheck = 0;
  if (millis() - lastLocationCheck > 86400000UL) {
    lastLocationCheck = millis();
    locationAutoUpdate(false);
  }

  struct tm timeInfo;
  if (!manualPhaseMode && currentMode == MODE_MOON && getLocalTime(&timeInfo) && (millis() - lastMoonCalc > 60000)) {
    Serial.println("Updating moon display...");
    renderMoonToDisplay(timeInfo, false);
    lastMoonCalc = millis();
  }

  delay(100);
}
