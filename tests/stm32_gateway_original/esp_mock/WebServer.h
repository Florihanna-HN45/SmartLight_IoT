#pragma once
#include "Arduino.h"
#define HTTP_GET 0
#define HTTP_POST 1
class WebServer {
 public:
 explicit WebServer(int){}
 template<class F> void on(const char*,int,F){}
 template<class F> void onNotFound(F){}
 void send_P(int,const char*,const char*){}
 void sendHeader(const char*,const char*){}
 void send(int,const char*,const String&){}
 void send(int,const char*,const char*){}
 String arg(const char*){return String("");}
 void begin(){}
 void handleClient(){}
};
