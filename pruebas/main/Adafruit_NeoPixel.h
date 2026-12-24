#pragma once
#include <Arduino.h>
#define NEO_GRB 1
#define NEO_KHZ800 0
struct Adafruit_NeoPixel{static uint32_t ColorHSV(uint16_t,uint8_t=255,uint8_t=255){return 0;} Adafruit_NeoPixel(int,int,int){} void begin(){} void setBrightness(int){} void clear(){} void show(){} void setPixelColor(int,uint8_t,uint8_t,uint8_t){}};
