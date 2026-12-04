#include "certificate.h"

#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <mbedtls/ecp.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>

#include "store.h"

namespace admin {

static const char *const TAG = "admin.certificate";

static int random_bytes(void *, unsigned char *out, size_t len) {
  esp_fill_random(out, len);
  return 0;
}

// A P-256 key and a certificate it signs itself. The device has no clock, so the dates are fixed and wide.
static int make(const std::string &name, unsigned char *cert_pem, size_t cert_room, unsigned char *key_pem,
                size_t key_room) {
  const std::string subject = "CN=" + name;
  mbedtls_pk_context key;
  mbedtls_x509write_cert crt;
  mbedtls_pk_init(&key);
  mbedtls_x509write_crt_init(&crt);
  unsigned char serial[8];
  esp_fill_random(serial, sizeof(serial));
  serial[0] &= 0x7f;  // a serial number is positive
  int err = mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
  if (err == 0)
    err = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), random_bytes, nullptr);
  if (err == 0) {
    mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &key);
    err = mbedtls_x509write_crt_set_subject_name(&crt, subject.c_str());
  }
  if (err == 0)
    err = mbedtls_x509write_crt_set_issuer_name(&crt, subject.c_str());
  if (err == 0)
    err = mbedtls_x509write_crt_set_serial_raw(&crt, serial, sizeof(serial));
  if (err == 0)
    err = mbedtls_x509write_crt_set_validity(&crt, "20260101000000", "20460101000000");
  if (err == 0)
    err = mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1);
  if (err == 0)
    err = mbedtls_x509write_crt_pem(&crt, cert_pem, cert_room, random_bytes, nullptr);
  if (err == 0)
    err = mbedtls_pk_write_key_pem(&key, key_pem, key_room);
  mbedtls_x509write_crt_free(&crt);
  mbedtls_pk_free(&key);
  return err;
}

bool device_certificate(const std::string &name, Certificate &out) {
  if (store_read("cert", out.certificate) && store_read("cert_key", out.key))
    return true;
  const int64_t started = esp_timer_get_time();
  unsigned char cert_pem[2048];
  unsigned char key_pem[1024];
  const int err = make(name, cert_pem, sizeof(cert_pem), key_pem, sizeof(key_pem));
  if (err != 0) {
    ESP_LOGE(TAG, "Could not make a certificate: -0x%04x", -err);
    return false;
  }
  out.certificate = reinterpret_cast<char *>(cert_pem);
  out.key = reinterpret_cast<char *>(key_pem);
  ESP_LOGI(TAG, "Certificate made in %d ms", static_cast<int>((esp_timer_get_time() - started) / 1000));
  // unstored it still serves, until the next restart
  store_write("cert_key", out.key);
  store_write("cert", out.certificate);
  return true;
}

}  // namespace admin
