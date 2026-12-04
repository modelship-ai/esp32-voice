#pragma once

// The page's behaviour: what each request is answered with. Plain C++, so a computer can test every flow; the
// device is reached through SiteHost. Requests are handled one at a time.

#include <cstdint>
#include <functional>
#include <string>

#include "esphome/components/realtime/settings.h"
#include "log_buffer.h"
#include "login.h"
#include "pages.h"

namespace admin {

// What the page needs of the device.
class SiteHost {
 public:
  virtual bool has_password() = 0;
  // Stores the password. False when it could not.
  virtual bool set_password(const std::string &password) = 0;
  virtual bool check_password(const std::string &password) = 0;
  // Stores the settings and hands them to the voice. False when it could not.
  virtual bool save_settings(const ::realtime::Settings &settings) = 0;
  // Why the last turn failed, or an empty string.
  virtual std::string last_problem() = 0;
  // A secret nobody can guess.
  virtual std::string random_token() = 0;
  virtual int64_t now_ms() = 0;
  virtual Firmware firmware() = 0;
  // The kept log: the number the next line will have, and the line at cursor (as LogBuffer::read).
  virtual uint32_t next_log_line() = 0;
  virtual bool read_log(LogCursor &cursor, LogLine &out) = 0;
};

struct Request {
  bool post{false};
  std::string path;     // without the query
  std::string query;    // without the "?"
  std::string body;
  std::string session;  // the session cookie
  std::string origin;   // the Origin header
  std::string host;     // the Host header
};

// Sends a piece of a page. False when the browser is gone.
using Write = std::function<bool(const std::string &)>;

struct Response {
  int status{200};
  std::string body;        // HTML
  std::string location;    // for a redirect
  std::string set_cookie;  // the whole header
  std::function<void(const Write &)> stream;  // writes a page too big to be body
};

class Site {
 public:
  // settings: the ones in use.
  Site(SiteHost &host, const ::realtime::Settings &settings) : host_(host), settings_(settings) {}
  Response handle(const Request &request);

 protected:
  Response show(const Request &request);
  Response setup(const Request &request);
  Response log_in(const Request &request);
  Response log_out();
  Response save(const Request &request);
  Response change_password(const Request &request);
  Response logs();
  Response start_session();
  Response settings_view(const ::realtime::Settings &shown, const Notice &notice);
  bool logged_in(const Request &request);

  SiteHost &host_;
  ::realtime::Settings settings_;
  Login login_;
};

}  // namespace admin
