#include <HomeAnthillDisplay.h>
#include <gtest/gtest.h>
#include <cstring>
#include <cmath>
#include <functional>
#include <vector>

// Mock headers — must come before any production include.
#include <Arduino.h>
#include "WiFi.h"
#include "WiFiClientSecure.h"
#include "PubSubClient.h"
#include "TimeAlarms.h"

#include <ArduinoJson.h>

// secrets.h must come before any firmware header that uses SSL/MANUFACTURER/MODEL.
#include "config.h"
#include "secrets.h"
#include "device_features.h"

// Headers from the firmware (needed for function signatures only).
#include <HomeAnthillCore.h>
#include "temp_sensor.h"


// =============================================================================
// Stubs — provide every external symbol that <main-project-arduino-file>.ino references.
//
// None of the dependent .cpp files are compiled into this target.  These stubs
// link cleanly AND let tests control the observable behaviour of each boundary.
// setup() and loop() compile and link but are never called from tests: they
// orchestrate full I/O sequences that are not meaningfully unit-testable.
// =============================================================================

// --- MQTT global supplied by the library (stubbed here) ---------------

PubSubClient     mqtt_client;

const char* const ha::ca_cert = "test-ca";

// --- WiFi -----------------------------------------------------------


void ha::wifi_reconnect(const ha::WifiConfig& /*config*/, char* /*mac*/) {}
int  ha::wifi_get_status()          { return WL_CONNECTED; }

void ha::wifi_connect(const ha::WifiConfig& /*config*/, char* mac) {
  strncpy(mac, "aa:bb:cc:dd:ee:ff", 17);
  mac[17] = '\0';
}

// --- registration -----------------------------------------------------------

int ha::register_server(WiFiClient&, const char*, const JsonDocument&,
                            const ha::RegistrationConfig&, bool) {
  return 0;
}


// --- Shared MQTT -----------------------------------------------------------

void ha::mqtt_init(Client&, ha::MqttCallback, const ha::MqttConfig&, uint16_t) {}
void ha::mqtt_connect(const char* /*uuid*/, const ha::MqttConfig& /*config*/) {}

// Capture every mqtt_notify_value() call so tests can inspect it.
struct NotifyCall {
  std::string device_uuid;
  std::string feature_uuid;
  std::string type;
  float       value;
};

struct MqttNotifyCapture {
  std::vector<NotifyCall> calls;

  static MqttNotifyCapture& instance() {
    static MqttNotifyCapture s;
    return s;
  }
  static void reset() { instance().calls.clear(); }
};

void ha::mqtt_notify_value(const char* device_uuid, const char* feature_uuid, const char* type, float value,
                                const ha::MqttConfig& /*config*/, bool /*integer_value*/, const char* /*topic_name*/) {
  MqttNotifyCapture::instance().calls.push_back({
    device_uuid  ? device_uuid  : "",
    feature_uuid ? feature_uuid : "",
    type         ? type         : "",
    value
  });
}

// --- display ----------------------------------------------------------------

void ha::display_init(const ha::DisplayConfig&, const ha::DisplayPolicy&) {}
void ha::display_update() {}
void ha::display_force_update() {}
void ha::display_show_message(const char*, const char*) {}
void ha::display_set_connectivity_status(bool, bool) {}
void ha::display_sleep_for(unsigned long) {}

static std::string overlay_title;
static std::string overlay_detail;
void ha::display_set_overlay(const char* title, const char* detail) {
  overlay_title = title;
  overlay_detail = detail;
}
void ha::display_clear_overlay() {
  overlay_title.clear();
  overlay_detail.clear();
}

static std::vector<NotifyCall> alarm_calls;
void ha::mqtt_notify_alarm(const char* device, const char* feature, const char* name, const char* type, float value,
                                const ha::MqttConfig& /*config*/, bool /*integer_value*/) {
  alarm_calls.push_back({device, feature, type, value});
}
static TempSensorError sample_error = TEMP_SENSOR_OK;
static float sample = 23;
void temp_init_sensor() {}
TempSensorReading temp_get_temperature() { return {sample, sample_error}; }

// --- feature_values ---------------------------------------------------------

struct FeatureValueSetCall {
  std::string name;
  float value;
};

struct FeatureValueCapture {
  std::vector<FeatureValueSetCall> set_calls;
  int init_count{0};

  static FeatureValueCapture& instance() {
    static FeatureValueCapture s;
    return s;
  }
  static void reset() { instance() = FeatureValueCapture{}; }
};

void ha::feature_values_init(JsonArray /*features*/, bool /*controller_defaults*/) {
  FeatureValueCapture::instance().init_count++;
}

void feature_values_clear() {
  FeatureValueCapture::reset();
}

size_t feature_values_count() {
  return 0;
}

bool feature_values_set(const char* name, float value) {
  FeatureValueCapture::instance().set_calls.push_back({
    name ? name : "",
    value
  });
  return true;
}

bool feature_values_set(const char* name, const char* channel, float value) {
  return channel != nullptr && feature_values_set(name, value);
}

