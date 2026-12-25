#pragma once
#include <Arduino.h>

struct BlueConnectData {
  float    tempC        = 0.0f;
  float    pH           = 0.0f;
  float    orp          = 0.0f;   // mV
  float    chlorine     = 0.0f;   // mg/L
  float    conductivity = 0.0f;   // µS/cm
  float    salt         = 0.0f;   // ppm
  uint8_t  battery      = 0;      // %
  bool     valid        = false;
  uint32_t lastReadMs   = 0;
};

struct BlueConnectConfig {
  bool   enabled    = false;
  String macAddress = "";
};

extern BlueConnectData   bcData;
extern BlueConnectConfig bcCfg;

void   loadBlueConnectConfig();
void   saveBlueConnectConfig();
void   setupBlueConnect();
void   loopBlueConnect();
void   triggerBlueConnectRead();
String scanBlueConnect();
