#pragma once
#include <Arduino.h>
#include <functional>
struct WebServer{WebServer(int){} void on(const char*,std::function<void()>){} void onNotFound(std::function<void()>){} void begin(){} void stop(){} void handleClient(){} String arg(const char*){return String();}
 void send(int,const char*,const char*){} void send_P(int,const char*,const char*){} void sendHeader(const char*,const char*,bool=false){}};
