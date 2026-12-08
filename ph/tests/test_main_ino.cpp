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
#include "connectivity_config.h"
#include "secrets.h"
#include "device_features.h"

// Headers from the firmware (needed for function signatures only).
#include <HomeAnthillCore.h>
#include "ph_sensor.h"


// =============================================================================
// Stubs — provide every external symbol that <main-project-arduino-file>.ino references.
//
// None of the dependent .cpp files are compiled into this target.  These stubs
// link cleanly AND let tests control the observable behaviour of each boundary.
// setup() and loop() are exercised with mocked networking, storage, and sensors.
// =============================================================================

// --- MQTT global supplied by the library (stubbed here) ---------------

PubSubClient mqtt_client;

static int g_wifi_connect_calls = 0;
static int g_wifi_reconnect_calls = 0;
static int g_wifi_status_calls = 0;
static int g_wifi_status = WL_CONNECTED;
static int g_registration_calls = 0;
static int g_registration_result = 0;
static int g_mqtt_init_calls = 0;
static int g_mqtt_connect_calls = 0;
static int g_sensor_init_calls = 0;
static int g_sensor_update_calls = 0;
static int g_display_update_calls = 0;
static int g_display_connectivity_calls = 0;
static int g_uuid_reads = 0;
static int g_feature_reads = 0;
static bool g_have_stored_features = false;

const char* const ha::ca_cert = "test-ca";

// --- WiFi -----------------------------------------------------------


void ha::wifi_reconnect(const ha::WifiConfig&, char*) {
  g_wifi_reconnect_calls++;
  g_wifi_status = WL_CONNECTED;
}
int ha::wifi_get_status() {
  g_wifi_status_calls++;
  return g_wifi_status;
}

void ha::wifi_connect(const ha::WifiConfig& /*config*/, char* mac) {
  g_wifi_connect_calls++;
  strncpy(mac, "aa:bb:cc:dd:ee:ff", 17);
  mac[17] = '\0';
}

// --- registration -----------------------------------------------------------

int ha::register_server(WiFiClient&, const char*, const JsonDocument&,
                            const ha::RegistrationConfig&, bool) {
  g_registration_calls++;
  return g_registration_result;
}


// --- Shared MQTT -----------------------------------------------------------

