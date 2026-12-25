#pragma once
#include <Preferences.h>

void loadConfig();
void saveConfig();
void saveTargetTemp();

// Temperaturverlauf-Persistenz (288 × uint8_t + idx/count, ~292 Bytes NVS)
void loadTempHistory();
void saveTempHistory();
