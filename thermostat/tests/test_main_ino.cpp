#include <gtest/gtest.h>
#include <cstring>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

// Mock headers — must come before any production include.
#include <Arduino.h>
#include "WiFi.h"
#include "WiFiClientSecure.h"
#include "PubSubClient.h"
#include "TimeAlarms.h"

#include <ArduinoJson.h>

// secrets.h must come before any firmware header that uses SSL/MODEL/API_TOKEN.
#include "main_ino_config.h"
#include "secrets.h"

#ifndef HOT_ACTIVE_LOW
#define HOT_ACTIVE_LOW false
#endif

#ifndef COLD_ACTIVE_LOW
#define COLD_ACTIVE_LOW true
#endif

#ifndef FAN_ACTIVE_LOW
#define FAN_ACTIVE_LOW false
#endif

#ifndef PUMP_ACTIVE_LOW
#define PUMP_ACTIVE_LOW false
#endif

// Headers from the firmware (needed for function signatures only).
#include <HomeAnthillCore.h>
#include "temp_sensor.h"
#include <HomeAnthillDisplay.h>
#include "controller.h"


// =============================================================================
// Stubs — provide every external symbol that thermostat.ino references.
//
// None of the dependent .cpp files are compiled into this target.  These stubs
// link cleanly AND let tests control the observable behaviour of each boundary.
// setup() and loop() compile and link but are never called from tests.
// =============================================================================

// --- MQTT global supplied by the library (stubbed here) ---------------

PubSubClient mqtt_client;

const char* const ha::ca_cert = "test-ca";

// --- WiFi -----------------------------------------------------------


void ha::wifi_start_connect(const ha::WifiConfig& /*config*/)        {}
void ha::wifi_connect(const ha::WifiConfig& /*config*/, char* mac)     { strncpy(mac, "aa:bb:cc:dd:ee:ff", 17); mac[17] = '\0'; }
void ha::wifi_reconnect(const ha::WifiConfig& /*config*/, char* /*mac*/) {}
static int g_wifi_status = WL_CONNECTED;
static int g_wifi_sync_time_calls = 0;
int  ha::wifi_get_status()           { return g_wifi_status; }
void ha::wifi_sync_time()            { g_wifi_sync_time_calls++; }

void ha::wifi_populate_mac(char* mac) {
  strncpy(mac, "aa:bb:cc:dd:ee:ff", 17);
  mac[17] = '\0';
}

// --- registration -----------------------------------------------------------

int ha::register_server(WiFiClient&, const char*, const JsonDocument&,
                            const ha::RegistrationConfig&, bool) {
  return 0;
}


// --- Shared MQTT -----------------------------------------------------------

void ha::mqtt_init(Client& /*c*/, std::function<void(char*, uint8_t*, unsigned int)> /*cb*/, const ha::MqttConfig& /*config*/) {}
void ha::mqtt_connect(const char* /*uuid*/, const ha::MqttConfig& /*config*/) {}
bool ha::mqtt_try_connect_once(const char* /*uuid*/, const ha::MqttConfig& /*config*/) {
  auto& state = MqttMockState::instance();
  state.connected_val = state.connect_result;
  return state.connect_result;
}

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

struct AlarmCall {
  std::string device_uuid;
  std::string feature_uuid;
  std::string feature_name;
  std::string alarm_type;
  float value;
};

struct MqttAlarmCapture {
  std::vector<AlarmCall> calls;

  static MqttAlarmCapture& instance() {
    static MqttAlarmCapture s;
    return s;
  }
  static void reset() { instance().calls.clear(); }
};

void ha::mqtt_notify_alarm(const char* device_uuid, const char* feature_uuid, const char* feature_name, const char* alarm_type, float value,
                                const ha::MqttConfig& /*config*/, bool /*integer_value*/) {
  MqttAlarmCapture::instance().calls.push_back({
    device_uuid ? device_uuid : "",
    feature_uuid ? feature_uuid : "",
    feature_name ? feature_name : "",
    alarm_type ? alarm_type : "",
    value
  });
}

// --- storage ----------------------------------------------------------------

void   storage_get_features(JsonArray /*arr*/)     {}
size_t storage_set_features(JsonArray /*arr*/)     { return 0; }
void   storage_get_feature_values(JsonArray /*arr*/) {}
size_t storage_set_feature_values(JsonArray /*arr*/) { return 0; }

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

// --- feature_values ---------------------------------------------------------

struct FeatureValuesCapture {
  std::vector<NotifyCall> values;

  static FeatureValuesCapture& instance() {
    static FeatureValuesCapture s;
    return s;
  }
  static void reset() { instance().values.clear(); }
};

void ha::feature_values_init(JsonArray /*features*/, bool /*controller_defaults*/) {}
void feature_values_clear() {}
size_t feature_values_count() {
  return FeatureValuesCapture::instance().values.size();
}
bool feature_values_get(size_t index, FeatureValue* value) {
  auto& values = FeatureValuesCapture::instance().values;
  if (value == nullptr || index >= values.size()) {
    return false;
  }

  memset(value, 0, sizeof(*value));
  strncpy(value->name, values[index].type.c_str(), sizeof(value->name) - 1);
  strncpy(value->unit, "°C", sizeof(value->unit) - 1);
  value->value = values[index].value;
  value->has_value = true;
  return true;
}
bool feature_values_set(const char* name, float value) {
  FeatureValuesCapture::instance().values.push_back({
    "",
    "",
    name ? name : "",
    value
  });
  return true;
}

// --- temp_sensor (controllable return values) --------------------------------

