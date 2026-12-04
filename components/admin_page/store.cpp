#include "store.h"

#include <esp_log.h>
#include <nvs.h>

namespace admin {

static const char *const TAG = "admin.store";
static const char *const SPACE = "voice_admin";

bool store_read(const char *key, std::string &out) {
  nvs_handle_t nvs;
  if (nvs_open(SPACE, NVS_READONLY, &nvs) != ESP_OK)
    return false;
  size_t len = 0;
  esp_err_t err = nvs_get_blob(nvs, key, nullptr, &len);
  if (err == ESP_OK) {
    out.resize(len);
    err = nvs_get_blob(nvs, key, &out[0], &len);
  }
  nvs_close(nvs);
  return err == ESP_OK;
}

bool store_write(const char *key, const std::string &bytes) {
  nvs_handle_t nvs;
  esp_err_t err = nvs_open(SPACE, NVS_READWRITE, &nvs);
  if (err == ESP_OK) {
    err = nvs_set_blob(nvs, key, bytes.data(), bytes.size());
    if (err == ESP_OK)
      err = nvs_commit(nvs);
    nvs_close(nvs);
  }
  if (err != ESP_OK)
    ESP_LOGE(TAG, "Could not store %s: %s", key, esp_err_to_name(err));
  return err == ESP_OK;
}

}  // namespace admin
