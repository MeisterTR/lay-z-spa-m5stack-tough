#include "heating.h"
#include <math.h>

HeatingETA heatingETA;

// ─── Ringpuffer ────────────────────────────────────────────────────────────────

struct Sample { uint8_t tempC; uint32_t ms; };

static constexpr int      HIST_N       = 24;
static constexpr uint32_t SAMP_INTV_MS = 5 * 60000UL;    // 5 Min zwischen Stichproben
static constexpr uint32_t MIN_SPAN_MS  = 10 * 60000UL;   // mind. 10 Min Spannweite für Regression
static constexpr int      MIN_SAMP     = 3;
static constexpr uint32_t WIN_MS       = 2 * 3600000UL;  // 2h Ringfenster
static constexpr float    DEFAULT_RATE = 1.5f;            // °C/h Fallback (Referenzwert)
static constexpr float    LOSS_FACTOR  = 0.02f;           // Korrekturfaktor steigende Verluste

static Sample    _hist[HIST_N];
static int       _cnt        = 0;
static int       _head       = 0;
static bool      _prevHeatRed = false;
static bool      _prevPump    = false;
static uint32_t  _lastSampMs  = 0;
static uint8_t   _lastTempC   = 0;

static void resetBuf(uint8_t initTemp) {
  _cnt = _head = 0;
  _lastSampMs  = 0;
  _lastTempC   = initTemp;
  heatingETA   = HeatingETA{};
}

static void addSample(uint8_t t, uint32_t ms) {
  int idx = (_head + _cnt) % HIST_N;
  if (_cnt < HIST_N) {
    _cnt++;
  } else {
    _head = (_head + 1) % HIST_N;
  }
  _hist[idx] = {t, ms};
}

static void pruneOld(uint32_t now) {
  while (_cnt > 0 && now - _hist[_head].ms > WIN_MS) {
    _head = (_head + 1) % HIST_N;
    _cnt--;
  }
}

// ─── Lineare Regression ────────────────────────────────────────────────────────
// Gibt NAN zurück wenn zu wenige Daten / Spannweite zu klein

static float calcRateIfReady() {
  if (_cnt < MIN_SAMP) return NAN;

  int lastIdx = (_head + _cnt - 1) % HIST_N;
  uint32_t span = _hist[lastIdx].ms - _hist[_head].ms;
  if (span < MIN_SPAN_MS) return NAN;

  // Normierte Timestamps (verhindert float-Präzisionsverlust)
  float x0 = (float)_hist[_head].ms;
  float n = 0, sX = 0, sY = 0, sXX = 0, sXY = 0;

  for (int i = 0; i < _cnt; i++) {
    int idx = (_head + i) % HIST_N;
    float x = (float)(_hist[idx].ms) - x0;
    float y = (float)_hist[idx].tempC;
    n++; sX += x; sY += y; sXX += x * x; sXY += x * y;
  }

  float denom = n * sXX - sX * sX;
  if (fabsf(denom) < 1.0f) return NAN;

  float slope = (n * sXY - sX * sY) / denom;  // °C/ms
  return slope * 3600000.0f;                   // → °C/h
}

// ─── Public API ───────────────────────────────────────────────────────────────

void updateHeatingETA(uint8_t currentC, uint8_t targetC, bool heating, bool heatRed, bool pump) {
  uint32_t now = millis();

  // Bedingungen geändert → Puffer zurücksetzen
  if (heatRed != _prevHeatRed || pump != _prevPump) {
    resetBuf(currentC);
    _prevHeatRed = heatRed;
    _prevPump    = pump;
  }

  // Heizelement nicht aktiv oder keine Pumpe → kein Wert
  if (!heatRed || !pump) {
    heatingETA.valid    = false;
    heatingETA.etaMin   = -3;
    heatingETA.riseRate = 0.0f;
    return;
  }

  // Bereits am Ziel?
  if (currentC >= targetC) {
    heatingETA.valid    = true;
    heatingETA.etaMin   = -2;
    heatingETA.riseRate = 0.0f;
    return;
  }

  // Stichprobe nehmen (zeitbasiert + bei Temperaturänderung + erste)
  bool tempChanged = (currentC != _lastTempC);
  _lastTempC = currentC;

  if (_cnt == 0 || now - _lastSampMs >= SAMP_INTV_MS || tempChanged) {
    addSample(currentC, now);
    pruneOld(now);
    _lastSampMs = now;
  }

  // Gemessene Rate versuchen
  float measuredRate = calcRateIfReady();
  bool  hasMeasured  = !isnan(measuredRate) && measuredRate > 0.1f;

  // Fallback auf Referenzwert wenn noch nicht genug Daten
  float rate = hasMeasured ? measuredRate : DEFAULT_RATE;

  // rise_rate == 0 → Schätzung, > 0 → gemessen (für Web/MQTT-Unterscheidung)
  heatingETA.riseRate = hasMeasured ? rate : 0.0f;
  heatingETA.valid    = true;

  // Verfeinerte ETA: Korrekturfaktor für steigende Wärmeverluste bei höherer Temp
  float deltaC    = (float)(targetC - currentC);
  float midDelta  = deltaC / 2.0f;
  float rateAtMid = rate * (1.0f - LOSS_FACTOR * midDelta);
  if (rateAtMid < 0.1f) rateAtMid = 0.1f;

  heatingETA.etaMin = max((int32_t)1, (int32_t)(deltaC / rateAtMid * 60.0f + 0.5f));
}

String etaToString() {
  if (!heatingETA.valid || heatingETA.etaMin == -3) return "--:--";
  if (heatingETA.etaMin == -2) return "Fertig!";
  if (heatingETA.etaMin == -1) return "Nie";
  int h = heatingETA.etaMin / 60;
  int m = heatingETA.etaMin % 60;
  char buf[10];
  snprintf(buf, sizeof(buf), "%d:%02d Std", h, m);
  return String(buf);
}
