// Arduino "de mentira" para correr el motor del panel en el celu (WebAssembly)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <algorithm>
using std::min; using std::max;
inline uint32_t esp_random() { return ((uint32_t)rand() << 16) ^ (uint32_t)rand(); }
extern unsigned long simMs;
inline unsigned long millis() { return simMs; }
inline long random(long n) { return n > 0 ? rand() % n : 0; }
inline long random(long a, long b) { return b > a ? a + rand() % (b - a) : a; }
template <class T> inline T constrain(T v, T a, T b) { return v < a ? a : v > b ? b : v; }
#define PROGMEM
