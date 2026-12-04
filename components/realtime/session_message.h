#pragma once

// What a connection is opened with, made from the settings. Plain C++, so it can be tested on a computer.

#include <cstdint>
#include <string>

#include "settings.h"

namespace realtime {

// Everything a connection needs.
struct Target {
  std::string url;
  std::string headers;  // of the opening request; holds the API key
  std::string session_update;
};

Target make_target(const Settings &settings, uint32_t rate);
// The WebSocket address: the settings' server and model.
std::string connect_url(const Settings &settings);
// The opening request's headers: the API key, if there is one.
std::string request_headers(const Settings &settings);
// The session.update event: PCM16 at rate both ways, and what the settings choose.
std::string session_update(const Settings &settings, uint32_t rate);

}  // namespace realtime