static float g_temp = NAN;
static bool g_temp_expired = false;
void  temp_init_sensor()      {}
TemperatureReading temp_get_temperature() { return {g_temp, g_temp_expired}; }

// --- display (no-op; update_display calls are counted) ----------------------

size_t display_feature_index = 0;
static int g_display_message_calls = 0;
static std::string g_last_display_message_title;
static std::string g_last_display_message_detail;

struct UpdateDisplayCapture {
  std::string last_name;
  float last_value{NAN};
  std::string last_unit;
  int   call_count{0};
  static UpdateDisplayCapture& instance() {
    static UpdateDisplayCapture s;
    return s;
  }
  static void reset() { instance() = UpdateDisplayCapture{}; }
};

void ha::display_init(const ha::DisplayConfig&, const ha::DisplayPolicy&) {}
void ha::display_update() {
  auto& values = FeatureValuesCapture::instance().values;
  if (display_feature_index < values.size()) {
    UpdateDisplayCapture::instance().last_name = values[display_feature_index].type;
    UpdateDisplayCapture::instance().last_value = values[display_feature_index].value;
    UpdateDisplayCapture::instance().last_unit = "°C";
  }
  UpdateDisplayCapture::instance().call_count++;
}
void ha::display_force_update() {
  ha::display_update();
}
void ha::display_show_message(const char* title, const char* detail) {
  g_display_message_calls++;
  g_last_display_message_title = title == nullptr ? "" : title;
  g_last_display_message_detail = detail == nullptr ? "" : detail;
}
void ha::display_set_connectivity_status(bool, bool) {}
void ha::display_sleep_for(unsigned long) {}

// --- controller (controllable setpoint/tolerance; set_configuration captured) ---

static float g_setpoint  = 20.0f;
static float g_tolerance  = 5.0f;

float get_setpoint()  { return g_setpoint; }
float get_tolerance() { return g_tolerance; }

struct SetConfigCall {
  std::string payload;
  unsigned int length;
};
struct SetConfigCapture {
  std::vector<SetConfigCall> calls;
  static SetConfigCapture& instance() {
    static SetConfigCapture s;
    return s;
  }
  static void reset() { instance().calls.clear(); }
};

void set_configuration(const char* /*uuid*/, const char* /*mac*/,
                       JsonArray /*features*/,
                       uint8_t* payload, unsigned int length) {
  SetConfigCapture::instance().calls.push_back({
    payload ? std::string(reinterpret_cast<char*>(payload), length) : "",
    length
  });
}

// =============================================================================
// Forward-declare functions defined in thermostat.ino (no header).
// =============================================================================

bool         get_feature_uuid_by_name(char* featureUuid, size_t max_len, const char* name);
JsonDocument buildFeatures();
void         read_temp_sensor_value();
void         loop();
void         send_online_status();
void         publish_alarm(const char* feature_name, const char* channel, const char* alarm_type, float value);
void         alarms_init();
void         alarm_temperature_enable();
void         alarm_online_enable();
void         alarm_online_disable();
void         outputs_init();
#if OPERATING_MODE == 0
void         cooling_safety_reset();
#endif

// Forward-declare mqtt_callback (defined in thermostat.ino, no header).
void mqtt_callback(char* topic, uint8_t* payload, unsigned int length);

void         handle_connectivity();

enum ConnState {
  CONN_WIFI_WAITING,
  CONN_REGISTERING,
  CONN_MQTT_TRYING,
  CONN_ONLINE,
  CONN_COOLDOWN
};

extern ConnState     conn_state;
extern int           conn_attempts;
extern unsigned long conn_next_attempt_ms;
extern unsigned long conn_cooldown_until_ms;

static constexpr int WIFI_POLL_LIMIT = 45;
static constexpr unsigned long WIFI_POLL_INTERVAL_MS = 2000;

// Expose thermostat.ino globals so the fixture can reset them between tests.
extern JsonDocument doc_features;
extern JsonArray    saved_features;
extern char         saved_device_uuid[37];
extern AlarmID_t    alarm_temp;
extern AlarmID_t    alarm_online;
extern bool         sensor_fault;
extern int          thermostat_mode;
extern int          prev_thermostat_mode;
extern bool         fan_requested_active;
extern unsigned long fan_turn_off_at_ms;

// =============================================================================
// Constants — pin numbers from config.h
// =============================================================================

static constexpr uint8_t PIN_HEAT = HEAT;
static constexpr uint8_t PIN_COLD = COLD;
static constexpr uint8_t PIN_FAN  = FAN;
static constexpr uint8_t PIN_PUMP = PUMP;

static constexpr uint8_t outputLevel(bool active_low, bool active) {
  return active ? (active_low ? LOW : HIGH) : (active_low ? HIGH : LOW);
}

static constexpr uint8_t HEAT_ON = outputLevel(HOT_ACTIVE_LOW, true);
static constexpr uint8_t HEAT_OFF = outputLevel(HOT_ACTIVE_LOW, false);
static constexpr uint8_t COLD_ON = outputLevel(COLD_ACTIVE_LOW, true);
static constexpr uint8_t COLD_OFF = outputLevel(COLD_ACTIVE_LOW, false);
static constexpr uint8_t FAN_ON = outputLevel(FAN_ACTIVE_LOW, true);
static constexpr uint8_t FAN_OFF = outputLevel(FAN_ACTIVE_LOW, false);
static constexpr uint8_t PUMP_ON = outputLevel(PUMP_ACTIVE_LOW, true);
static constexpr uint8_t PUMP_OFF = outputLevel(PUMP_ACTIVE_LOW, false);

