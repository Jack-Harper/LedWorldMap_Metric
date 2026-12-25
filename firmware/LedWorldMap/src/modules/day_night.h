// Lights the half of the world that is in daylight right now, with a glowing
// sunrise/sunset band and a dim night side. Needs internet time (NTP).
#pragma once
#include <time.h>
#include "../core/module.h"

class DayNightModule : public Module {
  CRGB dayColor = CRGB(255, 185, 40);      // warm sunlight yellow
  CRGB twilightColor = CRGB(255, 95, 20);
  CRGB nightColor = CRGB(10, 25, 110);
  bool demo = false;            // time-lapse: one day per minute
  double demoBase = 0;
  uint32_t demoStartMs = 0;
  float sunLat = 0, sunLon = 0;
  bool timeOk = false;

 public:
  const char* id() const override { return "daynight"; }
  const char* name() const override { return "Day & Night"; }
  const char* description() const override {
    return "Where the sun is up right now.";
  }

  // Sub-solar point (where the sun is straight overhead) for a UNIX time.
  static void sunPosition(double t, float& lat, float& lon) {
    double d = (t - 946728000.0) / 86400.0;                  // days since J2000
    double g = fmod(357.529 + 0.98560028 * d, 360.0) * DEG_TO_RAD;
    double q = fmod(280.459 + 0.98564736 * d, 360.0);
    double L = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * DEG_TO_RAD;
    double e = (23.439 - 0.00000036 * d) * DEG_TO_RAD;
    double ra = atan2(cos(e) * sin(L), cos(L)) * RAD_TO_DEG;
    double dec = asin(sin(e) * sin(L)) * RAD_TO_DEG;
    double eqt = q - ra;                                     // equation of time, degrees
    while (eqt > 180) eqt -= 360;
    while (eqt < -180) eqt += 360;
    double utcH = fmod(t, 86400.0) / 3600.0;
    double sl = -15.0 * (utcH - 12.0 + eqt / 15.0);
    while (sl > 180) sl -= 360;
    while (sl < -180) sl += 360;
    lat = dec;
    lon = sl;
  }

  void activate() override { startDemo(); }

  void render(CRGB* leds, uint32_t ms) override {
    timeOk = clockIsSet();
    if (!timeOk) {                         // no clock yet: slow blue breathing
      fill_solid(leds, NUM_LEDS, CRGB(0, 0, beatsin8(12, 8, 60)));
      return;
    }
    double t = demo ? demoBase + (ms - demoStartMs) * 1.44     // 1.44 s per ms = 1 day/min
                    : (double)time(nullptr);
    sunPosition(t, sunLat, sunLon);
    float sinSunLat = sinf(sunLat * D2R), cosSunLat = cosf(sunLat * D2R);
    for (int i = 0; i < NUM_LEDS; i++) {
      float lat = LED_POS[i].lat * D2R;
      float h = (LED_POS[i].lon - sunLon) * D2R;
      // how high the sun is, in degrees above the horizon
      float el = asinf(sinf(lat) * sinSunLat + cosf(lat) * cosSunLat * cosf(h)) * R2D;
      CRGB c;
      if (el >= 6) c = dayColor;
      else if (el >= 0) c = blend(twilightColor, dayColor, (uint8_t)(el / 6 * 255));
      else if (el >= -8) c = blend(nightColor, twilightColor, (uint8_t)((el + 8) / 8 * 255));
      else c = nightColor;
      leds[i] = c;
    }
  }

  void describe(JsonArray f) override {
    Field::color(f, "day", "Daylight", dayColor);
    Field::color(f, "twilight", "Sunrise / sunset", twilightColor);
    Field::color(f, "night", "Night", nightColor);
    Field::toggle(f, "demo", "Time-lapse (a day per minute)", demo);
  }
  void apply(JsonObjectConst v) override {
    readColor(v, "day", dayColor);
    readColor(v, "twilight", twilightColor);
    readColor(v, "night", nightColor);
    bool was = demo;
    readBool(v, "demo", demo);
    if (demo && !was) startDemo();
  }
  String status() override {
    if (!timeOk) return "Waiting for internet time...";
    char b[80];
    snprintf(b, sizeof(b), "Sun overhead at %.1f°%c, %.1f°%c%s",
             fabsf(sunLat), sunLat >= 0 ? 'N' : 'S', fabsf(sunLon), sunLon >= 0 ? 'E' : 'W',
             demo ? " (time-lapse)" : "");
    return b;
  }

 private:
  void startDemo() {
    demoBase = (double)time(nullptr);
    demoStartMs = millis();
  }
};
