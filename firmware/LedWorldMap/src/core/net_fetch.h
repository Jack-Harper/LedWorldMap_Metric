// Small helpers for modules that pull data from the internet.
// Only call them from Module::background(), never from render().
#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

// GET a URL and hand the open reply stream to `handle(Stream&, int size)`. Use it
// for big replies that are read piece by piece. `size` is the length the server
// announced (Content-Length), or -1 if it didn't say. Returns "" on success or a
// short error.
template <class Handler>
String httpGetStream(const String& url, Handler handle, uint32_t timeoutMs = 12000) {
  if (WiFi.status() != WL_CONNECTED) return "no Wi-Fi";
  WiFiClientSecure secure;
  WiFiClient plain;
  HTTPClient http;
  http.setTimeout(timeoutMs);
  http.setConnectTimeout(timeoutMs);
  http.useHTTP10(true);  // no chunked encoding -> can parse straight from the stream
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent("LedWorldMap/1.0 (ESP32)");
  bool ok;
  if (url.startsWith("https")) {
    secure.setInsecure();  // public, non-secret data: skip certificate checks
    ok = http.begin(secure, url);
  } else {
    ok = http.begin(plain, url);
  }
  if (!ok) return "bad URL";
  int code = http.GET();
  if (code != 200) {
    http.end();
    return code < 0 ? String("connection failed (") + code + ")" : String("HTTP ") + code;
  }
  handle(http.getStream(), http.getSize());
  http.end();
  return "";
}

// GET a URL and parse the JSON reply into doc. An optional filter keeps only
// the fields you need (saves a lot of memory). Returns "" on success or a
// short error message.
inline String httpGetJson(const String& url, JsonDocument& doc,
                          JsonDocument* filter = nullptr, uint32_t timeoutMs = 12000) {
  String parseErr;
  String err = httpGetStream(url, [&](Stream& s, int) {
    DeserializationError e = filter
        ? deserializeJson(doc, s, DeserializationOption::Filter(*filter))
        : deserializeJson(doc, s);
    if (e) parseErr = String("bad JSON: ") + e.c_str();
  }, timeoutMs);
  return err.length() ? err : parseErr;
}