static constexpr int MODE_COOLING_FAULT = -1;
static constexpr int MODE_SLEEP = 0;
static constexpr int MODE_COLD = 1;
static constexpr int MODE_HEAT = 2;

// =============================================================================
// Fixture
// =============================================================================

class MainInoTest : public ::testing::Test {
protected:
  void SetUp() override {
    // Reset .ino globals.
    doc_features.clear();
    saved_features = doc_features.to<JsonArray>();
    memset(saved_device_uuid, 0, sizeof(saved_device_uuid));

    // Reset stubs.
    MqttNotifyCapture::reset();
    MqttAlarmCapture::reset();
    UpdateDisplayCapture::reset();
    FeatureValuesCapture::reset();
    SetConfigCapture::reset();
    MqttMockState::reset();
    GpioMockState::reset();
    Alarm.reset();

    g_temp        = NAN;
    g_temp_expired = false;
    sensor_fault = false;
    g_setpoint    = 20.0f;
    g_tolerance   =  5.0f;
    g_wifi_status = WL_CONNECTED;
    g_wifi_sync_time_calls = 0;
    g_stored_uuid_len = 0;
    memset(g_stored_uuid, 0, sizeof(g_stored_uuid));
    conn_state = CONN_WIFI_WAITING;
    conn_attempts = 0;
    conn_next_attempt_ms = 0;
    conn_cooldown_until_ms = 0;
    thermostat_mode = MODE_SLEEP;
    prev_thermostat_mode = MODE_SLEEP;
#if OPERATING_MODE == 0
    cooling_safety_reset();
#endif
    fan_requested_active = false;
    fan_turn_off_at_ms = 0;
    display_feature_index = 0;
    g_display_message_calls = 0;
    g_last_display_message_title.clear();
    g_last_display_message_detail.clear();
    mock_set_millis(0);
  }

  void addFeature(const char* name, const char* uuid) {
    JsonObject f = saved_features.add<JsonObject>();
    f["name"] = name;
    f["uuid"] = uuid;
    if (strcmp(name, "temperature") == 0) {
      f["channel"] = "thermocoupleTemperature";
    } else if (strcmp(name, "mode") == 0) {
      f["channel"] = "thermostatMode";
    }
  }
};

TEST_F(MainInoTest, OutputsInitStartsAllOutputsOff) {
  outputs_init();

  auto& gpio = GpioMockState::instance();
  EXPECT_TRUE(gpio.preloaded_before_pin_mode[PIN_HEAT]);
  EXPECT_TRUE(gpio.preloaded_before_pin_mode[PIN_COLD]);
  EXPECT_TRUE(gpio.preloaded_before_pin_mode[PIN_PUMP]);
  EXPECT_TRUE(gpio.preloaded_before_pin_mode[PIN_FAN]);
  EXPECT_EQ(gpio.preloaded_values[PIN_HEAT], HEAT_OFF);
  EXPECT_EQ(gpio.preloaded_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(gpio.preloaded_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(gpio.preloaded_values[PIN_FAN], FAN_OFF);
  EXPECT_EQ(gpio.pin_values[PIN_HEAT], HEAT_OFF);
  EXPECT_EQ(gpio.pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(gpio.pin_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(gpio.pin_values[PIN_FAN], FAN_OFF);
}

// =============================================================================
// get_feature_uuid_by_name
// =============================================================================

TEST_F(MainInoTest, GetFeatureUuidByNameFindsAllFeatures) {
  addFeature("setpoint",    "sp-uuid-0000-0000-000000000001");
  addFeature("tolerance",   "tl-uuid-0000-0000-000000000002");
  addFeature("temperature", "tm-uuid-0000-0000-000000000003");
  addFeature("online",      "on-uuid-0000-0000-000000000004");

  char buf[37] = {};
  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "setpoint"));
  EXPECT_STREQ(buf, "sp-uuid-0000-0000-000000000001");

  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "tolerance"));
  EXPECT_STREQ(buf, "tl-uuid-0000-0000-000000000002");

  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "temperature"));
  EXPECT_STREQ(buf, "tm-uuid-0000-0000-000000000003");

  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "online"));
  EXPECT_STREQ(buf, "on-uuid-0000-0000-000000000004");
}

TEST_F(MainInoTest, GetFeatureUuidByNameReturnsFalseWhenNotFound) {
  addFeature("setpoint", "sp-uuid-0000-0000-000000000001");

  char buf[37] = {};
  EXPECT_FALSE(get_feature_uuid_by_name(buf, sizeof(buf), "humidity"));
  EXPECT_STREQ(buf, "");
}

TEST_F(MainInoTest, GetFeatureUuidByNameReturnsFalseOnEmptyFeatures) {
  char buf[37] = {};
  EXPECT_FALSE(get_feature_uuid_by_name(buf, sizeof(buf), "temperature"));
  EXPECT_STREQ(buf, "");
}

TEST_F(MainInoTest, GetFeatureUuidByNameSkipsEntriesWithNullFields) {
  // Entry with name but no uuid → skipped.
  JsonObject bad = saved_features.add<JsonObject>();
  bad["name"] = "setpoint";

  addFeature("tolerance", "tl-uuid-0000-0000-000000000002");

  char buf[37] = {};
  EXPECT_FALSE(get_feature_uuid_by_name(buf, sizeof(buf), "setpoint"));
  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "tolerance"));
}

