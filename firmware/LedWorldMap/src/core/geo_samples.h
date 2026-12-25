// The places the data displays ask about (Temperature, Weather, Air Quality):
// one per LED that shines through a hole (241 on this board), so every visible
// LED shows the data for its own spot. LEDs hidden behind the wood get no
// sample of their own and blend their 3 nearest samples instead (they can't be
// seen, but this keeps transitions and the preview sensible).
//
// Open-Meteo's free tier allows 10,000 locations a day, so with 241 samples a
// display may refresh at most every ~35 minutes; the modules allow 45 at least.
#pragma once
#include "module.h"

struct GeoSamples {
  static const int MAX = NUM_LEDS;
  int n = 0;
  uint16_t led[MAX];            // LED index of each sample
  uint8_t nn[NUM_LEDS][3];      // 3 nearest samples per LED
  float wt[NUM_LEDS][3];        // and their blend weights (sum to 1)

  // Comma-separated lat / lon lists for samples [start, start+count), for API URLs.
  void coordLists(int start, int count, String& lat, String& lon) const {
    lat = "";
    lon = "";
    for (int k = 0; k < count; k++) {
      const LedPos& p = LED_POS[led[start + k]];
      if (k) {
        lat += ',';
        lon += ',';
      }
      lat += String(p.lat, 2);
      lon += String(p.lon, 2);
    }
  }

  // Blend per-sample values for one LED. Samples with value < missingBelow
  // are skipped; returns `fallback` if all three are missing.
  float blend(const float* v, int i, float missingBelow = -1e8f, float fallback = 0) const {
    float sum = 0, w = 0;
    for (int k = 0; k < 3; k++) {
      float x = v[nn[i][k]];
      if (x < missingBelow) continue;
      sum += x * wt[i][k];
      w += wt[i][k];
    }
    return w > 0 ? sum / w : fallback;
  }

  // Choose the sample points and work out every LED's 3 nearest ones.
  void build() {
    float* x = new float[NUM_LEDS * 4];  // unit vectors (4th slot unused)
    for (int i = 0; i < NUM_LEDS; i++) {
      float la = LED_POS[i].lat * D2R, lo = LED_POS[i].lon * D2R;
      x[i * 4] = cosf(la) * cosf(lo);
      x[i * 4 + 1] = cosf(la) * sinf(lo);
      x[i * 4 + 2] = sinf(la);
      x[i * 4 + 3] = 1e9f;
    }
    n = 0;
    for (int i = 0; i < NUM_LEDS && n < MAX; i++)
      if (LED_VISIBLE[i]) led[n++] = i;
    for (int i = 0; i < NUM_LEDS; i++) {
      float distance[3] = {1e9f, 1e9f, 1e9f};   // of the 3 nearest samples, nearest first
      int nearest[3] = {0, 0, 0};
      for (int s = 0; s < n; s++) {
        float d = chord2(x, i, led[s]);
        int k = 3;                              // where it goes in that top 3
        while (k > 0 && d < distance[k - 1]) k--;
        for (int m = 2; m > k; m--) {
          distance[m] = distance[m - 1];
          nearest[m] = nearest[m - 1];
        }
        if (k < 3) {
          distance[k] = d;
          nearest[k] = s;
        }
      }
      float sum = 0;
      for (int k = 0; k < 3; k++) {
        nn[i][k] = nearest[k];
        wt[i][k] = 1.0f / (distance[k] + 1e-4f);
        sum += wt[i][k];
      }
      for (int k = 0; k < 3; k++) wt[i][k] /= sum;
      // a visible LED is its own sample: it shows exactly that value (the other
      // two stay as fallbacks when its own value is missing)
      if (distance[0] == 0) {
        wt[i][0] = 1;
        wt[i][1] = wt[i][2] = 1e-6f;
      }
    }
    delete[] x;
  }

 private:
  // Squared straight-line distance between two LEDs on a globe of radius 1:
  // enough to compare distances, and much faster than the real one.
  static float chord2(const float* x, int a, int b) {
    float dx = x[a * 4] - x[b * 4], dy = x[a * 4 + 1] - x[b * 4 + 1], dz = x[a * 4 + 2] - x[b * 4 + 2];
    return dx * dx + dy * dy + dz * dz;
  }
};

// The one shared instance, built on first use (at boot, from a module's begin()).
inline GeoSamples& geoSamples() {
  static GeoSamples g;
  static bool built = false;
  if (!built) { g.build(); built = true; }
  return g;
}
