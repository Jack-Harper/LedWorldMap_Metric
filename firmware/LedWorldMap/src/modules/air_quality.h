// Air quality around the world, from the Open-Meteo Air Quality API (free for
// non-commercial use, no key). Data: CAMS (Copernicus Atmosphere Monitoring
// Service) global forecast, ~45 km resolution, refreshed every 12 hours; the
// "current" value is the model's value for this hour.
//
// Asks about every visible LED's own spot (geo_samples.h), like Temperature
// and Weather.
#pragma once
#include <time.h>
#include "../core/module.h"
#include "../core/net_fetch.h"
#include "../core/geo_samples.h"

class AirQualityModule : public Module {
  static const int MAX_SAMPLES = GeoSamples::MAX;
  static const int CHUNK = 50;  // locations per request

  // The three scales you can choose from
  enum { US, EU, PM25, SCALE_COUNT };
  struct Scale {
    const char* id;
    const char* name;
    const char* unit;
    const char* apiField;         // its name in Open-Meteo's reply
    float limits[6];              // where the official categories start
    CRGB colors[6];               // LED-friendly versions of the official colors
    const char* legend;
    // for the Custom colors: "clean below" and "polluted from"
    const char* lowKey;
    const char* highKey;
    float low, high;
    float sliderMax, sliderStep;
  };
  Scale scales[SCALE_COUNT] = {
    {"us", "US AQI", "", "us_aqi", {0, 50, 100, 150, 200, 300},
     {CRGB(40, 235, 105), CRGB(255, 205, 20), CRGB(255, 130, 0), CRGB(255, 0, 0), CRGB(140, 40, 255), CRGB(170, 0, 20)},
     "Green good · yellow moderate · orange unhealthy for some · red unhealthy · violet very unhealthy · dark red hazardous.",
     "low_us", "high_us", 35, 100, 300, 5},
    {"eu", "European AQI", "", "european_aqi", {0, 20, 40, 60, 80, 100},
     {CRGB(0, 175, 255), CRGB(40, 235, 105), CRGB(255, 205, 20), CRGB(255, 0, 0), CRGB(170, 0, 20), CRGB(140, 40, 255)},
     "Sky blue good · green fair · yellow moderate · red poor · dark red very poor · violet extremely poor.",
     "low_eu", "high_eu", 20, 60, 150, 5},
    {"pm25", "PM2.5", " µg/m³", "pm2_5", {0, 9, 35.4f, 55.4f, 125.4f, 225.4f},
     {CRGB(40, 235, 105), CRGB(255, 205, 20), CRGB(255, 130, 0), CRGB(255, 0, 0), CRGB(140, 40, 255), CRGB(170, 0, 20)},
     "Green good · yellow moderate · orange unhealthy for some · red unhealthy · violet very unhealthy · dark red hazardous.",
     "low_pm25", "high_pm25", 9, 35, 150, 1},
  };

  // One list of values per scale, one value per sample; -1 = no data
  typedef float Values[SCALE_COUNT][MAX_SAMPLES];
  Values values;
  volatile bool haveData = false;
  const GeoSamples* gs = nullptr;
  int nSamples = 0;

  // Settings
  String show = "us";                    // which scale
  bool custom = false;                   // your own thresholds and colors, instead of the official ones
  CRGB cleanColor = CRGB(40, 235, 105), midColor = CRGB(255, 165, 0), badColor = CRGB(255, 0, 0);
  int cleanBri = 100;                    // % brightness of clean areas
  int refreshMin = 60;

  uint32_t nextFetch = 0;
  time_t updatedAt = 0;
  String lastErr;

 public:
  const char* id() const override { return "airquality"; }
  const char* name() const override { return "Air Quality"; }
  const char* description() const override {
    return "Air quality around the world.";
  }

  void begin() override {
    gs = &geoSamples();
    nSamples = gs->n;
  }

  void activate() override {
    if (!haveData || time(nullptr) - updatedAt > refreshMin * 60) nextFetch = millis();
  }

  bool loading() const override { return busy || !haveData; }

  void background() override {
    if ((int32_t)(millis() - nextFetch) < 0) return;
    FetchGuard guard(busy);
    Values fresh;
    for (int start = 0; start < nSamples; start += CHUNK) {
      int n = min(CHUNK, nSamples - start);
      if (!fetchChunk(start, n, fresh)) {
        nextFetch = millis() + 3 * 60000;      // try again in 3 minutes
        return;
      }
    }
    memcpy(values, fresh, sizeof(values));
    haveData = true;
    updatedAt = time(nullptr);
    lastErr = "";
    nextFetch = millis() + (uint32_t)refreshMin * 60000;
  }

  void render(CRGB* leds, uint32_t ms) override {
    if (!haveData) {   // waiting for the first data
      loadingShimmer(leds, ms);
      return;
    }
    const float* v = shownValues();
    for (int i = 0; i < NUM_LEDS; i++) {
      float x = gs->blend(v, i, 0, -1);
      if (x < 0) {                             // no data here
        leds[i] = CRGB(4, 4, 6);
        continue;
      }
      int level;
      CRGB c = color(x, level);
      if (level == 0 && cleanBri < 100) c.nscale8_video(cleanBri * 255 / 100);
      leds[i] = c;
    }
  }

