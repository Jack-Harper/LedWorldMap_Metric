// Recent earthquakes from the USGS Earthquake Hazards Program (free, no key).
// Each quake lights its nearest LED in red, brighter for bigger quakes. With
// Ripples on, the quakes take turns sending out a red ripple sized by their
// magnitude (a brand-new quake ripples straight away); with Ripples off, each
// quake's dot slowly glows and fades instead.
//
// Data comes from the USGS event query service in its plain-text format: one
// quake per line, fields separated by '|'. It's much smaller than GeoJSON and
// is read line by line; the (slow) nearest-LED lookup happens after the
// download. A download that is cut off (fewer bytes than announced, or ending
// mid-line) counts as failed: the previous list stays and it retries later.
#pragma once
#include <time.h>
#include "../core/module.h"
#include "../core/net_fetch.h"

class EarthquakesModule : public Module {
  struct Quake { float lat, lon, mag; uint32_t t; int16_t led; };
  static const int MAX_QUAKES = 400;
  Quake bufA[MAX_QUAKES], bufB[MAX_QUAKES];
  Quake* volatile shown = bufA;
  volatile int shownCount = 0;
  volatile bool haveData = false;

  // new quakes found by background(), drawn as ripples by render()
  static const int QN = 8;
  volatile int16_t qLed[QN];
  volatile float qMag[QN];
  volatile uint8_t qHead = 0;
  uint8_t qTail = 0;

  struct Ripple { float x, y, r, maxR; bool on; };
  static const int MAX_RIPPLES = 12;
  Ripple rip[MAX_RIPPLES];
  uint32_t lastMs = 0, lastTurn = 0;
  int turn = 0;                 // which quake ripples next

  float minMag = 5;             // smallest magnitude shown: a USGS class (3 Minor ... 7 Major)
  String range = "week";        // hour / day / 3days / week
  bool ripples = true;
  CRGB landColor = CRGB(12, 30, 45);

  uint32_t nextFetch = 0, newestSeen = 0;
  time_t updatedAt = 0;
  struct Biggest { float mag = -10; uint32_t t = 0; char place[72] = ""; };
  Biggest biggest;              // for the status line
  char lastErr[48] = "";

 public:
  const char* id() const override { return "earthquakes"; }
  const char* name() const override { return "Earthquakes"; }
  const char* description() const override {
    return "Recent earthquakes around the world.";
  }

  void activate() override {
    nextFetch = millis();
    for (int k = 0; k < MAX_RIPPLES; k++) rip[k].on = false;
    turn = 0;
  }

  bool loading() const override { return busy || !haveData; }

  void background() override {
    if ((int32_t)(millis() - nextFetch) < 0) return;
    FetchGuard guard(busy);
    if (!clockIsSet()) {              // the query needs the current time
      nextFetch = millis() + 5000;
      return;
    }
    // Fill the list that isn't being shown, then switch to it.
    Quake* list = (shown == bufA) ? bufB : bufA;
    Biggest found;
    int n = 0;
    String err = download(list, n, found);
    if (err.length()) {               // keep showing the previous list
      strlcpy(lastErr, err.c_str(), sizeof(lastErr));
      nextFetch = millis() + 2 * 60000;
      return;
    }

    uint32_t newest = newestSeen;
    for (int k = 0; k < n; k++) {
      Quake& q = list[k];
      q.led = nearestLed(q.lat, q.lon);
      if (q.t > newest) newest = q.t;
      if (newestSeen && q.t > newestSeen) queueRipple(q.led, q.mag);   // arrived since the last fetch
    }
    time_t now = time(nullptr);
    newestSeen = newest ? newest : (uint32_t)now;   // nothing yet: anything after now is new

    shownCount = 0;
    shown = list;
    shownCount = n;
    biggest = found;
    lastErr[0] = 0;
    haveData = true;
    updatedAt = now;
    bool shortRange = range == "hour" || range == "day";
    nextFetch = millis() + (shortRange ? 3 : 10) * 60000UL;
  }

