#pragma once
#include <string>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <cstddef>
#include <cstdio>
struct String : public std::string {
 using std::string::string;
 String()=default;
 String(const std::string &s):std::string(s){}
 String(int n):std::string(std::to_string(n)){}
 String(unsigned n):std::string(std::to_string(n)){}
 long toInt() const {return std::strtol(c_str(),nullptr,10);}
 String& operator+=(int n){append(std::to_string(n));return *this;}
 String& operator+=(unsigned n){append(std::to_string(n));return *this;}
 using std::string::operator+=;
};
static constexpr int SERIAL_8N1=0;
static inline unsigned long millis(){return 1000;}
static inline void delay(unsigned long){}
template<class T> static inline T constrain(T x,T a,T b){return x<a?a:x>b?b:x;}
struct HardwareSerial {
 explicit HardwareSerial(int){}
 void begin(unsigned long,int,int,int){}
 size_t write(uint8_t){return 1;}
 int available(){return 0;}
 int read(){return -1;}
};
struct DebugSerial { void begin(int){};void println(const char*){};};
extern DebugSerial Serial;
#define PROGMEM
