#pragma once
#include <vector>
#include <stdint.h>
#define U_FLASH 0
#define UPDATE_SIZE_UNKNOWN 0xFFFFFFFF
struct UpdC { std::vector<uint8_t> d; size_t esp=0; bool begin(size_t n,int){d.clear();esp=n;return true;} size_t write(uint8_t*p,size_t n){d.insert(d.end(),p,p+n);return n;} bool end(bool){return d.size()==esp;} void abort(){d.clear();} };
extern UpdC Update;
