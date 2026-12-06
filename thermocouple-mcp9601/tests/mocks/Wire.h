#pragma once
#include <cstdint>
#include <cstddef>
class TwoWire {
public:
  int sda = -1, scl = -1, begin_count = 0;
  bool begin_ok = true;
  uint8_t bus_error = 0;
  uint8_t reg = 0;
  uint8_t status = 0x40;
  uint8_t sensor_config = 0;
  uint8_t device_config = 0;
  int16_t temperature_raw = 22 * 16;
  int failed_register = -1;
  int remaining = 0;
  uint32_t clock = 0;
  uint16_t timeout = 0;
  void setPins(int a, int b) { sda = a; scl = b; }
  bool begin() { ++begin_count; return begin_ok; }
  bool begin(int a, int b) { setPins(a, b); return begin(); }
  void setClock(uint32_t v) { clock = v; }
  void setTimeOut(uint16_t v) { timeout = v; }
  void beginTransmission(uint8_t) {}
  size_t write(uint8_t value) { reg = value; return 1; }
  uint8_t endTransmission(bool = true) { return bus_error; }
  size_t requestFrom(uint8_t, size_t count) {
    remaining = reg == failed_register ? 0 : static_cast<int>(count);
    return remaining;
  }
  int available() { return remaining; }
  int read() {
    if (remaining == 0) return -1;
    --remaining;
    if (reg == 0x04) return status;
    if (reg == 0x05) return sensor_config;
    if (reg == 0x06) return device_config;
    if (reg == 0x20) return remaining == 1 ? 0x41 : 0x00;
    return (static_cast<uint16_t>(temperature_raw) >> (8 * remaining)) & 0xFF;
  }
};
inline TwoWire Wire;
