#pragma once

// Who may use the page: one logged-in browser at a time, and ever longer waits after wrong passwords. Plain C++;
// the caller gives the time, in milliseconds since the device started.

#include <cstdint>
#include <string>

namespace admin {

class Login {
 public:
  static constexpr int64_t IDLE_MS = 30 * 60 * 1000;
  static constexpr int64_t LONGEST_WAIT_MS = 60 * 1000;

  // How long until another password is taken.
  int64_t wait_ms(int64_t now) const;
  void failed(int64_t now);
  // The right password: starts the session that token names, ending any other.
  void succeeded(const std::string &token, int64_t now);
  // Whether token names the session. Using it keeps it alive.
  bool authorised(const std::string &token, int64_t now);
  void end();

 protected:
  std::string token_;  // empty: nobody is logged in
  int64_t used_at_{0};
  int64_t blocked_until_{0};
  uint32_t failures_{0};
};

}  // namespace admin
