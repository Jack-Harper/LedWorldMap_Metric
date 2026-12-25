// Two displays from Open-Meteo's current weather (free, no API key):
//   Temperature - a blue (cold) to yellow-orange (hot) map of the temperature
//   Weather     - the conditions: clear, cloud, fog, rain, snow, storms
// Both are this one class, made with temperature = true or false.
//
// Asks about every visible LED's own spot (geo_samples.h), in requests of 50
// locations.
#pragma once
#include <time.h>
#include "../core/module.h"
#include "../core/net_fetch.h"
#include "../core/geo_samples.h"

class WeatherModule : public Module {
  const bool isTemp;              // Temperature display (true) or Weather / conditions (false)
  static const int MAX_SAMPLES = GeoSamples::MAX;
  static const int CHUNK = 50;  // locations per request

  const GeoSamples* gs = nullptr;
  int nSamples = 0;
  float temp[MAX_SAMPLES];
  uint8_t code[MAX_SAMPLES];
  volatile bool haveData = false;

  int refreshMin = 60;

  uint32_t nextFetch = 0;
  time_t updatedAt = 0;
  String lastErr;

 public:
  explicit WeatherModule(bool temperature) : isTemp(temperature) {}
  const char* id() const override { return isTemp ? "temperature" : "weather"; }
  const char* name() const override { return isTemp ? "Temperature" : "Weather"; }
  const char* description() const override {
    return isTemp ? "Live temperature around the world."
                  : "Live weather conditions around the world.";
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
    float t[MAX_SAMPLES];
    uint8_t c[MAX_SAMPLES];
    for (int start = 0; start < nSamples; start += CHUNK) {
      int n = min(CHUNK, nSamples - start);
      if (!fetchChunk(start, n, t + start, c + start)) {
        nextFetch = millis() + 2 * 60000;      // try again in 2 minutes
        return;
      }
    }
    memcpy(temp, t, sizeof(float) * nSamples);
    memcpy(code, c, nSamples);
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
    for (int i = 0; i < NUM_LEDS; i++)
      leds[i] = isTemp ? tempColor(gs->blend(temp, i)) : conditionColor(code[gs->nn[i][0]]);
  }

  void describe(JsonArray f) override {
    Field::range(f, "refresh", "Update every", refreshMin, 45, 180, 15, " min");
    if (isTemp)
      Field::note(f, "Deep blue -20°C · blue -5°C · teal 5°C · green 13°C · yellow 20°C · orange 28°C+");
    else
      Field::note(f, "Yellow clear · gold partly cloudy · grey overcast · dim fog · light blue rain · white snow · deep blue storms");
    Field::note(f, "Data: Open-Meteo.");
  }
  void apply(JsonObjectConst v) override {
    readInt(v, "refresh", refreshMin);
    refreshMin = constrain(refreshMin, 45, 180);   // Open-Meteo free limit, see geo_samples.h
  }

  String status() override {
    if (!haveData) return lastErr.length() ? "Couldn't fetch weather: " + lastErr : "Fetching weather...";
    long ago = (time(nullptr) - updatedAt) / 60;
    String s = "Updated " + String(ago) + " min ago";
    if (isTemp) {
      float lo = 1e9, hi = -1e9;
      for (int k = 0; k < nSamples; k++) {
        lo = min(lo, temp[k]);
        hi = max(hi, temp[k]);
      }
      s += " - " + String(lo, 0) + "°C to " + String(hi, 0) + "°C";
    }
    if (lastErr.length()) s += " (last refresh failed: " + lastErr + ")";
    return s;
  }

 private:
  bool fetchChunk(int start, int n, float* tOut, uint8_t* cOut) {
    String lat, lon;
    gs->coordLists(start, n, lat, lon);
    String url = "https://api.open-meteo.com/v1/forecast?latitude=" + lat + "&longitude=" + lon +
                 "&current=temperature_2m,weather_code&timezone=GMT";
    JsonDocument filter;
    filter[0]["current"]["temperature_2m"] = true;
    filter[0]["current"]["weather_code"] = true;
    JsonDocument doc;
    String err = httpGetJson(url, doc, &filter);
    if (err.length()) {
      lastErr = err;
      return false;
    }
    JsonArray arr = doc.as<JsonArray>();
    if ((int)arr.size() != n) {
      lastErr = "unexpected reply";
      return false;
    }
    for (int k = 0; k < n; k++) {
      tOut[k] = arr[k]["current"]["temperature_2m"] | 0.0f;
      cOut[k] = arr[k]["current"]["weather_code"] | 0;
    }
    return true;
  }

  // Cold blue to hot yellow-orange (no red or purple). Tuned for gamma correction on.
  static CRGB tempColor(float t) {
    static const float stops[] = {-20, -5, 5, 13, 20, 28};
    static const CRGB cols[] = {CRGB(0, 60, 255), CRGB(0, 150, 255), CRGB(0, 210, 220),
                                CRGB(40, 235, 105), CRGB(255, 215, 60), CRGB(255, 165, 0)};
    const int n = 6;
    if (t <= stops[0]) return cols[0];
    for (int k = 1; k < n; k++) {
      if (t > stops[k]) continue;
      float part = (t - stops[k - 1]) / (stops[k] - stops[k - 1]);
      return blend(cols[k - 1], cols[k], (uint8_t)(part * 255));
    }
    return cols[n - 1];
  }

  static CRGB conditionColor(uint8_t c) {
    // WMO weather codes: https://open-meteo.com/en/docs (bottom of the page)
    const CRGB fog(35, 38, 45), rain(0, 130, 255), snow(210, 225, 255);
    if (c <= 1) return CRGB(255, 190, 30);              // clear
    if (c == 2) return CRGB(200, 150, 20);              // partly cloudy
    if (c == 3) return CRGB(60, 65, 75);                // overcast: dim, so it can't be mistaken for snow
    if (c >= 45 && c <= 48) return fog;
    if (c >= 51 && c <= 67) return rain;                // drizzle and rain
    if (c >= 71 && c <= 77) return snow;
    if (c >= 80 && c <= 82) return rain;                // showers
    if (c == 85 || c == 86) return snow;                // snow showers
    if (c >= 95) return CRGB(0, 50, 255);               // thunderstorm
    return fog;
  }
};
