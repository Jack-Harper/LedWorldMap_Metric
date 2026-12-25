// Firmware updates over Wi-Fi (pio run -e ota -t upload), with a progress bar
// on the LEDs. Uploads from the control page are in web_server.h.
#pragma once
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include "../../config.h"
#include "led_output.h"

extern CRGB leds[NUM_LEDS];
extern volatile bool otaActive;

namespace Ota {

// A green bar along the chain. The LED at the front fades in as its share of
// the upload arrives, so the bar grows smoothly instead of in jumps.
inline void showProgress(unsigned int done, unsigned int total) {
  // at most every 20 ms, so the LEDs don't slow the upload down
  static uint32_t lastMs = 0;
  uint32_t now = millis();
  if (done < total && now - lastMs < 20) return;
  lastMs = now;

  uint32_t pos = total ? (uint64_t)done * NUM_LEDS * 256 / total : 0;   // in 1/256 of an LED
  int full = pos >> 8;
  const CRGB bar(0, 220, 60);
  for (int i = 0; i < NUM_LEDS; i++) leds[i] = i < full ? bar : CRGB::Black;
  if (full < NUM_LEDS) {
    leds[full] = bar;
    leds[full].nscale8_video(pos & 255);
  }
  LedOut::show(leds);
}

inline void begin() {
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {
    otaActive = true;
    // The progress bar ignores the Brightness slider and the power switch
    // (it must be visible), but stays modest: 40 % brightness, well inside the power cap.
    LedOut::setBrightness(100);
    fill_solid(leds, NUM_LEDS, CRGB::Black);
    LedOut::show(leds);
  });
  ArduinoOTA.onProgress(showProgress);
  ArduinoOTA.onEnd([]() {
    fill_solid(leds, NUM_LEDS, CRGB(0, 220, 60));
    LedOut::show(leds);
  });
  ArduinoOTA.onError([](ota_error_t e) {
    Serial.printf("OTA error %u\n", e);
    otaActive = false;               // the main loop puts the brightness back
  });
  ArduinoOTA.begin();               // also starts mDNS (ledmap.local)
  MDNS.addService("http", "tcp", 80);
}

inline void loop() { ArduinoOTA.handle(); }

}  // namespace Ota
