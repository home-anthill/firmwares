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

// Headers from the firmware (needed for function signatures only).
#include <HomeAnthillCore.h>
#include "temp_hum_sensor.h"
#include "light_sensor.h"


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

void ha::mqtt_init(Client& /*c*/, std::function<void(char*, uint8_t*, unsigned int)> /*cb*/, const ha::MqttConfig& /*config*/) {}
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

// --- temp_hum_sensor (controllable return values) --------------------------------

static float g_sht45_temp = NAN;
static float g_sht45_hum  = NAN;
void  sht45_init_sensor()     {}
Sht45Reading sht45_read() {
  return {g_sht45_temp, g_sht45_hum};
}

// --- light_sensor (controllable return value) --------------------------------

static long g_light_lux = 0;
void light_init_sensor() {}
long light_get_value()   { return g_light_lux; }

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

// =============================================================================
// Forward-declare the private functions defined in <main-project-arduino-file>.ino.
// They have no header — declarations here match the definitions in the .ino.
// =============================================================================

bool         get_feature_uuid_by_name(char* featureUuid, size_t max_len, const char* name);
JsonDocument buildFeatures();
void         read_and_send_sht45_value();
void         read_and_send_light_value();
void         send_online_status();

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

    // Reset stubs.
    MqttNotifyCapture::reset();
    FeatureValueCapture::reset();
    g_sht45_temp       = NAN;
    g_sht45_hum        = NAN;
    g_light_lux      = 0;
    g_stored_uuid_len = 0;
    memset(g_stored_uuid, 0, sizeof(g_stored_uuid));
  }

  // Helper: add a feature entry to saved_features.
  void addFeature(const char* name, const char* uuid) {
    JsonObject f = saved_features.add<JsonObject>();
    f["name"] = name;
    if (strcmp(name, "light") == 0) {
      f["channel"] = "tsl2591Light";
    }
    if (strcmp(name, "humidity") == 0) {
      f["channel"] = "sht45Humidity";
    }
    if (strcmp(name, "temperature") == 0) {
      f["channel"] = "sht45Temperature";
    }
    f["uuid"] = uuid;
  }
};

// =============================================================================
// get_feature_uuid_by_name
// =============================================================================

TEST_F(MainInoTest, ResolvesRepeatedTemperatureFeaturesByChannel) {
  JsonDocument doc;
  ASSERT_FALSE(deserializeJson(doc, R"([
    {"name":"temperature","channel":"otherTemperature","uuid":"other-uuid"},
    {"name":"temperature","channel":"sht45Temperature","uuid":"ambient-uuid"}
  ])"));
  JsonArray features = doc.as<JsonArray>();
  char uuid[37];
  ASSERT_TRUE(ha::get_feature_uuid_by_channel(features, "temperature", "sht45Temperature", uuid, sizeof(uuid)));
  EXPECT_STREQ(uuid, "ambient-uuid");
  EXPECT_FALSE(ha::get_feature_uuid_by_channel(features, "temperature", "missing", uuid, sizeof(uuid)));

  features[0]["channel"] = "sht45Temperature";
  EXPECT_FALSE(ha::get_feature_uuid_by_channel(features, "temperature", "sht45Temperature", uuid, sizeof(uuid)));
  features[0].as<JsonObject>().remove("channel");
  features[1].as<JsonObject>().remove("channel");
  EXPECT_FALSE(ha::get_feature_uuid_by_channel(features, "temperature", "sht45Temperature", uuid, sizeof(uuid)));
  features.remove(0);
  EXPECT_FALSE(ha::get_feature_uuid_by_channel(features, "temperature", "sht45Temperature", uuid, sizeof(uuid)));
  EXPECT_STREQ(uuid, "");
}

TEST_F(MainInoTest, GetFeatureUuidByNameFindsMatchingFeature) {
  addFeature("temperature", "temp-uuid-0000-0000-000000000001");
  addFeature("humidity",    "hum-uuid-0000-0000-000000000002");

  char buf[37] = {};
  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "temperature"));
  EXPECT_STREQ(buf, "temp-uuid-0000-0000-000000000001");

  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "humidity"));
  EXPECT_STREQ(buf, "hum-uuid-0000-0000-000000000002");
}

TEST_F(MainInoTest, GetFeatureUuidByNameReturnsFalseWhenNotFound) {
  addFeature("temperature", "temp-uuid-0000-0000-000000000001");

  char buf[37] = {};
  bool found = get_feature_uuid_by_name(buf, sizeof(buf), "light");
  EXPECT_FALSE(found);
  EXPECT_STREQ(buf, "");
}

TEST_F(MainInoTest, GetFeatureUuidByNameReturnsFalseOnEmptyFeatures) {
  char buf[37] = {};
  EXPECT_FALSE(get_feature_uuid_by_name(buf, sizeof(buf), "temperature"));
  EXPECT_STREQ(buf, "");
}

