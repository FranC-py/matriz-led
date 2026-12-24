#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <algorithm>
using std::min; using std::max;
extern uint32_t RS;
inline uint32_t esp_random(){ RS ^= RS << 13; RS ^= RS >> 17; RS ^= RS << 5; return RS; }
extern unsigned long fakeMs; inline unsigned long millis(){return fakeMs;}