TEST_F(MainInoTest, GetFeatureUuidByNameTruncatesUuidToBufferSize) {
  addFeature("setpoint", "sp-uuid-0000-0000-000000000001");

  char buf[5] = {};
  get_feature_uuid_by_name(buf, sizeof(buf), "setpoint");
  EXPECT_EQ(buf[sizeof(buf) - 1], '\0');
  EXPECT_EQ(strnlen(buf, sizeof(buf)), 4u);
}

// =============================================================================
// buildFeatures
// =============================================================================

TEST_F(MainInoTest, BuildFeaturesReturnsFiveFeatures) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  ASSERT_EQ(arr.size(), 5u);
  EXPECT_STREQ(arr[0]["name"].as<const char*>(), "setpoint");
  EXPECT_STREQ(arr[1]["name"].as<const char*>(), "tolerance");
  EXPECT_STREQ(arr[2]["name"].as<const char*>(), "temperature");
  EXPECT_STREQ(arr[3]["name"].as<const char*>(), "mode");
  EXPECT_STREQ(arr[4]["name"].as<const char*>(), "online");
}

TEST_F(MainInoTest, BuildFeaturesHasCorrectFieldsPerEntry) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  // setpoint — controller
  EXPECT_STREQ(arr[0]["type"].as<const char*>(), "controller");
  EXPECT_STREQ(arr[0]["unit"].as<const char*>(), "°C");
  EXPECT_TRUE(arr[0]["enable"].as<bool>());
  EXPECT_EQ(arr[0]["order"].as<int>(), 1);

  // tolerance — controller
  EXPECT_STREQ(arr[1]["type"].as<const char*>(), "controller");
  EXPECT_STREQ(arr[1]["unit"].as<const char*>(), "°C");
  EXPECT_TRUE(arr[1]["enable"].as<bool>());
  EXPECT_EQ(arr[1]["order"].as<int>(), 2);

  // temperature — sensor
  EXPECT_STREQ(arr[2]["type"].as<const char*>(), "sensor");
  EXPECT_STREQ(arr[2]["unit"].as<const char*>(), "°C");
  EXPECT_TRUE(arr[2]["enable"].as<bool>());
  EXPECT_EQ(arr[2]["order"].as<int>(), 3);

  // mode — sensor
  EXPECT_STREQ(arr[3]["type"].as<const char*>(), "sensor");
  EXPECT_STREQ(arr[3]["unit"].as<const char*>(), "-");
  EXPECT_TRUE(arr[3]["enable"].as<bool>());
  EXPECT_EQ(arr[3]["order"].as<int>(), 4);

  // online — sensor
  EXPECT_STREQ(arr[4]["type"].as<const char*>(), "sensor");
  EXPECT_STREQ(arr[4]["unit"].as<const char*>(), "-");
  EXPECT_TRUE(arr[4]["enable"].as<bool>());
  EXPECT_EQ(arr[4]["order"].as<int>(), 5);
}

TEST_F(MainInoTest, BuildFeaturesIncludesAdmissionSpecs) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  JsonObject setpointSpec = arr[0]["spec"].as<JsonObject>();
  ASSERT_FALSE(setpointSpec.isNull());
  EXPECT_STREQ(setpointSpec["format"].as<const char*>(), "float");
  EXPECT_FLOAT_EQ(setpointSpec["min"].as<float>(), 10.0f);
  EXPECT_FLOAT_EQ(setpointSpec["max"].as<float>(), 35.0f);
  EXPECT_FLOAT_EQ(setpointSpec["step"].as<float>(), 0.5f);
  EXPECT_TRUE(setpointSpec["list"].isNull());

  JsonObject toleranceSpec = arr[1]["spec"].as<JsonObject>();
  ASSERT_FALSE(toleranceSpec.isNull());
  EXPECT_STREQ(toleranceSpec["format"].as<const char*>(), "float");
  EXPECT_FLOAT_EQ(toleranceSpec["min"].as<float>(), 0.0f);
  EXPECT_FLOAT_EQ(toleranceSpec["max"].as<float>(), 10.0f);
  EXPECT_FLOAT_EQ(toleranceSpec["step"].as<float>(), 0.5f);
  EXPECT_TRUE(toleranceSpec["list"].isNull());

  JsonObject temperatureSpec = arr[2]["spec"].as<JsonObject>();
  ASSERT_FALSE(temperatureSpec.isNull());
  EXPECT_STREQ(temperatureSpec["format"].as<const char*>(), "float");
  EXPECT_FLOAT_EQ(temperatureSpec["min"].as<float>(), -40.0f);
  EXPECT_FLOAT_EQ(temperatureSpec["max"].as<float>(), 200.0f);
  EXPECT_FLOAT_EQ(temperatureSpec["step"].as<float>(), 0.01f);
  EXPECT_TRUE(temperatureSpec["list"].isNull());

  JsonObject modeSpec = arr[3]["spec"].as<JsonObject>();
  ASSERT_FALSE(modeSpec.isNull());
  EXPECT_STREQ(modeSpec["format"].as<const char*>(), "float");
  EXPECT_FLOAT_EQ(modeSpec["min"].as<float>(), -1.0f);
  EXPECT_FLOAT_EQ(modeSpec["max"].as<float>(), 2.0f);
  EXPECT_FLOAT_EQ(modeSpec["step"].as<float>(), 1.0f);
  EXPECT_TRUE(modeSpec["list"].isNull());

  JsonObject onlineSpec = arr[4]["spec"].as<JsonObject>();
  ASSERT_FALSE(onlineSpec.isNull());
  EXPECT_STREQ(onlineSpec["format"].as<const char*>(), "bool");
  EXPECT_TRUE(onlineSpec["list"].isNull());
}