void ha::mqtt_init(Client& /*c*/, std::function<void(char*, uint8_t*, unsigned int)> /*cb*/, const ha::MqttConfig& /*config*/) {
  g_mqtt_init_calls++;
}
void ha::mqtt_connect(const char*, const ha::MqttConfig&) {
  g_mqtt_connect_calls++;
  MqttMockState::instance().connected_val = true;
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

// --- display ----------------------------------------------------------------

void ha::display_init(const ha::DisplayConfig&, const ha::DisplayPolicy&) {}
void ha::display_update() { g_display_update_calls++; }
void ha::display_force_update() {}
void ha::display_show_message(const char*, const char*) {}
void ha::display_set_connectivity_status(bool, bool) { g_display_connectivity_calls++; }
void ha::display_sleep_for(unsigned long) {}

// --- pH module --------------------------------------------------------------
static PhReading g_ph_reading = {NAN, NAN, false, false, false};
void ph_init_sensor() { g_sensor_init_calls++; }
void ph_sensor_update() { g_sensor_update_calls++; }
PhReading ph_read() { return g_ph_reading; }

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

void storage_get_features(JsonArray features) {
  g_feature_reads++;
  if (g_have_stored_features) {
    JsonObject ph = features.add<JsonObject>();
    ph["name"] = "ph";
    ph["channel"] = CHN_PH;
    ph["type"] = "sensor";
    ph["unit"] = "pH";
    ph["uuid"] = "ph-feature";
    JsonObject online = features.add<JsonObject>();
    online["name"] = "online";
    online["channel"] = ha::CHN_ONLINE;
    online["type"] = "sensor";
    online["uuid"] = "online-feature";
  }
}
size_t storage_set_features(JsonArray /*arr*/) { return 0; }

static char   g_stored_uuid[37] = {};
static size_t g_stored_uuid_len  = 0;

size_t storage_get_uuid(char* buf) {
  g_uuid_reads++;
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

// =============================================================================
// Forward-declare the private functions defined in <main-project-arduino-file>.ino.
// They have no header — declarations here match the definitions in the .ino.
// =============================================================================

void         read_and_send_ph_value();
void publish_initial_values();
void alarms_init();
void alarms_enable();
void alarms_disable();
extern AlarmID_t alarm_ph;
extern AlarmID_t alarm_online;
void setup();
void loop();

// Expose <main-project-arduino-file>.ino globals so the fixture can reset them between tests.
extern JsonDocument doc_features;
extern JsonArray    saved_features;
extern char         saved_device_uuid[37];

// =============================================================================
// Fixture — resets all shared state before every test.
// =============================================================================

class MainInoTest : public ::testing::Test {
protected:
  void SetUp() override {
    // Clear the feature array stored in the .ino globals.
    doc_features.clear();
    saved_features = doc_features.to<JsonArray>();
    memset(saved_device_uuid, 0, sizeof(saved_device_uuid));

    g_wifi_connect_calls = 0;
    g_wifi_reconnect_calls = 0;
    g_wifi_status_calls = 0;
    g_wifi_status = WL_CONNECTED;
    g_registration_calls = 0;
    g_registration_result = 0;
    g_mqtt_init_calls = 0;
    g_mqtt_connect_calls = 0;
    g_sensor_init_calls = 0;
    g_sensor_update_calls = 0;
    g_display_update_calls = 0;
    g_display_connectivity_calls = 0;
    g_uuid_reads = 0;
    g_feature_reads = 0;
    g_have_stored_features = false;
    MqttMockState::reset();
    // Reset stubs.
    MqttNotifyCapture::reset();
    FeatureValueCapture::reset();
    g_ph_reading = {NAN, NAN, false, false, false};
    Alarm.reset();
    g_stored_uuid_len = 0;
    memset(g_stored_uuid, 0, sizeof(g_stored_uuid));
  }

  // Helper: add a feature entry to saved_features.
  void addFeature(const char* name, const char* uuid) {
    JsonObject f = saved_features.add<JsonObject>();
    f["name"] = name;
    if (strcmp(name, "online") == 0) {
      f["channel"] = ha::CHN_ONLINE;
    }
    if (strcmp(name, "ph") == 0) {
      f["channel"] = CHN_PH;
    }
    f["uuid"] = uuid;
  }
};

TEST_F(MainInoTest, RegistersPhAndOnlineWithNumericSpec) {
  JsonDocument doc = buildFeatures();
  JsonArray features = doc.as<JsonArray>();
  ASSERT_EQ(features.size(), 2u);
  EXPECT_STREQ(features[0]["name"], "ph");
  EXPECT_STREQ(features[0]["unit"], "pH");
  EXPECT_STREQ(features[0]["spec"]["format"], "float");
  EXPECT_FLOAT_EQ(features[0]["spec"]["min"], 0);
  EXPECT_FLOAT_EQ(features[0]["spec"]["max"], 14);
  EXPECT_FLOAT_EQ(features[0]["spec"]["step"], 0.01f);
  EXPECT_STREQ(features[1]["name"], "online");
}

TEST_F(MainInoTest, PublishesValidCalibratedPhAndUpdatesDisplayCache) {
  addFeature("ph", "ph-feature");
  g_ph_reading = {0.1f, 5.5f, true, true, false};
  read_and_send_ph_value();
#if ONLINE_FEATURES_ENABLED
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "ph");
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].feature_uuid, "ph-feature");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[0].value, 5.5f);
#else
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
#endif
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "ph");
}

TEST_F(MainInoTest, SkipsInvalidOrUncalibratedMeasurements) {
  addFeature("ph", "ph-feature");
  for (float value : {NAN, INFINITY}) {
    g_ph_reading.ph = value;
    read_and_send_ph_value();
  }
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  EXPECT_TRUE(FeatureValueCapture::instance().set_calls.empty());
}

TEST_F(MainInoTest, DoesNotPublishWithoutRegisteredFeatureIdentity) {
  g_ph_reading = {0.1f, 5.5f, true, true, false};
  read_and_send_ph_value();
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
}

TEST_F(MainInoTest, InitialPublicationIncludesPhAndOnline) {
  addFeature("ph", "ph-feature");
  addFeature("online", "online-feature");
  g_ph_reading = {0.1f, 5.5f, true, true, false};
  publish_initial_values();
#if ONLINE_FEATURES_ENABLED
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 2u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "ph");
  EXPECT_EQ(MqttNotifyCapture::instance().calls[1].type, "online");
#else
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "ph");
#endif
}

TEST_F(MainInoTest, SensorAlarmsStartDisabledAndCanBeReenabled) {
  alarms_init();
  EXPECT_FALSE(Alarm.isEnabled(alarm_ph));
#if ONLINE_FEATURES_ENABLED
  EXPECT_FALSE(Alarm.isEnabled(alarm_online));
#endif
  alarms_enable();
  EXPECT_TRUE(Alarm.isEnabled(alarm_ph));
#if ONLINE_FEATURES_ENABLED
  EXPECT_TRUE(Alarm.isEnabled(alarm_online));
#endif
  alarms_disable();
  EXPECT_FALSE(Alarm.isEnabled(alarm_ph));
#if ONLINE_FEATURES_ENABLED
  EXPECT_FALSE(Alarm.isEnabled(alarm_online));
#endif
}

