#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <algorithm>
#include <chrono>
#include <thread>
using std::min; using std::max;
inline unsigned long millis(){ using namespace std::chrono; static auto t0=steady_clock::now(); return duration_cast<milliseconds>(steady_clock::now()-t0).count(); }
inline void delay(unsigned long ms){ std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
struct EspC { void restart(){} }; static EspC ESP;