// =============================================================================
// read_temp_sensor_value — NaN guard
// =============================================================================

TEST_F(MainInoTest, ReadTempSkipsEverythingWhenNan) {
  g_temp = NAN;

  read_temp_sensor_value();

  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 0u);
  EXPECT_EQ(UpdateDisplayCapture::instance().call_count, 0);
  EXPECT_TRUE(GpioMockState::instance().pin_values.empty());
}

// =============================================================================
// read_temp_sensor_value — display update
// =============================================================================

TEST_F(MainInoTest, ReadTempCachesDisplayValueWithoutForcingRefresh) {
  g_temp = 20.0f;

  read_temp_sensor_value();

  EXPECT_EQ(UpdateDisplayCapture::instance().call_count, 0);
  ASSERT_EQ(FeatureValuesCapture::instance().values.size(), 1u);
  EXPECT_EQ(FeatureValuesCapture::instance().values[0].type, "temperature");
  EXPECT_FLOAT_EQ(FeatureValuesCapture::instance().values[0].value, 20.0f);
}

// =============================================================================
// read_temp_sensor_value — MQTT publish
// =============================================================================

TEST_F(MainInoTest, ReadTempPublishesWhenConnectedAndFeatureFound) {
  MqttMockState::instance().connected_val = true;
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("temperature", "tm-uuid-0000-0000-000000000003");
  g_temp = 22.0f;

  read_temp_sensor_value();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "temperature");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[0].value, 22.0f);
}

TEST_F(MainInoTest, ReadTempPublishesModeOnlyWhenModeChanges) {
  MqttMockState::instance().connected_val = true;
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("temperature", "tm-uuid-0000-0000-000000000003");
  addFeature("mode", "mode-uuid-0000-0000-00000000004");
#if OPERATING_MODE == 0
  g_temp = 28.0f;
  const int expected_mode = MODE_COLD;
#else
  g_temp = 12.0f;
  const int expected_mode = MODE_HEAT;
#endif

  read_temp_sensor_value();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 2u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "temperature");
  EXPECT_EQ(MqttNotifyCapture::instance().calls[1].type, "mode");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[1].value,
                  static_cast<float>(expected_mode));

  read_temp_sensor_value();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 3u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[2].type, "temperature");
}

TEST_F(MainInoTest, ReadTempSkipsPublishWhenNotConnected) {
  MqttMockState::instance().connected_val = false;
  addFeature("temperature", "tm-uuid-0000-0000-000000000003");
  g_temp = 22.0f;

  read_temp_sensor_value();

  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 0u);
}

TEST_F(MainInoTest, ReadTempSkipsPublishWhenFeatureNotFound) {
  MqttMockState::instance().connected_val = true;
  // No features registered → UUID lookup fails.
  g_temp = 22.0f;

  read_temp_sensor_value();

  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 0u);
}

// =============================================================================
// send_online_status and alarms
// =============================================================================

TEST_F(MainInoTest, SendOnlineSkipsPublishWhenNotConnected) {
  MqttMockState::instance().connected_val = false;
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("online", "on-uuid-0000-0000-000000000004");

  send_online_status();

  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 0u);
}

TEST_F(MainInoTest, SendOnlinePublishesWhenConnectedAndFeatureFound) {
  MqttMockState::instance().connected_val = true;
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("online", "on-uuid-0000-0000-000000000004");

  send_online_status();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "online");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[0].value, 1.0f);
}

TEST_F(MainInoTest, PublishAlarmSkipsWhenMqttIsDisconnected) {
  MqttMockState::instance().connected_val = false;
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("mode", "mode-uuid-0000-0000-000000000005");

  publish_alarm("mode", "thermostatMode", "thermostat-mode-error", -1.0f);

  EXPECT_EQ(MqttAlarmCapture::instance().calls.size(), 0u);
}

TEST_F(MainInoTest, PublishAlarmUsesRegisteredModeFeatureWhenConnected) {
  MqttMockState::instance().connected_val = true;
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("mode", "mode-uuid-0000-0000-000000000005");

  publish_alarm("mode", "thermostatMode", "thermostat-mode-error", -1.0f);

  ASSERT_EQ(MqttAlarmCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttAlarmCapture::instance().calls[0].feature_uuid,
            "mode-uuid-0000-0000-000000000005");
  EXPECT_EQ(MqttAlarmCapture::instance().calls[0].feature_name, "mode");
  EXPECT_EQ(MqttAlarmCapture::instance().calls[0].alarm_type, "thermostat-mode-error");
  EXPECT_FLOAT_EQ(MqttAlarmCapture::instance().calls[0].value, -1.0f);
}

TEST_F(MainInoTest, TemperatureAlarmCanBeEnabledWithoutOnlineAlarm) {
  alarms_init();

  alarm_temperature_enable();

  EXPECT_TRUE(Alarm.isEnabled(alarm_temp));
  EXPECT_FALSE(Alarm.isEnabled(alarm_online));
}

TEST_F(MainInoTest, TemperatureAlarmRunsEveryFiveSeconds) {
  alarms_init();

  EXPECT_EQ(Alarm.period(alarm_temp), 5UL);
}

TEST_F(MainInoTest, MqttConnectEnablesOnlineAlarmAndPublishesInitialOnline) {
  alarms_init();
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("online", "on-uuid-0000-0000-000000000004");
  conn_state = CONN_MQTT_TRYING;

  handle_connectivity();

  EXPECT_EQ(conn_state, CONN_ONLINE);
  EXPECT_TRUE(Alarm.isEnabled(alarm_online));
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "online");
}