  void describe(JsonArray f) override {
    JsonArray o = Field::select(f, "show", "Show", show);
    for (const Scale& s : scales) Field::option(o, s.id, s.name);
    JsonArray sc = Field::select(f, "scheme", "Colors", custom ? "custom" : "categories");
    Field::option(sc, "categories", "Official");
    Field::option(sc, "custom", "Custom");

    // Settings that don't matter right now are kept, but not shown.
    for (const Scale& s : scales) {
      if (custom && show == s.id) {
        Field::range(f, s.lowKey, "Clean below", s.low, 0, s.sliderMax, s.sliderStep, s.unit);
        Field::range(f, s.highKey, "Polluted from", s.high, s.sliderStep, s.sliderMax, s.sliderStep, s.unit);
      } else {
        Field::hidden(f, s.lowKey, s.low);
        Field::hidden(f, s.highKey, s.high);
      }
    }
    if (custom) {
      Field::color(f, "cleanColor", "Clean", cleanColor);
      Field::color(f, "midColor", "In between", midColor);
      Field::color(f, "badColor", "Polluted", badColor);
    } else {
      Field::hidden(f, "cleanColor", colorToHex(cleanColor));
      Field::hidden(f, "midColor", colorToHex(midColor));
      Field::hidden(f, "badColor", colorToHex(badColor));
    }

    Field::range(f, "cleanBri", "Clean area brightness", cleanBri, 0, 100, 5, "%");
    Field::range(f, "refresh", "Update every", refreshMin, 45, 240, 15, " min");
    Field::note(f, custom ? "Lower the thresholds to light up more of the map." : scale().legend);
    Field::note(f, "Data: CAMS (Copernicus) via Open-Meteo.");
  }

  void apply(JsonObjectConst v) override {
    readString(v, "show", show);
    String colors = custom ? "custom" : "categories";
    readString(v, "scheme", colors);
    custom = colors == "custom";
    for (Scale& s : scales) {
      readFloat(v, s.lowKey, s.low);
      readFloat(v, s.highKey, s.high);
      if (s.high <= s.low) s.high = s.low + s.sliderStep;   // keep "polluted from" above "clean below"
    }
    readColor(v, "cleanColor", cleanColor);
    readColor(v, "midColor", midColor);
    readColor(v, "badColor", badColor);
    readInt(v, "cleanBri", cleanBri);
    cleanBri = constrain(cleanBri, 0, 100);
    readInt(v, "refresh", refreshMin);
    refreshMin = constrain(refreshMin, 45, 240);   // Open-Meteo free limit, see geo_samples.h
  }

  String status() override {
    if (!haveData) return lastErr.length() ? "Couldn't fetch air quality: " + lastErr : "Fetching air quality...";
    const float* v = shownValues();
    float lo = 1e9, hi = -1;
    int bad = 0, n = 0;
    for (int s = 0; s < nSamples; s++) {
      if (v[s] < 0) continue;
      n++;
      lo = min(lo, v[s]);
      hi = max(hi, v[s]);
      int level;
      color(v[s], level);
      if (level >= 3) bad++;
    }
    const char* what = custom ? "above your polluted threshold" : "unhealthy";
    long ago = (time(nullptr) - updatedAt) / 60;
    String s = "Updated " + String(ago) + " min ago - " + String(lo, 0) + " to " + String(hi, 0) + scale().unit;
    if (n) s += String(", ") + what + " at " + String(bad * 100 / n) + "% of points";
    if (lastErr.length()) s += " (last refresh failed: " + lastErr + ")";
    return s;
  }

 private:
  int scaleIndex() const {
    for (int k = 0; k < SCALE_COUNT; k++)
      if (show == scales[k].id) return k;
    return US;
  }
  const Scale& scale() const { return scales[scaleIndex()]; }
  const float* shownValues() const { return values[scaleIndex()]; }

  // Get the values of samples [start, start+n)
  bool fetchChunk(int start, int n, Values& out) {
    String lat, lon;
    gs->coordLists(start, n, lat, lon);
    String url = "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=" + lat + "&longitude=" + lon +
                 "&current=us_aqi,european_aqi,pm2_5&timezone=GMT";
    JsonDocument filter;
    for (const Scale& s : scales) filter[0]["current"][s.apiField] = true;
    JsonDocument doc;
    String err = httpGetJson(url, doc, &filter);
    if (err.length()) {
      lastErr = err;
      return false;
    }
    JsonArray places = doc.as<JsonArray>();
    if ((int)places.size() != n) {
      lastErr = "unexpected reply";
      return false;
    }
    for (int k = 0; k < n; k++) {
      for (int s = 0; s < SCALE_COUNT; s++) {
        JsonVariant value = places[k]["current"][scales[s].apiField];
        out[s][start + k] = value.is<float>() ? value.as<float>() : -1;     // null = no data
      }
    }
    return true;
  }

  // Color for a value on the chosen scale. level: 0 = clean / good, 3 and up = unhealthy
  CRGB color(float x, int& level) const {
    return custom ? customColor(x, level) : officialColor(x, level);
  }

  // Clean and polluted colors with a blend in between
  CRGB customColor(float x, int& level) const {
    const Scale& s = scale();
    if (x < s.low) {
      level = 0;
      return cleanColor;
    }
    if (x >= s.high) {
      level = 3;
      return badColor;
    }
    float t = (x - s.low) / (s.high - s.low);
    level = t < 0.5f ? 1 : 2;
    return t < 0.5f ? blend(cleanColor, midColor, (uint8_t)(t * 2 * 255))
                    : blend(midColor, badColor, (uint8_t)((t - 0.5f) * 2 * 255));
  }

  // The category's color, moving towards the next one in the upper half of the category
  CRGB officialColor(float x, int& level) const {
    const Scale& s = scale();
    level = 0;
    for (int k = 1; k < 6; k++)
      if (x >= s.limits[k]) level = k;
    if (level == 5) return s.colors[5];
    float t = (x - s.limits[level]) / (s.limits[level + 1] - s.limits[level]);
    if (t < 0.5f) return s.colors[level];
    return blend(s.colors[level], s.colors[level + 1], (uint8_t)((t - 0.5f) * 2 * 160));
  }
};
