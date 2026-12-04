#pragma once

// One entry of a list the owner picks from. Plain C++.

namespace admin {

struct Choice {
  const char *value;  // as the form sends it and the device stores it
  const char *label;  // as the page shows it
};

}  // namespace admin