TEST_F(MainInoTest, MqttDropDisablesOnlineAlarm) {
  alarms_init();
  alarm_online_enable();
  conn_state = CONN_ONLINE;
  MqttMockState::instance().connected_val = false;

  handle_connectivity();

  EXPECT_EQ(conn_state, CONN_MQTT_TRYING);
  EXPECT_FALSE(Alarm.isEnabled(alarm_online));
}

// =============================================================================
// read_temp_sensor_value — hysteretic GPIO control
// =============================================================================

#if OPERATING_MODE == 0

TEST_F(MainInoTest, ReadTempTooHotActivatesCoolingOnly) {
  // temp(28) > setpoint(20) starts cooling.
  g_temp      = 28.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_HEAT), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN],  FAN_ON);
}

TEST_F(MainInoTest, ReadTempTooColdLeavesCoolingOutputsOff) {
  g_temp      = 12.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_HEAT), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN],  FAN_OFF);
}

TEST_F(MainInoTest, ReadTempExactlyAtUpperBoundStartsCooling) {
  g_temp      = 25.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_HEAT), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN],  FAN_ON);
}

TEST_F(MainInoTest, CoolingStopsAtSetpointAndWaitsForUpperToleranceToRestart) {
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  g_temp = 22.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(prev_thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);

  GpioMockState::reset();
  g_temp = 22.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(prev_thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);

  GpioMockState::reset();
  g_temp = 20.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(prev_thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);

  GpioMockState::reset();
  g_temp = 22.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(prev_thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);

  GpioMockState::reset();
  g_temp = 24.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(prev_thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);

  GpioMockState::reset();
  g_temp = 25.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(prev_thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN], FAN_ON);
}

TEST_F(MainInoTest, ReadTempAtSetpointKeepsCoolingOutputsOff) {
  g_temp      = 20.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_HEAT), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN], FAN_OFF);
}

#if COOLING_SHORT_RISE_CHECK_SECONDS > 0
TEST_F(MainInoTest, CoolingShortCheckAllowsFlatTemperature) {
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_advance_millis(COOLING_SHORT_RISE_CHECK_SECONDS * 1000UL);
  GpioMockState::reset();
  g_temp = 28.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
}

TEST_F(MainInoTest, CoolingShortCheckFaultsWhenTemperatureRises) {
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_advance_millis(COOLING_SHORT_RISE_CHECK_SECONDS * 1000UL);
  GpioMockState::reset();
  g_temp = 28.1f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COOLING_FAULT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN],
            FAN_TURN_OFF_DELAY_SECONDS > 0 ? FAN_ON : FAN_OFF);
}

TEST_F(MainInoTest, CoolingFaultPublishesModeErrorAlarmWhenConnected) {
  MqttMockState::instance().connected_val = true;
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("mode", "mode-uuid-0000-0000-000000000005");
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_advance_millis(COOLING_SHORT_RISE_CHECK_SECONDS * 1000UL);
  g_temp = 28.1f;
  read_temp_sensor_value();

  ASSERT_EQ(thermostat_mode, MODE_COOLING_FAULT);
  ASSERT_EQ(MqttAlarmCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttAlarmCapture::instance().calls[0].feature_name, "mode");
  EXPECT_EQ(MqttAlarmCapture::instance().calls[0].alarm_type, "thermostat-mode-error");
  EXPECT_FLOAT_EQ(MqttAlarmCapture::instance().calls[0].value, -1.0f);
}

#endif

#if COOLING_WIDE_RISE_CHECK_SECONDS > 0
TEST_F(MainInoTest, CoolingWideCheckFaultsWhenTemperatureRises) {
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_advance_millis(COOLING_SHORT_RISE_CHECK_SECONDS * 1000UL);
  g_temp = 27.0f;
  read_temp_sensor_value();

  mock_set_millis(COOLING_WIDE_RISE_CHECK_SECONDS * 1000UL);
  GpioMockState::reset();
  g_temp = 28.1f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COOLING_FAULT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
}

TEST_F(MainInoTest, CoolingWideCheckAllowsFlatTemperature) {
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_advance_millis(COOLING_SHORT_RISE_CHECK_SECONDS * 1000UL);
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_set_millis(COOLING_WIDE_RISE_CHECK_SECONDS * 1000UL);
  GpioMockState::reset();
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
}

#endif

#if COOLING_SHORT_RISE_CHECK_SECONDS > 0
TEST_F(MainInoTest, CoolingFaultStaysLatchedAndServicesFanCooldown) {
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_advance_millis(COOLING_SHORT_RISE_CHECK_SECONDS * 1000UL);
  g_temp = 29.0f;
  read_temp_sensor_value();
  ASSERT_EQ(thermostat_mode, MODE_COOLING_FAULT);

  mock_advance_millis(FAN_TURN_OFF_DELAY_SECONDS * 1000UL);
  GpioMockState::reset();
  g_temp = 19.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_COOLING_FAULT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN], FAN_OFF);
}
#endif

#if COOLING_SHORT_RISE_CHECK_SECONDS == 0
TEST_F(MainInoTest, DisabledShortCheckAllowsRiseImmediatelyAndBeforeWideDeadline) {
  g_temp = 28.0f;
  read_temp_sensor_value();

  g_temp = 28.1f;
  read_temp_sensor_value();
  EXPECT_EQ(thermostat_mode, MODE_COLD);

  mock_advance_millis(1000);
  g_temp = 28.2f;
  read_temp_sensor_value();
  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
}
#endif

