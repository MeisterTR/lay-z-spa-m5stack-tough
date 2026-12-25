#pragma once
#include <Arduino.h>

struct HeatingETA {
  bool    valid     = false;
  float   riseRate  = 0.0f;  // gemessene Netto-Heizrate °C/h
  int32_t etaMin    = -3;    // -3=keine Daten, -2=Fertig, -1=Nie, >=0=Minuten
};

extern HeatingETA heatingETA;

// Aufruf nach jedem neuen Spa-Datensatz
void updateHeatingETA(uint8_t currentC, uint8_t targetC, bool heating, bool heatRed, bool pump);

// Formatiert ETA für Anzeige: "2:15 Std", "Fertig!", "--:--"
String etaToString();
