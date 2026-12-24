#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <algorithm>
#include <string>
using std::min; using std::max;
#define PI 3.14159265358979
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define constrain(a,l,h) ((a)<(l)?(l):((a)>(h)?(h):(a)))
inline uint32_t esp_random(){return rand();}
inline unsigned long millis(){return 0;}
inline void delay(int){}
inline long random(long a){return rand()%a;}
inline long random(long a,long b){return a+rand()%(b-a);}
inline void pinMode(int,int){}
inline void digitalWrite(int,int){}
struct String{std::string s; String():s(){} String(const char*c):s(c){} char operator[](size_t i)const{return s[i];} long toInt()const{return atol(s.c_str());} const char*c_str()const{return s.c_str();} size_t length()const{return s.size();}};
struct SerialT{void begin(int){} template<class...A> void printf(const char*,A...){} } ;
static SerialT Serial;
#define PROGMEM