  void render(CRGB* leds, uint32_t ms) override {
    uint32_t dt = lastMs ? ms - lastMs : 0;
    if (dt > 100) dt = 100;
    lastMs = ms;
    fill_solid(leds, NUM_LEDS, landColor);
    if (!haveData) {   // waiting for the first data
      loadingShimmer(leds, ms);
      return;
    }
    uint32_t now = (uint32_t)time(nullptr);
    uint32_t window = windowSeconds();
    const Quake* qs = shown;
    int n = shownCount;

    // Ripples on: every 0.5 s the next quake (newest first) sends out a ripple.
    // Ripples off: each dot slowly glows and fades, out of step with the others.
    if (ripples && n > 0 && ms - lastTurn > 500) {
      lastTurn = ms;
      if (turn >= n) turn = 0;
      startRipple(qs[turn].led, qs[turn].mag);
      turn++;
    }

    for (int k = n - 1; k >= 0; k--) {              // oldest first, so newer ones win
      const Quake& q = qs[k];
      uint32_t age = now > q.t ? now - q.t : 0;
      float a = clamp01((float)age / window);                    // 0 = just now, 1 = oldest
      float m = clamp01((q.mag - minMag) / (7.5f - minMag));     // 0 = smallest, 1 = M7.5 and up
      float bri = (0.7f + 0.3f * m) * (1 - 0.35f * a);           // bigger = brighter, older = dimmer
      CRGB c(255, 0, 0);
      c.nscale8_video((uint8_t)(bri * 255));
      if (!ripples) c.nscale8_video(beatsin8(16, 40, 255, 0, k * 37));   // glow and fade
      leds[q.led] = c;      // replaces the background, so it shows on any "rest of the map" color
    }

    // new quakes from the background task
    while (qTail != qHead) {
      if (ripples) startRipple(qLed[qTail], qMag[qTail]);
      qTail = (qTail + 1) % QN;
    }
    // draw ripples
    float s = dt / 1000.0f;
    for (int r = 0; r < MAX_RIPPLES; r++) {
      Ripple& p = rip[r];
      if (!p.on) continue;
      p.r += 4 * s;                 // ring speed: 4 grid cells a second
      if (p.r > p.maxR) { p.on = false; continue; }
      float fade = 1 - p.r / p.maxR;
      for (int i = 0; i < NUM_LEDS; i++) {
        float dx = LED_POS[i].col - p.x, dy = LED_POS[i].row - p.y;
        float d = fabsf(sqrtf(dx * dx + dy * dy) - p.r);
        if (d < 1) {
          // blend toward red (not add): adding red to white would stay white
          leds[i] = blend(leds[i], CRGB(255, 0, 0), (uint8_t)((1 - d) * fade * 255));
        }
      }
    }
  }

  void describe(JsonArray f) override {
    // USGS magnitude classes (Great, 8+, is about one quake a year, so it's left out)
    JsonArray m = Field::select(f, "minMag", "Magnitude", String((int)minMag));
    Field::option(m, "3", "Minor (3+)");
    Field::option(m, "4", "Light (4+)");
    Field::option(m, "5", "Moderate (5+)");
    Field::option(m, "6", "Strong (6+)");
    Field::option(m, "7", "Major (7+)");
    JsonArray r = Field::select(f, "range", "Time range", range);
    Field::option(r, "hour", "Past hour");
    Field::option(r, "day", "Past 24 hours");
    Field::option(r, "3days", "Past 3 days");
    Field::option(r, "week", "Past week");
    Field::toggle(f, "ripples", "Ripples", ripples);
    Field::color(f, "land", "Rest of the map", landColor);
    Field::note(f, "Bigger quakes are brighter. Quakes at sea show on the nearest coast. Data: USGS.");
  }
  void apply(JsonObjectConst v) override {
    float oldMag = minMag;
    String oldRange = range;
    if (v["minMag"].is<const char*>()) minMag = String(v["minMag"].as<const char*>()).toFloat();
    else readFloat(v, "minMag", minMag);            // older saved settings: a number such as 4.5
    readString(v, "range", range);
    minMag = constrain(floorf(minMag), 3.0f, 7.0f);  // round down to its class
    if (range != "hour" && range != "day" && range != "3days" && range != "week") range = "week";
    readBool(v, "ripples", ripples);
    readColor(v, "land", landColor);
    if (minMag != oldMag || range != oldRange) {   // fetch now, don't ripple everything in it
      newestSeen = 0;
      nextFetch = millis();
    }
  }

  String status() override {
    if (!haveData)
      return lastErr[0] ? String("Couldn't fetch earthquakes: ") + lastErr : String("Fetching earthquakes...");
    int n = shownCount;
    String s = String(n) + (n == 1 ? " earthquake" : " earthquakes");
    if (n) {
      s += " - largest M" + String(biggest.mag, 1);
      if (biggest.place[0]) s += String(", ") + biggest.place;
      s += " (" + ago((uint32_t)time(nullptr) - biggest.t) + ")";
    }
    if (n >= MAX_QUAKES) s += " (the newest " + String(MAX_QUAKES) + ")";
    if (lastErr[0]) s += String(" - last refresh failed: ") + lastErr;
    return s;
  }