#if COOLING_WIDE_RISE_CHECK_SECONDS == 0
TEST_F(MainInoTest, DisabledWideCheckAllowsRiseAfterPassingEnabledShortCheck) {
  g_temp = 28.0f;
  read_temp_sensor_value();

  mock_advance_millis(COOLING_SHORT_RISE_CHECK_SECONDS * 1000UL);
  read_temp_sensor_value();
  EXPECT_EQ(thermostat_mode, MODE_COLD);

  mock_advance_millis(1800000UL);
  g_temp = 29.0f;
  read_temp_sensor_value();
  EXPECT_EQ(thermostat_mode, MODE_COLD);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
}
#endif

#else

TEST_F(MainInoTest, ReadTempTooColdActivatesHeatingOnly) {
  g_temp      = 12.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_COLD), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_PUMP), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_FAN), 0u);
}

TEST_F(MainInoTest, ReadTempTooHotLeavesHeatingOutputOff) {
  g_temp      = 28.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_COLD), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_PUMP), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_FAN), 0u);
}

TEST_F(MainInoTest, ReadTempExactlyAtLowerBoundStartsHeating) {
  g_temp      = 15.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_ON);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_COLD), 0u);
}

TEST_F(MainInoTest, HeatingStopsAtSetpointAndWaitsForLowerToleranceToRestart) {
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  g_temp = 18.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_HEAT);
  EXPECT_EQ(prev_thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_ON);

  GpioMockState::reset();
  g_temp = 18.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_HEAT);
  EXPECT_EQ(prev_thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_ON);

  GpioMockState::reset();
  g_temp = 20.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(prev_thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_OFF);

  GpioMockState::reset();
  g_temp = 18.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(prev_thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_OFF);

  GpioMockState::reset();
  g_temp = 16.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(prev_thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_OFF);

  GpioMockState::reset();
  g_temp = 15.0f;
  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_HEAT);
  EXPECT_EQ(prev_thermostat_mode, MODE_HEAT);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_ON);
}

TEST_F(MainInoTest, ReadTempAtSetpointKeepsHeatingOutputOff) {
  g_temp      = 20.0f;
  g_setpoint  = 20.0f;
  g_tolerance =  5.0f;

  read_temp_sensor_value();

  EXPECT_EQ(thermostat_mode, MODE_SLEEP);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_COLD), 0u);
}

#endif

// =============================================================================
// mqtt_callback — delegates to set_configuration
// =============================================================================

TEST_F(MainInoTest, MqttCallbackDelegatesToSetConfiguration) {
  const char* topic   = "devices/dev-uuid/values";
  const char* payload = R"([{"featureName":"setpoint","value":22}])";
  auto*        p      = reinterpret_cast<uint8_t*>(const_cast<char*>(payload));
  unsigned int len    = static_cast<unsigned int>(strlen(payload));

  mqtt_callback(const_cast<char*>(topic), p, len);

  ASSERT_EQ(SetConfigCapture::instance().calls.size(), 1u);
  EXPECT_NE(SetConfigCapture::instance().calls[0].payload.find("setpoint"),
            std::string::npos);
  EXPECT_EQ(SetConfigCapture::instance().calls[0].length, len);
  ASSERT_EQ(FeatureValuesCapture::instance().values.size(), 1u);
  EXPECT_EQ(FeatureValuesCapture::instance().values[0].type, "setpoint");
  EXPECT_FLOAT_EQ(FeatureValuesCapture::instance().values[0].value, 22.0f);
  EXPECT_EQ(g_display_message_calls, 1);
  EXPECT_EQ(g_last_display_message_title, "Command");
  EXPECT_EQ(g_last_display_message_detail, "Received");
}

TEST_F(MainInoTest, MqttCallbackRecordsCommandValuesAndShowsCommandMessage) {
  const char* topic   = "devices/dev-uuid/values";
  const char* payload = R"([{"featureName":"setpoint","value":22},{"featureName":"tolerance","value":1.5}])";
  auto*        p      = reinterpret_cast<uint8_t*>(const_cast<char*>(payload));

  alarms_init();
  mqtt_callback(const_cast<char*>(topic), p,
                static_cast<unsigned int>(strlen(payload)));

  ASSERT_EQ(FeatureValuesCapture::instance().values.size(), 2u);
  EXPECT_EQ(FeatureValuesCapture::instance().values[0].type, "setpoint");
  EXPECT_FLOAT_EQ(FeatureValuesCapture::instance().values[0].value, 22.0f);
  EXPECT_EQ(FeatureValuesCapture::instance().values[1].type, "tolerance");
  EXPECT_FLOAT_EQ(FeatureValuesCapture::instance().values[1].value, 1.5f);
  EXPECT_EQ(g_display_message_calls, 1);
  EXPECT_EQ(g_last_display_message_title, "Command");
  EXPECT_EQ(g_last_display_message_detail, "Received");
}

