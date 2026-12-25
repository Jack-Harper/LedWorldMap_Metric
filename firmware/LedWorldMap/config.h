// ============================================================================
//  LED World Map - settings you may want to change
// ============================================================================
#pragma once

#define FIRMWARE_VERSION   "0.5.0"

// ---- LEDs -------------------------------------------------------------------
#define LED_PIN            16       // GPIO the strip's DIN is connected to (labelled RX2 on the board)
#define LED_COLOR_ORDER    GRB      // WS2812B are GRB; change if red/green swap
#define DEFAULT_BRIGHTNESS 60       // 0-255, used until you change it in the web page
#define MAX_FPS            50

// Power limit: FastLED dims everything automatically so the strip never draws
// more than this. Set it to ~80% of what your 5 V supply is rated for.
// (300 LEDs at full white could pull ~18 A - you will not want that anyway.)
#define PSU_VOLTS          5
#define PSU_MILLIAMPS      17000

// ---- Network ----------------------------------------------------------------
#define HOSTNAME           "ledmap"            // page at http://ledmap.local

// If no Wi-Fi is set in secrets.h, the board opens a Wi-Fi hotspot called
// SETUP_AP_NAME the first time; join it from your phone and pick your network
// on the page that pops up.
#define SETUP_AP_NAME      "LedWorldMap-Setup"

// Passwords (OTA_PASSWORD, optional WIFI_SSID / WIFI_PASSWORD) live in
// secrets.h, which git ignores. Copy secrets.example.h to secrets.h first.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "No secrets.h found - using secrets.example.h. Copy it to secrets.h and set your own OTA_PASSWORD."
#include "secrets.example.h"
#endif

// Your time zone (POSIX format) - only used to show local time on the page;
// the map itself works in UTC. New York = "EST5EDT,M3.2.0,M11.1.0"
#define TIMEZONE           "EST5EDT,M3.2.0,M11.1.0"
