#include "password.h"

#include <cstdint>

#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>

namespace admin {

static const char *const TAG = "admin.password";
static constexpr size_t SALT_BYTES = 16;
static constexpr size_t HASH_BYTES = 32;
static constexpr unsigned ROUNDS = 10000;  // PBKDF2-HMAC-SHA256

static bool derive(const std::string &password, const uint8_t *salt, uint8_t *hash) {
  const int64_t started = esp_timer_get_time();
  const int err = mbedtls_pkcs5_pbkdf2_hmac_ext(
      MBEDTLS_MD_SHA256, reinterpret_cast<const unsigned char *>(password.data()), password.size(), salt, SALT_BYTES,
      ROUNDS, HASH_BYTES, hash);
  ESP_LOGD(TAG, "Hashed in %d ms", static_cast<int>((esp_timer_get_time() - started) / 1000));
  return err == 0;
}

std::string password_record(const std::string &password) {
  uint8_t record[SALT_BYTES + HASH_BYTES];
  esp_fill_random(record, SALT_BYTES);
  if (!derive(password, record, record + SALT_BYTES))
    return "";
  return std::string(reinterpret_cast<char *>(record), sizeof(record));
}

bool password_matches(const std::string &record, const std::string &password) {
  uint8_t hash[HASH_BYTES];
  if (record.size() != SALT_BYTES + HASH_BYTES ||
      !derive(password, reinterpret_cast<const uint8_t *>(record.data()), hash))
    return false;
  uint8_t difference = 0;  // the same time wherever they differ
  for (size_t at = 0; at < HASH_BYTES; at++)
    difference |= hash[at] ^ static_cast<uint8_t>(record[SALT_BYTES + at]);
  return difference == 0;
}

}  // namespace admin
