#pragma once
#include <cstddef>
#include <cstdint>
struct HardwareSerial {
  HardwareSerial(int) {}
  void begin(int, int, int, int) {}
  void setTimeout(int) {}
  int available() { return 0; }
  size_t readBytes(uint8_t*, size_t) { return 0; }
  size_t write(const uint8_t*, size_t n) { return n; }
};
