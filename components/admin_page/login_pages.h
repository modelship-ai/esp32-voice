#pragma once

// The two pages before anyone is logged in. Plain C++.

#include "html.h"

namespace admin {

static constexpr size_t PASSWORD_MIN = 8;
static constexpr size_t PASSWORD_MAX = 128;

// The first visit: choosing the password.
void setup_page(PageWriter &out, const DeviceInfo &info, const Notice &notice);
void login_page(PageWriter &out, const DeviceInfo &info, const Notice &notice);

}  // namespace admin