bool feature_values_get(size_t /*index*/, FeatureValue* /*value*/) {
  return false;
}

// --- storage ----------------------------------------------------------------

void   storage_get_features(JsonArray /*arr*/) {}
size_t storage_set_features(JsonArray /*arr*/) { return 0; }

static char   g_stored_uuid[37] = {};
static size_t g_stored_uuid_len  = 0;

size_t storage_get_uuid(char* buf) {
  if (buf) {
    strncpy(buf, g_stored_uuid, 36);
    buf[36] = '\0';
  }
  return g_stored_uuid_len;
}
size_t storage_set_uuid(const char* uuid) {
  strncpy(g_stored_uuid, uuid, 36);
  g_stored_uuid[36] = '\0';
  g_stored_uuid_len = strlen(g_stored_uuid);
  return g_stored_uuid_len;
}


void read_and_send_temperature();
void send_online_status();
extern JsonArray saved_features;

class TemperaturePublishTest : public ::testing::Test {
 protected:
  void ConfirmFault() {
    read_and_send_temperature();
    if (TEMPERATURE_FAULT_CONFIRM_MS > 0) {
      mock_advance_millis(TEMPERATURE_FAULT_CONFIRM_MS);
      read_and_send_temperature();
    }
  }

  void SetUp() override {
    saved_features.clear();
    JsonDocument features = buildFeatures();
    int i = 0;
    for (JsonObject f : features.as<JsonArray>()) {
      f["uuid"] = std::string("feature-") + std::to_string(i++);
      saved_features.add(f);
    }
    MqttNotifyCapture::reset();
    FeatureValueCapture::reset();
    sample = 23;
    sample_error = TEMP_SENSOR_OK;
    mock_set_millis(0);
    MqttMockState::reset();
    read_and_send_temperature();
    MqttNotifyCapture::reset();
    FeatureValueCapture::reset();
    alarm_calls.clear();
  }
};

