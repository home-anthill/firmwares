#include <gtest/gtest.h>
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MCP9601.h>
#include <cmath>
#include "temp_sensor.h"
#include "config.h"

constexpr uint8_t selected_device_id = 0x41;

class SensorTest : public ::testing::Test {
  void SetUp() override {
    TempSensorMockState::reset();
    Wire = TwoWire{};
    Wire.sensor_config = static_cast<uint8_t>(THERMOCOUPLE_DRIVER_TYPE) << 4;
    Wire.temperature_raw = std::max(22, THERMOCOUPLE_MIN_C) * 16;
    TempSensorMockState::instance().device_id = selected_device_id;
  }
};
TEST_F(SensorTest, AcceptsMcp9601AndReadsTemperature) {
  temp_init_sensor();
  EXPECT_EQ(TempSensorMockState::instance().expected_device_id, selected_device_id);
  EXPECT_EQ(TempSensorMockState::instance().begin_address, THERMOCOUPLE_I2C_ADDRESS);
  EXPECT_EQ(TempSensorMockState::instance().thermocouple_type, THERMOCOUPLE_DRIVER_TYPE);
  const auto reading = temp_get_temperature();
  EXPECT_FLOAT_EQ(reading.temperature, Wire.temperature_raw / 16.0f);
  EXPECT_EQ(reading.error, TEMP_SENSOR_OK);
}
TEST_F(SensorTest, RejectsMcp9600) {
  TempSensorMockState::instance().device_id = 0x40;
  temp_init_sensor();
  const auto reading = temp_get_temperature();
  EXPECT_TRUE(std::isnan(reading.temperature));
  EXPECT_EQ(reading.error, TEMP_SENSOR_INIT_ERROR);
}
TEST_F(SensorTest, RejectsProbeFaultsAndRecovers) {
  temp_init_sensor();
  for (auto status : {0x10, 0x20, 0x30}) {
    Wire.status = status;
    const auto reading = temp_get_temperature();
    EXPECT_TRUE(std::isnan(reading.temperature));
    EXPECT_EQ(reading.error, status == 0x10 ? TEMP_SENSOR_OPEN_CIRCUIT :
                              (status == 0x20 ? TEMP_SENSOR_SHORT_CIRCUIT : TEMP_SENSOR_OPEN_AND_SHORT));
  }
  Wire.status = 0x40;
  const auto reading = temp_get_temperature();
  EXPECT_FLOAT_EQ(reading.temperature, Wire.temperature_raw / 16.0f);
  EXPECT_EQ(reading.error, TEMP_SENSOR_OK);
}
TEST_F(SensorTest, RejectsInvalidAndOutOfRangeReadings) {
  temp_init_sensor();
  for (int value : {THERMOCOUPLE_MIN_C - 1, THERMOCOUPLE_MAX_C + 1}) {
    Wire.temperature_raw = value * 16;
    const auto reading = temp_get_temperature();
    EXPECT_TRUE(std::isnan(reading.temperature));
    EXPECT_EQ(reading.error, TEMP_SENSOR_INVALID_READING);
  }
}

TEST_F(SensorTest, DistinguishesFailedReadsFromValidStatusBytes) {
  temp_init_sensor();
  Wire.failed_register = 0x04;
  EXPECT_EQ(temp_get_temperature().error, TEMP_SENSOR_I2C_STATUS_ERROR);
  Wire.failed_register = 0x00;
  EXPECT_EQ(temp_get_temperature().error, TEMP_SENSOR_I2C_TEMPERATURE_ERROR);
  Wire.failed_register = -1;
  Wire.status = 0x30;
  EXPECT_EQ(temp_get_temperature().error, TEMP_SENSOR_OPEN_AND_SHORT);
  Wire.status = 0x40;
  Wire.temperature_raw = THERMOCOUPLE_MIN_C * 16;
  EXPECT_FLOAT_EQ(temp_get_temperature().temperature, THERMOCOUPLE_MIN_C);
}

TEST_F(SensorTest, RejectsIncorrectConfigurationAndWaitsForTemperatureUpdate) {
  Wire.device_config = 0x01;
  temp_init_sensor();
  EXPECT_EQ(temp_get_temperature().error, TEMP_SENSOR_INIT_ERROR);
  Wire.device_config = 0;
  temp_init_sensor();
  Wire.status = 0;
  EXPECT_EQ(temp_get_temperature().error, TEMP_SENSOR_INVALID_READING);
}
