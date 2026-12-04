#pragma once

// A request and what it is answered with, between the web server and the pages' behaviour. Plain C++.

#include <functional>
#include <string>

namespace admin {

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

// What one of the device's web servers answers with. Requests are handled one at a time.
class Handler {
 public:
  virtual Response handle(const Request &request) = 0;
};

inline Response html_response(const std::string &body, int status = 200) {
  Response response;
  response.status = status;
  response.body = body;
  return response;
}

inline Response redirect_to(const std::string &location, int status = 303) {
  Response response;
  response.status = status;
  response.location = location;
  return response;
}

}  // namespace admin
