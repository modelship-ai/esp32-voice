#pragma once

// The device's own HTTPS certificate: self-signed, made once and kept, so a browser that accepted it keeps doing so.

#include <string>

namespace admin {

struct Certificate {
  std::string certificate;  // PEM
  std::string key;          // PEM; a secret
};

// The stored certificate, made now if there is none, with name as its subject. False when that fails.
bool device_certificate(const std::string &name, Certificate &out);

}  // namespace admin