TEST_F(MainInoTest, GetFeatureUuidByNameSkipsEntriesWithNullFields) {
  // Entry missing uuid — should be skipped.
  JsonObject bad = saved_features.add<JsonObject>();
  bad["name"] = "temperature";
  // no "uuid" field → getFeatureUuidByName treats it as null

  addFeature("humidity", "hum-uuid-0000-0000-000000000002");

  char buf[37] = {};
  // temperature has no uuid → skipped → not found
  EXPECT_FALSE(get_feature_uuid_by_name(buf, sizeof(buf), "temperature"));
  // humidity is fine
  EXPECT_TRUE(get_feature_uuid_by_name(buf, sizeof(buf), "humidity"));
}

TEST_F(MainInoTest, GetFeatureUuidByNameTruncatesUuidToBufferSize) {
  addFeature("temperature", "temp-uuid-0000-0000-000000000001");

  char buf[5] = {};
  get_feature_uuid_by_name(buf, sizeof(buf), "temperature");
  // Buffer of 5: 4 chars + null terminator.
  EXPECT_EQ(buf[sizeof(buf) - 1], '\0');
  EXPECT_EQ(strnlen(buf, sizeof(buf)), 4u);
}

// =============================================================================
// buildFeatures
// =============================================================================

TEST_F(MainInoTest, BuildFeaturesReturnsFourFeatures) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  ASSERT_EQ(arr.size(), 4u);
  EXPECT_STREQ(arr[0]["name"].as<const char*>(), "temperature");
  EXPECT_STREQ(arr[1]["name"].as<const char*>(), "humidity");
  EXPECT_STREQ(arr[2]["name"].as<const char*>(), "light");
  EXPECT_STREQ(arr[3]["name"].as<const char*>(), "online");
}

TEST_F(MainInoTest, BuildFeaturesHasCorrectFieldsPerEntry) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  // temperature
  EXPECT_STREQ(arr[0]["type"].as<const char*>(), "sensor");
  EXPECT_STREQ(arr[0]["unit"].as<const char*>(), "°C");
  EXPECT_TRUE(arr[0]["enable"].as<bool>());
  EXPECT_EQ(arr[0]["order"].as<int>(), 1);

  // humidity
  EXPECT_STREQ(arr[1]["type"].as<const char*>(), "sensor");
  EXPECT_STREQ(arr[1]["unit"].as<const char*>(), "%");
  EXPECT_TRUE(arr[1]["enable"].as<bool>());
  EXPECT_EQ(arr[1]["order"].as<int>(), 2);

  // light
  EXPECT_STREQ(arr[2]["type"].as<const char*>(), "sensor");
  EXPECT_STREQ(arr[2]["unit"].as<const char*>(), "lux");
  EXPECT_TRUE(arr[2]["enable"].as<bool>());
  EXPECT_EQ(arr[2]["order"].as<int>(), 3);

  // online
  EXPECT_STREQ(arr[3]["type"].as<const char*>(), "sensor");
  EXPECT_STREQ(arr[3]["unit"].as<const char*>(), "-");
  EXPECT_TRUE(arr[3]["enable"].as<bool>());
  EXPECT_EQ(arr[3]["order"].as<int>(), 4);
}

TEST_F(MainInoTest, BuildFeaturesIncludesAdmissionSpecs) {
  JsonDocument result = buildFeatures();
  JsonArray    arr    = result.as<JsonArray>();

  JsonObject temperatureSpec = arr[0]["spec"].as<JsonObject>();
  ASSERT_FALSE(temperatureSpec.isNull());
  EXPECT_STREQ(temperatureSpec["format"].as<const char*>(), "float");
  EXPECT_FLOAT_EQ(temperatureSpec["min"].as<float>(), -40.0f);
  EXPECT_FLOAT_EQ(temperatureSpec["max"].as<float>(), 125.0f);
  EXPECT_FLOAT_EQ(temperatureSpec["step"].as<float>(), 0.01f);
  EXPECT_TRUE(temperatureSpec["list"].isNull());

  JsonObject humiditySpec = arr[1]["spec"].as<JsonObject>();
  ASSERT_FALSE(humiditySpec.isNull());
  EXPECT_STREQ(humiditySpec["format"].as<const char*>(), "float");
  EXPECT_FLOAT_EQ(humiditySpec["min"].as<float>(), 0.0f);
  EXPECT_FLOAT_EQ(humiditySpec["max"].as<float>(), 100.0f);
  EXPECT_FLOAT_EQ(humiditySpec["step"].as<float>(), 0.01f);
  EXPECT_TRUE(humiditySpec["list"].isNull());

  JsonObject lightSpec = arr[2]["spec"].as<JsonObject>();
  ASSERT_FALSE(lightSpec.isNull());
  EXPECT_STREQ(lightSpec["format"].as<const char*>(), "int");
  EXPECT_FLOAT_EQ(lightSpec["min"].as<float>(), 0.0f);
  EXPECT_FLOAT_EQ(lightSpec["max"].as<float>(), 88000.0f);
  EXPECT_FLOAT_EQ(lightSpec["step"].as<float>(), 1.0f);
  EXPECT_TRUE(lightSpec["list"].isNull());

  JsonObject onlineSpec = arr[3]["spec"].as<JsonObject>();
  ASSERT_FALSE(onlineSpec.isNull());
  EXPECT_STREQ(onlineSpec["format"].as<const char*>(), "bool");
  EXPECT_TRUE(onlineSpec["min"].isNull());
  EXPECT_TRUE(onlineSpec["max"].isNull());
  EXPECT_TRUE(onlineSpec["step"].isNull());
  EXPECT_TRUE(onlineSpec["list"].isNull());
}

