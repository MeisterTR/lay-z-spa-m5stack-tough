#include "energy.h"

EnergyData energyData;

static uint32_t _lastMs = 0;

void updateEnergy(bool pump, bool heatActive, bool bubbles) {
  uint32_t now = millis();
  uint16_t pw  = 0;
  if (pump)       pw += PWR_PUMP;
  if (heatActive) pw += PWR_HEAT;
  if (bubbles)    pw += PWR_BUBBLES;

  if (_lastMs > 0 && now > _lastMs) {
    float h = (float)(now - _lastMs) / 3600000.0f;
    energyData.energyKwh += (energyData.powerW / 1000.0f) * h;
  }
  energyData.powerW = pw;
  _lastMs = now;
}

void resetEnergy() {
  energyData.energyKwh = 0.0f;
}
