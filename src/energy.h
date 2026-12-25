#pragma once
#include <Arduino.h>

// Lay-Z-Spa Miami 2021 (S100101) Leistungswerte
static constexpr uint16_t PWR_PUMP    = 250;
static constexpr uint16_t PWR_HEAT    = 1500;
static constexpr uint16_t PWR_BUBBLES = 150;

struct EnergyData {
  uint16_t powerW    = 0;
  float    energyKwh = 0.0f;
};

extern EnergyData energyData;

void updateEnergy(bool pump, bool heatActive, bool bubbles);
void resetEnergy();
