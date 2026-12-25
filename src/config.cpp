#include "config.h"
#include <Arduino.h>

extern bool    configured;
extern int     pumpModel;
extern int     soundLevel;
extern float   targetTemp;
extern String  targetSSID;
extern String  wifiPwd;
extern uint8_t displayBrightness;
extern String  deviceHostname;
extern bool    ssEnabled;

extern uint8_t  tempHistory[288];
extern uint16_t tempHistoryIdx;
extern uint16_t tempHistoryCount;

static Preferences prefs;

void loadConfig() {
  prefs.begin("pool-cfg", true);
  configured = prefs.isKey("pumpModel");   // leere NVS → Setup-Assistent
  pumpModel  = prefs.getInt("pumpModel",   1);
  soundLevel = prefs.getInt("soundLevel",  0);
  targetTemp = prefs.getFloat("targetTemp", 38.0f);
  targetSSID        = prefs.getString("ssid",       "");
  wifiPwd           = prefs.getString("pwd",        "");
  displayBrightness = prefs.getUChar("brightness",  128);
  deviceHostname    = prefs.getString("hostname",   "m5pool");
  ssEnabled         = prefs.getBool  ("ssEnabled",   true);
  prefs.end();
}

void saveConfig() {
  prefs.begin("pool-cfg", false);
  prefs.putInt("pumpModel",   pumpModel);
  prefs.putInt("soundLevel",  soundLevel);
  prefs.putFloat("targetTemp", targetTemp);
  prefs.putString("ssid",       targetSSID);
  prefs.putString("pwd",        wifiPwd);
  prefs.putUChar("brightness",  displayBrightness);
  prefs.putString("hostname",   deviceHostname);
  prefs.putBool  ("ssEnabled",  ssEnabled);
  prefs.end();
}

void saveTargetTemp() {
  prefs.begin("pool-cfg", false);
  prefs.putFloat("targetTemp", targetTemp);
  prefs.end();
}

// ---------------------------------------------------------------------------
// Temperaturverlauf — NVS-Namespace "pool-hist"
// Layout: "hist" = 288 Bytes Ringspeicher, "idx" = Schreibzeiger, "count" = Füllstand
// Wird alle 5 Minuten beim neuen Sample aufgerufen (~288 Schreibvorgänge/Tag).
// NVS-Haltbarkeit mit Wear-Leveling: mehrere Jahre bei dieser Rate.
// ---------------------------------------------------------------------------
void loadTempHistory() {
  prefs.begin("pool-hist", true);
  if (prefs.isKey("hist") && prefs.getBytesLength("hist") == 288) {
    prefs.getBytes("hist", tempHistory, 288);
    tempHistoryIdx   = prefs.getUShort("idx",   0);
    tempHistoryCount = prefs.getUShort("count", 0);
    // Plausibilitätsprüfung
    if (tempHistoryIdx >= 288) tempHistoryIdx = 0;
    if (tempHistoryCount > 288) tempHistoryCount = 288;
  }
  prefs.end();
}

void saveTempHistory() {
  prefs.begin("pool-hist", false);
  prefs.putBytes ("hist",  tempHistory, 288);
  prefs.putUShort("idx",   tempHistoryIdx);
  prefs.putUShort("count", tempHistoryCount);
  prefs.end();
}
