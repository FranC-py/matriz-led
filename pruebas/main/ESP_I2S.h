#pragma once
#define I2S_MODE_STD 0
#define I2S_DATA_BIT_WIDTH_32BIT 32
#define I2S_SLOT_MODE_STEREO 2
#define I2S_STD_SLOT_BOTH 3
struct I2SClass{void setPins(int,int,int,int){} bool begin(int,int,int,int,int){return true;} size_t readBytes(char*,size_t n){return n;}};