TEST_F(TemperaturePublishTest, RegistersTemperatureStatusAndOnline) {
  ASSERT_EQ(saved_features.size(), 3);
  EXPECT_STREQ(saved_features[0]["name"].as<const char*>(), "temperature");
  EXPECT_STREQ(saved_features[1]["name"].as<const char*>(), "temperatureStatus");
  EXPECT_STREQ(saved_features[1]["spec"]["format"].as<const char*>(), "int");
  EXPECT_EQ(saved_features[1]["spec"]["min"].as<int>(), 0);
  EXPECT_EQ(saved_features[1]["spec"]["max"].as<int>(), 7);
  EXPECT_EQ(saved_features[1]["spec"]["step"].as<int>(), 1);
  EXPECT_STREQ(saved_features[2]["name"].as<const char*>(), "online");
  EXPECT_FLOAT_EQ(saved_features[0]["spec"]["min"].as<float>(), THERMOCOUPLE_MIN_C);
  EXPECT_FLOAT_EQ(saved_features[0]["spec"]["max"].as<float>(), THERMOCOUPLE_MAX_C);
}
TEST_F(TemperaturePublishTest, PublishesTemperatureWithoutRepeatingHealthyStatus) {
  read_and_send_temperature();
  const auto& calls = MqttNotifyCapture::instance().calls;
  ASSERT_EQ(calls.size(), 1);
  EXPECT_EQ(calls[0].type, "temperature");
  EXPECT_FLOAT_EQ(calls[0].value, 23);
  EXPECT_TRUE(alarm_calls.empty());
}
TEST_F(TemperaturePublishTest, FaultWithFiniteTemperatureShowsAndPublishesOnlyStatus) {
  sample = 23;
  sample_error = TEMP_SENSOR_INVALID_READING;
  ConfirmFault();
  const auto& calls = MqttNotifyCapture::instance().calls;
  ASSERT_EQ(calls.size(), 1);
  EXPECT_EQ(calls[0].type, "temperatureStatus");
  EXPECT_FLOAT_EQ(calls[0].value, 5);
  const auto& cached = FeatureValueCapture::instance().set_calls;
  ASSERT_EQ(cached.size(), 1);
  EXPECT_EQ(cached[0].name, "temperatureStatus");
  EXPECT_EQ(overlay_title, "Error 5");
  EXPECT_EQ(overlay_detail, "Unknown");

  sample_error = TEMP_SENSOR_OK;
  read_and_send_temperature();
  EXPECT_TRUE(overlay_title.empty());
  EXPECT_TRUE(overlay_detail.empty());
  ASSERT_EQ(calls.size(), 3);
  EXPECT_EQ(calls.back().type, "temperature");
}
TEST_F(TemperaturePublishTest, MissingStatusFeatureCannotUseTemperatureUuidForAlarms) {
  saved_features.remove(1);
  sample = NAN;
  sample_error = TEMP_SENSOR_OPEN_CIRCUIT;
  MqttMockState::instance().connected_val = true;
  ConfirmFault();
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  EXPECT_TRUE(alarm_calls.empty());
}
TEST_F(TemperaturePublishTest, PublishesOnline) {
  send_online_status();
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "online");
}
TEST_F(TemperaturePublishTest, FaultAndRecoveryTransitionsPublishStatusAndAlarmOnce) {
  MqttMockState::instance().connected_val = true;
  for (auto error : {TEMP_SENSOR_INIT_ERROR, TEMP_SENSOR_OPEN_CIRCUIT,
                     TEMP_SENSOR_SHORT_CIRCUIT, TEMP_SENSOR_OPEN_AND_SHORT,
                     TEMP_SENSOR_INVALID_READING}) {
    sample = NAN;
    sample_error = error;
    const auto count = alarm_calls.size();
    ConfirmFault();
    read_and_send_temperature();
    ASSERT_EQ(alarm_calls.size(), count + 1);
    EXPECT_EQ(alarm_calls.back().type, "temperature-status");
    EXPECT_EQ(alarm_calls.back().feature_uuid, "feature-1");
    EXPECT_EQ(alarm_calls.back().value, error);
  }
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 5);
  sample = 23;
  sample_error = TEMP_SENSOR_OK;
  read_and_send_temperature();
  ASSERT_EQ(alarm_calls.size(), 6);
  EXPECT_EQ(alarm_calls.back().type, "temperature-status");
  EXPECT_EQ(alarm_calls.back().feature_uuid, "feature-1");
  EXPECT_EQ(alarm_calls.back().value, TEMP_SENSOR_OK);
  const auto& calls = MqttNotifyCapture::instance().calls;
  EXPECT_EQ(calls[calls.size() - 2].type, "temperatureStatus");
  EXPECT_EQ(calls[calls.size() - 2].value, 0);
  read_and_send_temperature();
  EXPECT_EQ(alarm_calls.size(), 6);
  sample = NAN;
  sample_error = TEMP_SENSOR_INVALID_READING;
  ConfirmFault();
  EXPECT_EQ(alarm_calls.size(), 7);
}
TEST_F(TemperaturePublishTest, SkipsOfflineFaultAlarms) {
  sample = NAN;
  sample_error = TEMP_SENSOR_OPEN_CIRCUIT;
  MqttMockState::instance().connected_val = false;
  ConfirmFault();
  EXPECT_TRUE(alarm_calls.empty());
}
void publish_initial_values();
TEST_F(TemperaturePublishTest, ReconnectPublishesStatusOnlyWhenItChanges) {
  MqttMockState::instance().connected_val = true;
  publish_initial_values();
  EXPECT_TRUE(alarm_calls.empty());
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 2);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "temperature");
  sample = NAN;
  sample_error = TEMP_SENSOR_OPEN_CIRCUIT;
  ConfirmFault();
  publish_initial_values();
  publish_initial_values();
  const auto& calls = MqttNotifyCapture::instance().calls;
  ASSERT_EQ(calls.size(), 5);
  EXPECT_EQ(calls[2].type, "temperatureStatus");
  EXPECT_EQ(calls[2].value, TEMP_SENSOR_OPEN_CIRCUIT);
  EXPECT_EQ(calls[3].type, "online");
  EXPECT_EQ(calls[4].type, "online");
  ASSERT_EQ(alarm_calls.size(), 3);
  EXPECT_EQ(alarm_calls.back().value, TEMP_SENSOR_OPEN_CIRCUIT);
}

TEST_F(TemperaturePublishTest, HealthySampleRestartsFaultConfirmation) {
  if (TEMPERATURE_FAULT_CONFIRM_MS == 0) {
    GTEST_SKIP() << "Fault confirmation is disabled";
  }
  MqttMockState::instance().connected_val = true;
  sample_error = TEMP_SENSOR_OPEN_CIRCUIT;
  read_and_send_temperature();
  mock_advance_millis(TEMPERATURE_FAULT_CONFIRM_MS - 1);
  read_and_send_temperature();
  EXPECT_TRUE(overlay_title.empty());
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  EXPECT_TRUE(alarm_calls.empty());

  sample_error = TEMP_SENSOR_OK;
  read_and_send_temperature();
  MqttNotifyCapture::reset();

  sample_error = TEMP_SENSOR_OPEN_CIRCUIT;
  read_and_send_temperature();
  mock_advance_millis(TEMPERATURE_FAULT_CONFIRM_MS - 1);
  read_and_send_temperature();
  EXPECT_TRUE(overlay_title.empty());
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  EXPECT_TRUE(alarm_calls.empty());

  sample_error = TEMP_SENSOR_SHORT_CIRCUIT;
  mock_advance_millis(1);
  read_and_send_temperature();
  EXPECT_EQ(overlay_title, "Error 3");
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].value, TEMP_SENSOR_SHORT_CIRCUIT);
  ASSERT_EQ(alarm_calls.size(), 1);
  EXPECT_EQ(alarm_calls[0].value, TEMP_SENSOR_SHORT_CIRCUIT);
}

// The sketch host tests stub the ESP32 network-report worker.
void ha::schedule_network_report(const char*, const ha::RegistrationConfig&) {}
