#include <Arduino.h>
#include <time.h>
#include <math.h>
#include "moon_texture_480.h"
#include "astro.h"
#include "ephemeris.h"

// extern framebuffer function from main tab
extern void putpix(int x, int y, uint16_t c);

// Location (decimal degrees, east positive) and display options - persisted in Config.ino
extern double configLatitude;
extern double configLongitude;
extern int    configDisplayOptions;

// Display options
constexpr int OPTION_NONE = 0;
constexpr int OPTION_DARKEN_UNLIT = 1;
constexpr int OPTION_BLUISH_TINT = 2;

// ------------------------------------------------------------
// Tuning knobs
// ------------------------------------------------------------

// 1 = tint the Moon bluish while it is below the horizon (as in the original project).
// 0 = never tint.
#define TINT_BELOW_HORIZON 1

// Extra tilt added to the Moon image, in degrees (positive = counter-clockwise).
// The texture is north-up, so 0 is the expected value. If, when compared with a
// sky app, the Moon looks consistently tilted by the same amount, correct it here.
constexpr float ROTATION_TRIM_DEG = 0.0f;

// Geometry of the texture: the render circle (radius 250 px) covers the whole
// 480x480 texture; the Moon disc inside the texture has a radius of ~230 px
// on screen. The lit/dark boundary must be built for the real disc.
constexpr int   RENDER_R_PX  = 250;
constexpr float MOON_DISC_PX = 230.4f;

// ephemeris.cpp needs this to convert UTC to local calendar days. The system clock
// runs on UTC (see GMT_OFFSET_SEC in the main tab), so local == UTC for now.
void utcToLocal(time_t t, struct tm& out) {
  localtime_r(&t, &out);
}

// ------------------------------------------------------------
// Main moon calculation wrapper
// ------------------------------------------------------------

extern bool manualPhaseMode;
extern float manualPhase;

void drawMoon(float phase, float rotation, float mask, int options);

// timeinfo must be UTC.
void calculateMoon(const struct tm& timeinfo,
                   bool printInfo,
                   bool drawToDisplay = false)
{
  float illum;           // illuminated fraction 0..1
  float rotation = 0.0f; // tilt of the Moon image (radians)
  float mask     = 0.0f; // direction of the lit side (radians)
  int   options  = OPTION_DARKEN_UNLIT;

  if (manualPhaseMode) {
    // Knob mode: only the phase is controlled, lit side stays on the right.
    illum = manualPhase;
  } else {
    SkyState sky = computeSky(timeinfo);

    illum = (float)sky.phase;

    // Same angles as the original project: direction of the bright limb and tilt
    // of the lunar north pole, both relative to the observer's zenith.
    mask     = (float)(sky.chi - sky.q + M_PI / 2.0);
    rotation = (float)(sky.moonAxis.axis - sky.q) + ROTATION_TRIM_DEG * (float)astro::DEG2RAD;

#if TINT_BELOW_HORIZON
    if (sky.moonAzH.height < 0) {
      options |= OPTION_BLUISH_TINT;
    }
#endif

    if (printInfo) {
      Serial.printf("Phase: %s, %.1f%% lit\n", moonPhaseName(sky.phase, sky.waxing), sky.phase * 100.0);
      Serial.printf("Moon altitude: %.1f deg, azimuth: %.1f deg\n",
                    sky.moonAzH.height * astro::RAD2DEG, sky.moonAzH.azimuth * astro::RAD2DEG);
      Serial.printf("Bright limb angle (mask): %.1f deg, image tilt (rotation): %.1f deg\n",
                    mask * astro::RAD2DEG, rotation * astro::RAD2DEG);
    }
  }

  if (printInfo) {
    Serial.print("Manual mode: ");
    Serial.println(manualPhaseMode ? "ON" : "OFF");

    Serial.print("Illumination: ");
    Serial.println(illum, 4);
  }

  if (drawToDisplay) {
    drawMoon(illum, rotation, mask, options);
  }
}

// ------------------------------------------------------------
// Moon renderer
// ------------------------------------------------------------

void drawMoon(float phase,
              float rotation,
              float mask,
              int options)
{
  const int r = RENDER_R_PX;
  const int outCX = 240;
  const int outCY = 240;

  // Terminator ellipse, built for the real Moon disc.
  const float disc2 = MOON_DISC_PX * MOON_DISC_PX;
  const float b = disc2;
  float a = disc2;

  if (phase > 0.5f) {
    float k = phase * 2.0f - 1.0f;
    a *= k * k;
  } else {
    float k = 1.0f - phase * 2.0f;
    a *= k * k;
  }

  const float cosMask = cosf(-mask);
  const float sinMask = sinf(-mask);
  const float cosRot  = cosf(-rotation);
  const float sinRot  = sinf(-rotation);
  const float texScale = 479.0f / (2.0f * r);

  for (int y = -r; y <= r; y++) {

    for (int x = -r; x <= r; x++) {

      if (x * x + y * y > r * r)
        continue;

      int screenX = outCX + x;
      int screenY = outCY + y;

      // Texture lookup, rotated by the Moon's tilt.
      float tx = x * cosRot + y * sinRot + r;
      float ty = -x * sinRot + y * cosRot + r;

      int texX = constrain((int)(tx * texScale + 0.5f), 0, 479);
      int texY = constrain((int)(ty * texScale + 0.5f), 0, 479);

      uint16_t pixelColor =
          pgm_read_word(&moonTexture480[texY * 480 + texX]);

      float fr = ((pixelColor >> 11) & 0x1F) / 31.0f;
      float fg = ((pixelColor >>  5) & 0x3F) / 63.0f;
      float fb = ( pixelColor        & 0x1F) / 31.0f;

      // warm tint
      fr = min(fr * 1.10f, 1.0f);
      fg = min(fg * 1.04f, 1.0f);
      fb = fb * 0.86f;

      // Position relative to the lit side / terminator (float, no int truncation)
      float conditionX = x * cosMask + y * sinMask;
      float conditionY = -x * sinMask + y * cosMask;

      float ellipse =
          conditionX * conditionX * b +
          conditionY * conditionY * a -
          a * b;

      bool pixelActive;

      if (phase > 0.5f)
        pixelActive = conditionX >= 0 || ellipse <= 0;
      else
        pixelActive = conditionX >= 0 && ellipse > 0;

      if (!pixelActive) {

        if (options & OPTION_DARKEN_UNLIT) {
          fr *= 0.16f;
          fg *= 0.16f;
          fb *= 0.18f;
        } else {
          continue;
        }
      }

      if (options & OPTION_BLUISH_TINT) {
        fr *= 0.70f;
        fg *= 0.70f;
        fb = min(fb * 0.90f + 0.12f, 1.0f);
      }

      pixelColor =
          ((uint16_t)(fr * 31.0f + 0.01f) << 11) |
          ((uint16_t)(fg * 63.0f + 0.01f) << 5 ) |
           (uint16_t)(fb * 31.0f + 0.01f);

      putpix(screenX, screenY, pixelColor);
    }

    yield();
  }
}
