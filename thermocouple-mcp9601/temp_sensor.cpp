#include <Arduino.h>
#include <Wire.h>
#include <math.h>
#include "config.h"
#include "temp_sensor.h"

#include <Adafruit_MCP9601.h>
static Adafruit_MCP9601 mcp;
static bool sensor_ready = false;

static bool read_register(uint8_t reg, uint8_t* bytes, size_t count) {
  // Start the I2C transaction
  Wire.beginTransmission(THERMOCOUPLE_I2C_ADDRESS);
  // Write the register address (reg) to the MCP9601
  const size_t written = Wire.write(reg);
  // Send the register address and an I2C STOP before requesting its data.
  // This lets us check whether the MCP9601 accepted the address write.
  const uint8_t result = Wire.endTransmission(true);
  if (written != 1 || result != 0) {
    Serial.printf("read_register - MCP9601 I2C reg=0x%02X pointer write failed (Wire=%u)\n", reg, result);
    return false;
  }
  // Read the complete register before copying any bytes to the caller's buffer.
  // If bytes are missing, report an I2C error so partial data isn't decoded.
  const size_t received = Wire.requestFrom(THERMOCOUPLE_I2C_ADDRESS, count);
  if (received != count || Wire.available() < static_cast<int>(count)) {
    Serial.printf("read_register - MCP9601 I2C reg=0x%02X expected=%u received=%u\n",
                  reg, static_cast<unsigned>(count), static_cast<unsigned>(received));
    return false;
  }
  for (size_t i = 0; i < count; ++i) {
    bytes[i] = static_cast<uint8_t>(Wire.read());
  }
  return true;
}

void temp_init_sensor() {
  sensor_ready = false;
  Wire.setPins(I2C_SDA, I2C_SCL);
  if (!mcp.begin(THERMOCOUPLE_I2C_ADDRESS)) {
    Serial.println("MCP9601 not found or incorrect device identity");
    return;
  }
  uint8_t identity[2];
  if (read_register(0x20, identity, sizeof(identity))) {
    Serial.printf("MCP9601 device ID=0x%02X revision=0x%02X\n",
                  static_cast<unsigned>(identity[0]), static_cast<unsigned>(identity[1]));
  }
  // set the MCP9601 configuration to match the firmware's expectations
  mcp.setAmbientResolution(RES_ZERO_POINT_0625);
  mcp.setADCresolution(MCP9600_ADCRESOLUTION_18);
  mcp.setThermocoupleType(THERMOCOUPLE_DRIVER_TYPE);
  mcp.setFilterCoefficient(0);
  mcp.enable(true);
  uint8_t sensor_config;
  uint8_t device_config;
  // Read back the configuration, because the Adafruit setters don't report I2C write failures.
  // Enable readings only after confirming the requested settings.
  // - 0x05: type in bits 6:4, filter in bits 2:0
  // - 0x06: cold-junction resolution, ADC resolution and operating mode
  if (!read_register(0x05, &sensor_config, 1) ||
      !read_register(0x06, &device_config, 1) ||
      (sensor_config & 0x77) != (static_cast<uint8_t>(THERMOCOUPLE_DRIVER_TYPE) << 4) ||
      (device_config & 0xE3) != 0) {
    Serial.println("MCP9601 configuration readback failed");
    return;
  }
  // Allow the first 18-bit conversion and temperature calculation to finish
  delay(500);
  sensor_ready = true;
}

TempSensorReading temp_get_temperature() {
  // Check if sensor is configured and ready to read temperature
  if (!sensor_ready) {
    Serial.printf("temp_get_temperature - sensor not ready\n");
    return {NAN, TEMP_SENSOR_INIT_ERROR};
  }
  // Decode the probe fault flags only after a successful STATUS read
  uint8_t status;
  if (!read_register(0x04, &status, 1)) {
    return {NAN, TEMP_SENSOR_I2C_STATUS_ERROR};
  }
  Serial.printf("temp_get_temperature - status=0x%02x\n", status);
  if (status & (MCP9601_STATUS_OPENCIRCUIT | MCP9601_STATUS_SHORTCIRCUIT)) {
    const bool open = status & MCP9601_STATUS_OPENCIRCUIT;
    const bool shorted = status & MCP9601_STATUS_SHORTCIRCUIT;
    const TempSensorError error = open && shorted ? TEMP_SENSOR_OPEN_AND_SHORT
                                 : (open ? TEMP_SENSOR_OPEN_CIRCUIT : TEMP_SENSOR_SHORT_CIRCUIT);
    Serial.printf("temp_get_temperature - MCP9601 probe fault: status=0x%02x\n", status);
    return {NAN, error};
  }
  if (!(status & 0x40)) {
    Serial.println("temp_get_temperature - MCP9601 temperature conversion not ready");
    return {NAN, TEMP_SENSOR_INVALID_READING};
  }
  uint8_t bytes[2];
  if (!read_register(0x00, bytes, 2)) {
    return {NAN, TEMP_SENSOR_I2C_TEMPERATURE_ERROR};
  }
  // Create a 16-bit signed integer from the two bytes read from the MCP9601 temperature register
  const uint16_t raw = (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
  Serial.printf("temp_get_temperature - MCP9601 temperature raw=0x%04X\n", raw);

  // Decode the MCP9601's 16-bit 2's-complement temperature value
  const int32_t signed_raw = raw < 0x8000 ? raw : static_cast<int32_t>(raw) - 0x10000;

  // Convert the raw 16-bit signed integer to Celsius
  const float value = signed_raw * 0.0625f;
  if (value < THERMOCOUPLE_MIN_C || value > THERMOCOUPLE_MAX_C) {
    Serial.println("temp_get_temperature - temperature unavailable or outside firmware range");
    return {NAN, TEMP_SENSOR_INVALID_READING};
  }
  return {value, TEMP_SENSOR_OK};
}