TEST_F(MainInoTest, SetupUsesTheSelectedConnectivityMode) {
  strcpy(g_stored_uuid, "12345678-1234-1234-1234-123456789012");
  g_stored_uuid_len = 37;
  g_have_stored_features = true;
  setup();
  EXPECT_EQ(g_sensor_init_calls, 1);
  EXPECT_EQ(FeatureValueCapture::instance().init_count, 1);
  ASSERT_EQ(saved_features.size(), 2u);
#if ONLINE_FEATURES_ENABLED
  EXPECT_EQ(g_wifi_connect_calls, 1);
  EXPECT_EQ(g_registration_calls, 1);
  EXPECT_EQ(g_mqtt_init_calls, 1);
  EXPECT_EQ(g_uuid_reads, 1);
  EXPECT_EQ(g_feature_reads, 1);
  EXPECT_FALSE(Alarm.isEnabled(alarm_ph));
#else
  EXPECT_EQ(g_wifi_connect_calls, 0);
  EXPECT_EQ(g_registration_calls, 0);
  EXPECT_EQ(g_mqtt_init_calls, 0);
  EXPECT_EQ(g_uuid_reads, 0);
  EXPECT_EQ(g_feature_reads, 0);
  EXPECT_STREQ(saved_device_uuid, "");
  EXPECT_STREQ(saved_features[0]["name"], "ph");
  EXPECT_TRUE(Alarm.isEnabled(alarm_ph));
#endif
#if ONLINE_FEATURES_ENABLED
  EXPECT_FALSE(Alarm.isEnabled(alarm_online));
#endif
}

#if ONLINE_FEATURES_ENABLED
TEST_F(MainInoTest, ReconnectRestoresPublishingAndEnablesBothAlarms) {
  strcpy(saved_device_uuid, "12345678-1234-1234-1234-123456789012");
  addFeature("ph", "ph-feature");
  addFeature("online", "online-feature");
  g_ph_reading.ph = 6.5f;
  alarms_init();
  g_wifi_status = 0;
  loop();
  EXPECT_EQ(g_wifi_reconnect_calls, 1);
  EXPECT_EQ(g_mqtt_connect_calls, 1);
  EXPECT_EQ(MqttMockState::instance().loop_count, 1);
  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 2u);
  EXPECT_TRUE(Alarm.isEnabled(alarm_ph));
  EXPECT_TRUE(Alarm.isEnabled(alarm_online));
  EXPECT_EQ(g_sensor_update_calls, 1);
  EXPECT_EQ(Alarm.delay_calls, 1);
  EXPECT_EQ(Alarm.last_delay_ms, 100u);
}

TEST_F(MainInoTest, MqttPollingFailureForcesReconnectOnTheNextLoop) {
  strcpy(saved_device_uuid, "12345678-1234-1234-1234-123456789012");
  MqttMockState::instance().connected_val = true;
  MqttMockState::instance().loop_result = false;
  loop();
  EXPECT_EQ(MqttMockState::instance().loop_count, 1);
  EXPECT_EQ(MqttMockState::instance().disconnect_count, 1);
  EXPECT_FALSE(mqtt_client.connected());
  EXPECT_EQ(Alarm.delay_calls, 1);
}
#else
TEST_F(MainInoTest, LocalModeRunsWithoutRegistrationOrConnectivity) {
  setup();
  g_wifi_status = 0;
  MqttMockState::instance().loop_result = false;
  g_ph_reading.ph = 6.5f;
  int previous_display_updates = g_display_update_calls;
  loop();
  read_and_send_ph_value();
  EXPECT_EQ(g_sensor_update_calls, 1);
  EXPECT_GT(g_display_update_calls, previous_display_updates);
  EXPECT_EQ(g_display_connectivity_calls, 0);
  EXPECT_EQ(g_wifi_connect_calls, 0);
  EXPECT_EQ(g_wifi_reconnect_calls, 0);
  EXPECT_EQ(g_wifi_status_calls, 0);
  EXPECT_EQ(g_registration_calls, 0);
  EXPECT_EQ(g_mqtt_init_calls, 0);
  EXPECT_EQ(g_mqtt_connect_calls, 0);
  EXPECT_EQ(MqttMockState::instance().loop_count, 0);
  EXPECT_EQ(MqttMockState::instance().disconnect_count, 0);
  EXPECT_EQ(g_uuid_reads, 0);
  EXPECT_EQ(g_feature_reads, 0);
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "ph");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 6.5f);
  EXPECT_EQ(Alarm.delay_calls, 1);
  EXPECT_EQ(Alarm.last_delay_ms, 100u);
  EXPECT_TRUE(Alarm.isEnabled(alarm_ph));
#if ONLINE_FEATURES_ENABLED
  EXPECT_FALSE(Alarm.isEnabled(alarm_online));
#endif
}
#endif

// The sketch host tests stub the ESP32 network-report worker.
void ha::schedule_network_report(const char*, const ha::RegistrationConfig&) {}
