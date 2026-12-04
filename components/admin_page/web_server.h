#pragma once

// The page over HTTPS, and port 80 sending browsers there. Plain ESP-IDF: it turns HTTP requests into the site's
// Request and its Response back.

#include "certificate.h"
#include "site.h"

namespace admin {

// Serves site, which must outlive the servers, as must certificate. False when HTTPS can't start.
bool start_web_servers(Site &site, const Certificate &certificate);

}  // namespace admin
