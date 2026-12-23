#pragma once
#if __has_include("LocalConfig.h")
#include "LocalConfig.h"
#elif defined(FLAP_TEST_FEED)
#include "LocalConfig.example.h"
#endif

#ifdef FLAP_WIFI
#include <ArduinoJson.h>
#ifdef ESP8266
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#else
#include <WiFi.h>
#include <HTTPClient.h>
#endif

namespace feed {
String token;
void begin() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.begin(FLAP_WIFI,FLAP_PASSWORD);
}

bool fetch(unsigned capacity, char* out, size_t size) {
  WiFiClient client;
  HTTPClient http;
  bool setupNeeded = token.length()==0;
  String url = FLAP_SERVER;
  url += setupNeeded ? String("/setup") : String("/data?capacity=")+capacity;
  if (!http.begin(client,url)) return false;
  http.setTimeout(10000);
  int code;
  if (setupNeeded) {
    JsonDocument config;
    config["deviceId"]=FLAP_DEVICE;
    config["setupSecret"]=FLAP_SECRET;
    config["username"]=FLAP_USERNAME;
    String body;
    serializeJson(config,body);
    http.addHeader("Content-Type","application/json");
    code=http.POST(body);
  } else {
    http.addHeader("Authorization",String("Bearer ")+token);
    code=http.GET();
  }
  JsonDocument response;
  bool valid = code==200 && !deserializeJson(response,http.getString());
  http.end();
  if (!valid) {
    if (code==400 || code==401 || code==403) token="";
    Serial.printf("Feed failed (%d), retaining display\n",code);
    return false;
  }
  if (setupNeeded) {
    token=response["token"] | "";
    return false;
  }
  const char* digits=response["digits"] | "";
  if (!response["success"].as<bool>() || !*digits || strlen(digits)>=size ||
      strspn(digits,"0123456789")!=strlen(digits)) return false;
  strcpy(out,digits);
  return true;
}

bool poll(unsigned capacity, char* out, size_t size) {
  static uint32_t last=0;
  static uint32_t wait=0;
  if (!capacity || WiFi.status()!=WL_CONNECTED || millis()-last<wait) return false;
  last=millis();
  bool registering=token.length()==0;
  bool updated=fetch(capacity,out,size);
  wait=registering && token.length() ? 1000 : 60000;
  return updated;
}
}
#endif
