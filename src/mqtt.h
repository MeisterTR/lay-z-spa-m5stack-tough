#pragma once
#include <Arduino.h>

struct MqttConfig {
  bool   enabled   = false;
  String host;
  int    port      = 1883;
  String user;
  String password;
  String clientId  = "m5pool";
  String baseTopic = "m5pool";
};

extern MqttConfig mqttCfg;

void   loadMqttConfig();
void   saveMqttConfig();
void   setupMqtt();
void   loopMqtt();
void   mqttPublishState(bool force = false);
void   mqttPublishDiag();
void   mqttPublishBlueConnect();
bool   mqttConnected();
String mqttScanBrokers();
