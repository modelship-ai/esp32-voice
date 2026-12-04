#pragma once

// The device's two web servers: HTTPS for the settings page on the home network, and port 80, which is the
// hotspot's page there and elsewhere only sends browsers to HTTPS. Plain ESP-IDF: they turn HTTP requests into a
// Handler's Request and its Response back.

#include "certificate.h"
#include "http.h"

namespace admin {

// home answers over HTTPS, hotspot over plain HTTP to requests that came in on hotspot_address. The handlers and
// certificate must outlive the servers. False when HTTPS can't start.
bool start_web_servers(Handler &home, Handler &hotspot, const char *hotspot_address, const Certificate &certificate);

}  // namespace admin