// =============================================================================
// send_online_status
// =============================================================================

TEST_F(MainInoTest, SendOnlineStatusPublishesWhenFeatureFound) {
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("online", "online-uuid-0000-0000-000000000004");

  send_online_status();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "online");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[0].value, 1.0f);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].device_uuid, "device-uuid-test-0000-000000000000");
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].feature_uuid, "online-uuid-0000-0000-000000000004");
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "online");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 1.0f);
}

TEST_F(MainInoTest, SendOnlineStatusSkipsPublishWhenFeatureNotFound) {
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);

  send_online_status();

  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 0u);
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "online");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 1.0f);
}

// =============================================================================
// read_and_send_sht45_value
// =============================================================================

TEST_F(MainInoTest, ReadSht45PublishesBothReadingsWhenValid) {
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("temperature", "temp-uuid-0000-0000-000000000001");
  addFeature("humidity",    "hum-uuid-0000-0000-000000000002");
  g_sht45_temp = 23.5f;
  g_sht45_hum  = 60.0f;

  read_and_send_sht45_value();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 2u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "temperature");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[0].value, 23.5f);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[1].type, "humidity");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[1].value, 60.0f);
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 2u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "temperature");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 23.5f);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[1].name, "humidity");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[1].value, 60.0f);
}

TEST_F(MainInoTest, ReadSht45SkipsTemperatureWhenNan) {
  addFeature("temperature", "temp-uuid-0000-0000-000000000001");
  addFeature("humidity",    "hum-uuid-0000-0000-000000000002");
  g_sht45_temp = NAN;   // invalid reading
  g_sht45_hum  = 60.0f;

  read_and_send_sht45_value();

  // Only the humidity publish should occur.
  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "humidity");
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "humidity");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 60.0f);
}

TEST_F(MainInoTest, ReadSht45SkipsHumidityWhenNan) {
  addFeature("temperature", "temp-uuid-0000-0000-000000000001");
  addFeature("humidity",    "hum-uuid-0000-0000-000000000002");
  g_sht45_temp = 23.5f;
  g_sht45_hum  = NAN;   // invalid reading

  read_and_send_sht45_value();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "temperature");
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "temperature");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 23.5f);
}

TEST_F(MainInoTest, ReadSht45SkipsPublishWhenFeatureNotFound) {
  // No features registered → UUID lookup fails → nothing published.
  g_sht45_temp = 23.5f;
  g_sht45_hum  = 60.0f;

  read_and_send_sht45_value();

  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 0u);
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 2u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "temperature");
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[1].name, "humidity");
}

// =============================================================================
// read_and_send_light_value
// =============================================================================

TEST_F(MainInoTest, ReadLightPublishesValueWhenFeatureFound) {
  strncpy(saved_device_uuid, "device-uuid-test-0000-000000000000", 36);
  addFeature("light", "light-uuid-0000-0000-000000000003");
  g_light_lux = 1500;

  read_and_send_light_value();

  ASSERT_EQ(MqttNotifyCapture::instance().calls.size(), 1u);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].type, "light");
  EXPECT_FLOAT_EQ(MqttNotifyCapture::instance().calls[0].value, 1500.0f);
  EXPECT_EQ(MqttNotifyCapture::instance().calls[0].feature_uuid, "light-uuid-0000-0000-000000000003");
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "light");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 1500.0f);
}

TEST_F(MainInoTest, ReadLightSkipsPublishWhenFeatureNotFound) {
  // No features registered → UUID lookup fails → nothing published.
  g_light_lux = 1500;

  read_and_send_light_value();

  EXPECT_EQ(MqttNotifyCapture::instance().calls.size(), 0u);
  ASSERT_EQ(FeatureValueCapture::instance().set_calls.size(), 1u);
  EXPECT_EQ(FeatureValueCapture::instance().set_calls[0].name, "light");
  EXPECT_FLOAT_EQ(FeatureValueCapture::instance().set_calls[0].value, 1500.0f);
}

TEST_F(MainInoTest, FailedSht45PairDoesNotPublishOrCacheAnyValues) {
  addFeature("temperature", "temp-uuid-0000-0000-000000000001");
  addFeature("humidity", "hum-uuid-0000-0000-000000000002");
  g_sht45_temp = NAN;
  g_sht45_hum = NAN;
  read_and_send_sht45_value();
  EXPECT_TRUE(MqttNotifyCapture::instance().calls.empty());
  EXPECT_TRUE(FeatureValueCapture::instance().set_calls.empty());
}
