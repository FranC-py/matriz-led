#pragma once
#include <Arduino.h>
struct IPAddress{IPAddress(int,int,int,int){}};
enum{WIFI_AP,WIFI_OFF}; enum wifi_power_t{WIFI_POWER_8_5dBm=34};
struct WiFiC{void mode(int){} bool softAPConfig(IPAddress,IPAddress,IPAddress){return 1;} bool softAP(const char*,const char*,int,int,int){return 1;} void setTxPower(wifi_power_t){} bool softAPdisconnect(bool){return 1;}};
static WiFiC WiFi;