 private:
  uint32_t windowSeconds() const {
    if (range == "hour") return 3600;
    if (range == "day") return 86400;
    if (range == "3days") return 3 * 86400;
    return 7 * 86400;
  }

  // Get the quakes from the USGS into list. Sets n and the biggest one, and
  // returns "" or what went wrong.
  String download(Quake* list, int& n, Biggest& found) const {
    time_t from = time(nullptr) - windowSeconds();
    struct tm utc;
    gmtime_r(&from, &utc);
    char start[24];
    strftime(start, sizeof(start), "%Y-%m-%dT%H:%M:%S", &utc);
    String url = String("https://earthquake.usgs.gov/fdsnws/event/1/query?format=text&orderby=time&limit=") +
                 MAX_QUAKES + "&minmagnitude=" + String(minMag, 1) + "&starttime=" + start;

    bool sawHeader = false;
    auto takeLine = [&](const String& line) {
      if (line.startsWith("#")) sawHeader = true;    // "#EventID|Time|..."
      String place;
      if (n >= MAX_QUAKES || !parseLine(line, list[n], place)) return;
      const Quake& q = list[n++];
      if (q.mag > found.mag) {
        found.mag = q.mag;
        found.t = q.t;
        strlcpy(found.place, place.c_str(), sizeof(found.place));
      }
    };
    String cutOff;
    String err = httpGetStream(url, [&](Stream& s, int size) { cutOff = readLines(s, size, takeLine); }, 20000);
    if (err == "HTTP 204") return "";                // the service's answer for "no quakes"
    if (err.length()) return err;
    if (cutOff.length()) return cutOff;
    if (!sawHeader && n == 0) return "unexpected reply";
    return "";
  }

  // Read a reply line by line. size = its length, or -1 if the server didn't
  // say. Returns "", or a message if the reply ended too early.
  template <class LineHandler>
  static String readLines(Stream& s, int size, LineHandler handleLine) {
    String line;
    for (int got = 0; size < 0 || got < size; got++) {
      char ch;
      if (s.readBytes(&ch, 1) != 1) {                // reply ended (or timed out)
        if (size >= 0) return String("download cut off (") + got + " of " + size + " bytes)";
        return line.length() ? "download cut off mid-line" : "";
      }
      if (ch == '\n') {
        handleLine(line);
        line = "";
      } else {
        line += ch;
      }
    }
    handleLine(line);                                // a last line without a newline
    return "";
  }

  void queueRipple(int led, float mag) {
    uint8_t next = (qHead + 1) % QN;
    if (next == qTail) return;     // queue full - skip
    qLed[qHead] = led;
    qMag[qHead] = mag;
    qHead = next;
  }

  void startRipple(int led, float mag) {
    for (int r = 0; r < MAX_RIPPLES; r++)
      if (!rip[r].on) {
        rip[r].x = LED_POS[led].col;
        rip[r].y = LED_POS[led].row;
        rip[r].r = 0;
        rip[r].maxR = constrain(3 + (mag - minMag) * 1.5f, 3.0f, 12.0f);
        rip[r].on = true;
        return;
      }
  }

  // One line of the USGS text format:
  // EventID|Time|Latitude|Longitude|Depth/km|Author|Catalog|Contributor|
  // ContributorID|MagType|Magnitude|MagAuthor|EventLocationName
  // Returns false for anything else (the header, an empty line).
  static bool parseLine(const String& line, Quake& q, String& place) {
    int f[13], nf = 0, from = 0;
    while (nf < 13) {
      f[nf++] = from;
      int bar = line.indexOf('|', from);
      if (bar < 0) break;
      from = bar + 1;
    }
    if (nf < 13) return false;
    String mag = field(line, f[10]);
    if (!mag.length()) return false;
    q.mag = mag.toFloat();
    q.lat = field(line, f[2]).toFloat();
    q.lon = field(line, f[3]).toFloat();
    q.led = -1;                       // worked out after the download
    int Y, M, D, h, m, sec;
    if (sscanf(line.c_str() + f[1], "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) != 6) return false;
    q.t = (uint32_t)(daysFromCivil(Y, M, D) * 86400L + h * 3600L + m * 60L + sec);
    place = field(line, f[12]);
    place.trim();
    return true;
  }
  static String field(const String& line, int start) {
    int end = line.indexOf('|', start);
    return line.substring(start, end < 0 ? line.length() : end);
  }
  // Days since 1970-01-01 for a UTC date (Howard Hinnant's algorithm).
  static long daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
  }

  static String ago(uint32_t s) {
    if (s < 3600) return String(s / 60) + " min ago";
    if (s < 48 * 3600) return String(s / 3600) + " h ago";
    return String(s / 86400) + " days ago";
  }
};
