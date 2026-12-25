#include <gtest/gtest.h>
#include <cstring>

// Mock headers must precede production source includes so that all
// #include <Arduino.h>, <WiFi.h>, etc. resolve to our stubs.
#include "Preferences.h"
#include "WiFi.h"
#include "WiFiClientSecure.h"
#include "HTTPClient.h"

#include <ArduinoJson.h>
#include <HomeAnthillCore.h>
#include "config.h"
#include "secrets.h"
#include <HomeAnthillConfig.h>

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static constexpr const char* kMac  = "aa:bb:cc:dd:ee:ff";
static constexpr const char* kUuid = "test-uuid-0000-0000-000000000000";

// A well-formed 200 OK response that matches kMac, MANUFACTURER, and MODEL as
// defined in secrets.h — built dynamically so the test works with any secrets.h.
static std::string valid_response() {
  return std::string(
    R"({"uuid":"test-uuid-0000-0000-000000000000","mac":"AA:BB:CC:DD:EE:FF","manufacturer":")")
    + MANUFACTURER
    + R"(","model":")"
    + MODEL
    + R"(","features":[{"uuid":"feat-uuid-0000-0000-000000000001","type":"temperature","name":"Temperature","enable":true,"order":1,"unit":"C"}]})";
}

// ---------------------------------------------------------------------------
// Fixture
// ---------------------------------------------------------------------------

class RegistrationTest : public ::testing::Test {
protected:
  WiFiClient   wifi_client;
  JsonDocument features_doc;

  void SetUp() override {
    Preferences::reset();
    HttpMockConfig::reset();
    features_doc.to<JsonArray>();
  }
};

// ===========================================================================
// HTTP 409 Conflict rejects registration
// ===========================================================================

TEST_F(RegistrationTest, ConflictReturnsErrorWithoutStorageWrite) {
  HttpMockConfig::instance().response_code = HTTP_CODE_CONFLICT;
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 1);

  char buf[37] = {};
  EXPECT_EQ(storage_get_uuid(buf), 0u);  // nothing written to storage
}

TEST_F(RegistrationTest, RepeatEnrollmentKeepsSavedIdentity) {
  const char* uuid = "12345678-1234-4234-8234-123456789abc";
  ASSERT_EQ(storage_set_uuid(uuid), 36u);
  JsonDocument saved_features;
  JsonArray entries = saved_features.to<JsonArray>();
  entries.add<JsonObject>()["uuid"] = "12345678-1234-4234-8234-123456789def";
  ASSERT_GT(storage_set_features(entries), 0u);
  auto& http = HttpMockConfig::instance();
  http.response_code = HTTP_CODE_CONFLICT;

  http.response_body = R"({"error":"profile device limit of 100 reached"})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, false), 1);
  http.response_body = R"({"message":"Already registered"})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, false), 0);

  char saved_uuid[37] = {};
  EXPECT_GT(storage_get_uuid(saved_uuid), 0u);
  EXPECT_STREQ(saved_uuid, uuid);
  JsonDocument restored_features;
  JsonArray restored = restored_features.to<JsonArray>();
  storage_get_features(restored);
  ASSERT_EQ(restored.size(), 1u);
  EXPECT_STREQ(restored[0]["uuid"].as<const char*>(), "12345678-1234-4234-8234-123456789def");
}

TEST_F(RegistrationTest, RepeatEnrollmentRequiresSavedIdentity) {
  auto& http = HttpMockConfig::instance();
  http.response_code = HTTP_CODE_CONFLICT;
  http.response_body = R"({"message":"Already registered"})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, false), 1);
}

