#include "anthill/signing.h"
#include <cstring>

#if defined(ARDUINO_ARCH_ESP32)
#include <esp_idf_version.h>
#include <esp_random.h>
#if ESP_IDF_VERSION_MAJOR >= 6
#include <psa/crypto.h>
#else
#include <mbedtls/md.h>
#endif
#elif !defined(HOME_ANTHILL_HOST_TEST)
#error "MQTT signing requires ESP32 mbedTLS support"
#endif

namespace ha {

static void bytes_to_hex(const uint8_t* bytes, size_t len, char* out) {
  static const char* hex = "0123456789abcdef";
  for (size_t i = 0; i < len; i++) {
    out[i * 2] = hex[bytes[i] >> 4];
    out[i * 2 + 1] = hex[bytes[i] & 0x0f];
  }
  out[len * 2] = '\0';
}

bool random_hex(char* out, size_t byte_len) {
  uint8_t bytes[32];
  if (byte_len > sizeof(bytes)) {
    out[0] = '\0';
    return false;
  }
#if defined(ARDUINO_ARCH_ESP32)
  esp_fill_random(bytes, byte_len);
#elif defined(HOME_ANTHILL_HOST_TEST)
  // Deterministic host-test nonce only. Production builds never use this branch.
  for (size_t i = 0; i < byte_len; i++) {
    bytes[i] = static_cast<uint8_t>(i);
  }
#else
#error "MQTT nonce generation requires ESP32 entropy"
#endif
  bytes_to_hex(bytes, byte_len, out);
  return true;
}

bool hmac_sha256_hex(const char* key, const char* message, char* out) {
#if defined(ARDUINO_ARCH_ESP32)
  uint8_t digest[32];
  const auto* key_bytes = reinterpret_cast<const unsigned char*>(key);
  const auto* message_bytes = reinterpret_cast<const unsigned char*>(message);
#if ESP_IDF_VERSION_MAJOR >= 6
  // ESP-IDF 6 moved HMAC from the Mbed TLS message-digest API to PSA Crypto.
  constexpr psa_algorithm_t algorithm = PSA_ALG_HMAC(PSA_ALG_SHA_256);
  psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&attributes, PSA_KEY_TYPE_HMAC);
  psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_MESSAGE);
  psa_set_key_algorithm(&attributes, algorithm);

  // HMAC zero-pads the key, so one zero byte is equivalent to an empty key.
  const size_t key_length = key[0] == '\0' ? 1 : strlen(key);
  mbedtls_svc_key_id_t key_id;
  if (psa_crypto_init() != PSA_SUCCESS ||
      psa_import_key(&attributes, key_bytes, key_length, &key_id) != PSA_SUCCESS) {
    out[0] = '\0';
    return false;
  }

  size_t digest_length = 0;
  const psa_status_t status = psa_mac_compute(key_id, algorithm, message_bytes, strlen(message),
                                              digest, sizeof(digest), &digest_length);
  const psa_status_t destroy_status = psa_destroy_key(key_id);
  if (status != PSA_SUCCESS || destroy_status != PSA_SUCCESS || digest_length != sizeof(digest)) {
    out[0] = '\0';
    return false;
  }
#else
  const mbedtls_md_info_t* md_info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (md_info == nullptr ||
      mbedtls_md_hmac(md_info, key_bytes, strlen(key), message_bytes, strlen(message), digest) != 0) {
    out[0] = '\0';
    return false;
  }
#endif
  bytes_to_hex(digest, sizeof(digest), out);
  return true;
#elif defined(HOME_ANTHILL_HOST_TEST)
  // Deterministic host-test signature only. Production builds never use this branch.
  strncpy(out, "aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899", 65);
  return true;
#else
#error "MQTT payload signing requires ESP32 mbedTLS support"
#endif
}

}
