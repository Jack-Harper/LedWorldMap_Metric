// Connects to Wi-Fi. If no network is saved (or it can't connect), the board
// opens a hotspot (SETUP_AP_NAME). Join it from a phone; a page pops up where
// you pick your network. The choice is saved and the board restarts.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "../../config.h"
#include "led_output.h"

extern WebServer server;
extern CRGB leds[NUM_LEDS];

namespace WifiSetup {
static DNSServer dns;
static String networksHtml;
static uint32_t portalStart = 0;
static bool hadSaved = false;

inline void forget() {
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
}

inline String htmlEscape(String s) {
  s.replace("&", "&amp;");
  s.replace("<", "&lt;");
  s.replace(">", "&gt;");
  s.replace("\"", "&quot;");
  return s;
}

// The setup page. NETWORKS is replaced by the networks the board can see.
static const char SETUP_PAGE[] = R"rawliteral(<!doctype html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED World Map setup</title>
<style>
  body { font-family: system-ui; background: #0d1117; color: #e6edf3; max-width: 420px; margin: auto; padding: 24px; }
  input, button { width: 100%; box-sizing: border-box; padding: 12px; margin: 6px 0 14px; border-radius: 8px;
                  border: 1px solid #30363d; background: #161b22; color: #e6edf3; font-size: 16px; }
  button { background: #2f81f7; border: 0; font-weight: 600; }
</style>
</head>
<body>
<h2>LED World Map</h2>
<p>Choose the Wi-Fi network the map should join.</p>
<form method="post" action="/save">
  <label>Network</label>
  <input name="s" list="networks" required autocomplete="off">
  <datalist id="networks">NETWORKS</datalist>
  <label>Password</label>
  <input name="p" type="password">
  <button>Save and connect</button>
</form>
</body>
</html>
)rawliteral";

static const char SAVED_PAGE[] = R"rawliteral(<!doctype html>
<meta name="viewport" content="width=device-width">
<body style="font-family: system-ui; padding: 24px">
<h3>Saved - restarting.</h3>
<p>Reconnect your phone to your normal Wi-Fi, then open <b>http://)rawliteral" HOSTNAME R"rawliteral(.local</b></p>
)rawliteral";

inline void handleRoot() {
  String page = SETUP_PAGE;
  page.replace("NETWORKS", networksHtml);
  server.send(200, "text/html", page);
}

inline void handleSave() {
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", server.arg("s"));
  p.putString("pass", server.arg("p"));
  p.end();
  server.send(200, "text/html", SAVED_PAGE);
  delay(1500);
  ESP.restart();
}

inline void startPortal() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  int n = WiFi.scanNetworks();
  networksHtml = "";
  for (int i = 0; i < n; i++) networksHtml += "<option value=\"" + htmlEscape(WiFi.SSID(i)) + "\">";
  WiFi.softAP(SETUP_AP_NAME);
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound([]() {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
    server.send(302, "text/plain", "");
  });
  server.begin();
  portalStart = millis();
  Serial.printf("Setup hotspot '%s' at %s\n", SETUP_AP_NAME, WiFi.softAPIP().toString().c_str());
}

// Try for 20 seconds. Returns true when connected.
inline bool connect(const String& ssid, const String& pass) {
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), pass.c_str());
  Serial.printf("Connecting to %s", ssid.c_str());
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    // blue dot running along the first LEDs while connecting
    fill_solid(leds, NUM_LEDS, CRGB::Black);
    leds[(millis() / 60) % min(NUM_LEDS, 30)] = CRGB(0, 60, 255);
    LedOut::show(leds);
    delay(30);
  }
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);  // snappier web page
  Serial.printf("\nConnected: http://%s  (http://%s.local)\n", WiFi.localIP().toString().c_str(), HOSTNAME);
  return true;
}

// Returns true when connected to your Wi-Fi; false = setup hotspot is running.
inline bool begin() {
  Preferences p;
  p.begin("wifi", true);
  String ssid = p.getString("ssid", WIFI_SSID);
  String pass = p.getString("pass", WIFI_PASSWORD);
  p.end();
  hadSaved = ssid.length() > 0;
  if (hadSaved) {
    if (connect(ssid, pass)) return true;
    Serial.println("\nCouldn't connect - starting setup hotspot");
  }
  startPortal();
  return false;
}

inline void loop() {
  dns.processNextRequest();
  server.handleClient();
  // amber breathing = waiting for setup
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  CRGB c(255, 120, 0);
  c.nscale8_video(beatsin8(20, 20, 160));
  for (int i = 0; i < min(NUM_LEDS, 30); i++) leds[i] = c;
  LedOut::show(leds);
  // if a network was saved but was just down (router reboot), try again after 5 min
  if (hadSaved && millis() - portalStart > 5UL * 60 * 1000) ESP.restart();
  delay(10);
}
}  // namespace WifiSetup