TEST_F(RegistrationTest, SendsDisplayNamesInLargeRegistrationPayload) {
  HttpMockConfig::instance().response_code = HTTP_CODE_CONFLICT;
  JsonArray features = features_doc.as<JsonArray>();
  for (int order = 1; order <= 16; ++order) {
    JsonObject feature = features.add<JsonObject>();
    feature["type"] = "sensor";
    feature["name"] = "temperature";
    feature["displayName"] = "RoomTemperature";
    feature["enable"] = true;
    feature["order"] = order;
    feature["unit"] = "C";
    JsonObject spec = feature["spec"].to<JsonObject>();
    spec["format"] = "float";
    spec["min"] = -40;
    spec["max"] = 125;
    spec["step"] = 0.01;
  }

  ASSERT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, false), 1);
  const auto& payload = HttpMockConfig::instance().last_payload;
  EXPECT_GT(payload.size(), 2048u);
  JsonDocument request;
  ASSERT_FALSE(deserializeJson(request, payload));
  ASSERT_EQ(request["features"].size(), 16u);
  EXPECT_STREQ(request["features"][15]["name"].as<const char*>(), "temperature");
  EXPECT_STREQ(request["features"][15]["displayName"].as<const char*>(), "RoomTemperature");
}

// ===========================================================================
// HTTP 200 OK — first registration
// ===========================================================================

TEST_F(RegistrationTest, OkResponseRegistersAndStoresData) {
  HttpMockConfig::instance().response_code = HTTP_CODE_OK;
  HttpMockConfig::instance().response_body = valid_response();

  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 0);

  // UUID saved to storage
  char buf[37] = {};
  storage_get_uuid(buf);
  EXPECT_STREQ(buf, kUuid);

  // Features saved to storage
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  storage_get_features(arr);
  ASSERT_EQ(arr.size(), 1u);
  EXPECT_STREQ(arr[0]["type"].as<const char*>(), "temperature");

  // URL and payload are well-formed
  EXPECT_NE(HttpMockConfig::instance().last_url.find(SERVER_DOMAIN), std::string::npos);
  EXPECT_NE(HttpMockConfig::instance().last_payload.find(kMac), std::string::npos);
}

// ===========================================================================
// HTTP error status → return 1
// ===========================================================================

TEST_F(RegistrationTest, ReturnsOneOnBadHttpStatus) {
  HttpMockConfig::instance().response_code = 500;
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 1);

  HttpMockConfig::instance().response_code = 401;
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 1);
}

// ===========================================================================
// HTTP 200 OK but malformed / incomplete JSON → return 3
// ===========================================================================

TEST_F(RegistrationTest, ReturnsThreeOnMalformedJson) {
  HttpMockConfig::instance().response_code = HTTP_CODE_OK;
  HttpMockConfig::instance().response_body = "not-json{{{";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 3);
}

TEST_F(RegistrationTest, ReturnsThreeWhenRequiredFieldsMissingFromResponse) {
  HttpMockConfig::instance().response_code = HTTP_CODE_OK;

  // uuid absent
  HttpMockConfig::instance().response_body =
    R"({"mac":"aa:bb:cc:dd:ee:ff","manufacturer":"ks89","model":"lux-temp-hum","features":[]})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 3);

  // mac absent
  HttpMockConfig::reset();
  HttpMockConfig::instance().response_code = HTTP_CODE_OK;
  HttpMockConfig::instance().response_body =
    R"({"uuid":"test-uuid-0000-0000-000000000000","manufacturer":"ks89","model":"lux-temp-hum","features":[]})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 3);
}

// ===========================================================================
// HTTP 200 OK but response/request mismatch → return 4
// ===========================================================================

TEST_F(RegistrationTest, ReturnsFourOnResponseMismatch) {
  HttpMockConfig::instance().response_code = HTTP_CODE_OK;

  // mac mismatch
  HttpMockConfig::instance().response_body =
    R"({"uuid":"test-uuid-0000-0000-000000000000","mac":"ff:ff:ff:ff:ff:ff","manufacturer":"ks89","model":"lux-temp-hum","features":[]})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 4);

  // manufacturer mismatch
  HttpMockConfig::instance().response_body =
    R"({"uuid":"test-uuid-0000-0000-000000000000","mac":"aa:bb:cc:dd:ee:ff","manufacturer":"wrong","model":"lux-temp-hum","features":[]})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 4);

  // model mismatch
  HttpMockConfig::instance().response_body =
    R"({"uuid":"test-uuid-0000-0000-000000000000","mac":"aa:bb:cc:dd:ee:ff","manufacturer":"ks89","model":"wrong-model","features":[]})";
  EXPECT_EQ(ha::register_server(wifi_client, kMac, features_doc, registration_config, true), 4);
}
