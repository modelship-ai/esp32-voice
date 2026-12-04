#pragma once

// The page's behaviour: what each request is answered with. Plain C++, so a computer can test every flow; the
// device is reached through SiteHost. Requests are handled one at a time.

#include <cstdint>
#include <string>

#include "behaviour.h"
#include "device_info.h"
#include "esphome/components/realtime/settings.h"
#include "html.h"
#include "http.h"
#include "log_buffer.h"
#include "login.h"
#include "networks.h"

namespace admin {

// What the page needs of the device.
class SiteHost : public virtual WifiHost, public virtual DeviceHost {
 public:
  virtual bool has_password() = 0;
  // Stores the password. False when it could not.
  virtual bool set_password(const std::string &password) = 0;
  virtual bool check_password(const std::string &password) = 0;
  // Stores the settings and hands them to the voice. False when it could not.
  virtual bool save_settings(const ::realtime::Settings &settings) = 0;
  // Stores how the device behaves and has it do so. False when it could not.
  virtual bool save_behaviour(const Behaviour &behaviour) = 0;
  // Why the last turn failed, or an empty string.
  virtual std::string last_problem() = 0;
  // A secret nobody can guess.
  virtual std::string random_token() = 0;
  virtual int64_t now_ms() = 0;
  // The kept log: the number the next line will have, and the line at cursor (as LogBuffer::read).
  virtual uint32_t next_log_line() = 0;
  virtual uint32_t kept_log_lines() = 0;
  virtual bool read_log(LogCursor &cursor, LogLine &out) = 0;
  // Stores the network and restarts the device, which then joins it.
  virtual void join_network(const std::string &ssid, const std::string &password) = 0;
};

class Site : public Handler {
 public:
  // settings, behaviour: what is in use.
  Site(SiteHost &host, const ::realtime::Settings &settings, const Behaviour &behaviour = {})
      : host_(host), settings_(settings), behaviour_(behaviour) {}
  Response handle(const Request &request) override;

 protected:
  Response show(const Request &request);
  Response setup(const Request &request);
  Response log_in(const Request &request);
  Response log_out();
  Response save(const Request &request);
  Response change_password(const Request &request);
  Response logs(bool again);
  Response wifi_view(const Notice &notice, int status = 200);
  Response login_view(const Notice &notice, int status = 200);
  Response password_view(const Notice &notice, int status = 200);
  Response device_view(const Notice &notice, int status = 200);
  Response change_wifi(const Request &request);
  Response start_session();
  Response settings_view(const ::realtime::Settings &shown, const Behaviour &behaviour, const Notice &notice);
  bool logged_in(const Request &request);

  SiteHost &host_;
  ::realtime::Settings settings_;
  Behaviour behaviour_;
  Login login_;
};

}  // namespace admin