TEST_F(MainInoTest, TemperatureReadUpdatesCacheAfterCommandMessage) {
  const char* topic   = "devices/dev-uuid/values";
  const char* payload = R"([{"featureName":"setpoint","value":22},{"featureName":"tolerance","value":1.5}])";
  auto*        p      = reinterpret_cast<uint8_t*>(const_cast<char*>(payload));

  alarms_init();
  mqtt_callback(const_cast<char*>(topic), p,
                static_cast<unsigned int>(strlen(payload)));
  ASSERT_EQ(g_display_message_calls, 1);

  g_temp = 19.25f;
  read_temp_sensor_value();

  const size_t expected_value_count = OPERATING_MODE == 1 ? 4u : 3u;
  ASSERT_EQ(FeatureValuesCapture::instance().values.size(), expected_value_count);
  EXPECT_EQ(FeatureValuesCapture::instance().values[0].type, "setpoint");
  EXPECT_EQ(FeatureValuesCapture::instance().values[1].type, "tolerance");
  EXPECT_EQ(FeatureValuesCapture::instance().values[2].type, "temperature");
  EXPECT_FLOAT_EQ(FeatureValuesCapture::instance().values[2].value, 19.25f);
#if OPERATING_MODE == 1
  EXPECT_EQ(FeatureValuesCapture::instance().values[3].type, "mode");
  EXPECT_FLOAT_EQ(FeatureValuesCapture::instance().values[3].value,
                  static_cast<float>(MODE_HEAT));
#endif
}

TEST_F(MainInoTest, WifiConnectedSyncsTimeBeforeRegistrationOrMqtt) {
  handle_connectivity();

  EXPECT_EQ(g_wifi_sync_time_calls, 1);
  EXPECT_NE(conn_state, CONN_WIFI_WAITING);
}

TEST_F(MainInoTest, WifiPollingDoesNotBurnAttemptsBeforeRetryWindowElapses) {
  g_wifi_status = 0;

  handle_connectivity();
  EXPECT_EQ(conn_attempts, 1);

  for (int i = 0; i < 19; ++i) {
    mock_advance_millis(100);
    handle_connectivity();
  }

  EXPECT_EQ(conn_attempts, 1);
  EXPECT_EQ(conn_state, CONN_WIFI_WAITING);
  EXPECT_EQ(conn_cooldown_until_ms, 0UL);
}

TEST_F(MainInoTest, WifiPollingEntersCooldownOnlyAfterTimedPollBudgetIsSpent) {
  g_wifi_status = 0;

  handle_connectivity();
  EXPECT_EQ(conn_attempts, 1);

  for (int i = 0; i < WIFI_POLL_LIMIT - 1; ++i) {
    mock_advance_millis(WIFI_POLL_INTERVAL_MS);
    handle_connectivity();
  }

  EXPECT_EQ(conn_attempts, WIFI_POLL_LIMIT);
  EXPECT_EQ(conn_state, CONN_WIFI_WAITING);
  EXPECT_EQ(conn_cooldown_until_ms, 0UL);

  mock_advance_millis(WIFI_POLL_INTERVAL_MS);
  handle_connectivity();

  EXPECT_EQ(conn_attempts, WIFI_POLL_LIMIT + 1);
  EXPECT_EQ(conn_state, CONN_COOLDOWN);
  EXPECT_GT(conn_cooldown_until_ms, millis());
}

// Accepted-measurement timeout must override control in both build modes.
TEST_F(MainInoTest, ExpiredMeasurementStopsSelectedOutputsAndLatches) {
#if OPERATING_MODE == 1
  g_temp = 12.0f;
#else
  g_temp = 28.0f;
#endif
  read_temp_sensor_value();
#if OPERATING_MODE == 1
  ASSERT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_ON);
#else
  ASSERT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_ON);
  ASSERT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_ON);
#endif
  MqttNotifyCapture::reset();
  g_temp_expired = true; // Sensor still returns its old finite cached value.
  read_temp_sensor_value();
  ASSERT_TRUE(sensor_fault);
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  g_temp_expired = false; // A later accepted read must not restart control.
  GpioMockState::reset();
  read_temp_sensor_value();
  EXPECT_TRUE(sensor_fault);
#if OPERATING_MODE == 1
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_COLD), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_PUMP), 0u);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_FAN), 0u);
#else
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values.count(PIN_HEAT), 0u);
#endif
}

TEST_F(MainInoTest, NoAcceptedStartupMeasurementLatchesFaultAndKeepsOutputsOff) {
  g_temp = NAN;
  g_temp_expired = true;
  read_temp_sensor_value();
  ASSERT_TRUE(sensor_fault);
#if OPERATING_MODE == 1
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_HEAT], HEAT_OFF);
#else
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN], FAN_OFF);
#endif
}

#if OPERATING_MODE == 0
TEST_F(MainInoTest, SensorFaultServicesFanDeadlineInLoopWithoutFurtherSensorReads) {
  g_temp = 28.0f;
  read_temp_sensor_value();
  ASSERT_EQ(GpioMockState::instance().pin_values[PIN_FAN], FAN_ON);
  g_temp = NAN;
  g_temp_expired = true;
  read_temp_sensor_value();
  ASSERT_TRUE(sensor_fault);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN],
            FAN_TURN_OFF_DELAY_SECONDS > 0 ? FAN_ON : FAN_OFF);

  // Prevent connectivity work from invoking extra temperature reads.
  g_wifi_status = 0; // Disconnected in the WiFi mock.
  conn_next_attempt_ms = 10000000UL;
#if FAN_TURN_OFF_DELAY_SECONDS > 0
  const unsigned long deadline = fan_turn_off_at_ms;
  mock_advance_millis(FAN_TURN_OFF_DELAY_SECONDS * 1000UL - 1);
  loop();
  EXPECT_EQ(fan_turn_off_at_ms, deadline); // Repeated OFF must not postpone it.
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN], FAN_ON);
  mock_advance_millis(1);
#endif
  loop();
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_FAN], FAN_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_COLD], COLD_OFF);
  EXPECT_EQ(GpioMockState::instance().pin_values[PIN_PUMP], PUMP_OFF);
}
#endif
