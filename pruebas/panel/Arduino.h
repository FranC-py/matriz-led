#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <algorithm>
using std::min; using std::max;
inline uint32_t esp_random(){return rand();}
extern unsigned long fakeMs; inline unsigned long millis(){return fakeMs;}
