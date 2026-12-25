// Minimaler Ersatz für die Arduino-Umgebung, damit pool.cpp auf dem PC läuft.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
using std::max; using std::min;
#define IRAM_ATTR
#define INPUT 0
#define CHANGE 0
#define SERIAL_8N1 0
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
extern uint32_t g_ms;
inline uint32_t millis() { return g_ms; }
inline void delay(uint32_t ms) { g_ms += ms; }
inline void pinMode(int, int) {}
inline int  digitalPinToInterrupt(int p) { return p; }
inline void attachInterrupt(int, void (*)(), int) {}
inline void detachInterrupt(int) {}
struct GpioRegs { uint32_t in, out_w1ts, out_w1tc, enable_w1ts, enable_w1tc; };
extern GpioRegs GPIO;
