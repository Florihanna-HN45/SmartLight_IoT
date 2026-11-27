#pragma once
#define WIFI_AP 1
struct MockWiFi { void mode(int){};bool softAP(const char*,const char*){return true;} };
extern MockWiFi WiFi;
