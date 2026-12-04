#include "web_server.h"

#include <cstring>

#include <esp_http_server.h>
#include <esp_https_server.h>
#include <esp_log.h>
#include <lwip/sockets.h>

#include "page_writer.h"

namespace admin {

static const char *const TAG = "admin.web";
static constexpr size_t BODY_BYTES = 16 * 1024;  // the longest prompt, percent-encoded, and the other fields
static constexpr unsigned PRIORITY = 2;          // under the audio

// What the servers' callbacks need.
struct Servers {
  Handler *home;
  Handler *hotspot;
  std::string hotspot_address;
};
static Servers servers;

static std::string header(httpd_req_t *req, const char *name) {
  const size_t len = httpd_req_get_hdr_value_len(req, name);
  if (len == 0 || len > 256)
    return "";
  std::string value(len + 1, '\0');
  if (httpd_req_get_hdr_value_str(req, name, &value[0], value.size()) != ESP_OK)
    return "";
  value.resize(len);
  return value;
}

static const char *status_line(int status) {
  switch (status) {
    case 302:
      return "302 Found";
    case 303:
      return "303 See Other";
    case 400:
      return "400 Bad Request";
    case 403:
      return "403 Forbidden";
    case 429:
      return "429 Too Many Requests";
    case 500:
      return "500 Internal Server Error";
    default:
      return "200 OK";
  }
}

static bool read_body(httpd_req_t *req, std::string &body) {
  if (req->content_len > BODY_BYTES)
    return false;
  body.resize(req->content_len);
  size_t read = 0;
  while (read < body.size()) {
    const int got = httpd_req_recv(req, &body[read], body.size() - read);
    if (got <= 0)
      return false;
    read += got;
  }
  return true;
}

// The address the request came in on, for a browser that named none that can be used.
static std::string local_address(httpd_req_t *req) {
  struct sockaddr_storage local = {};
  socklen_t len = sizeof(local);
  char ip[48] = "";
  if (getsockname(httpd_req_to_sockfd(req), reinterpret_cast<struct sockaddr *>(&local), &len) != 0)
    return ip;
  if (local.ss_family == AF_INET) {
    inet_ntop(AF_INET, &reinterpret_cast<struct sockaddr_in *>(&local)->sin_addr, ip, sizeof(ip));
  }
#if LWIP_IPV6
  else if (local.ss_family == AF_INET6) {  // an IPv4 address mapped into IPv6
    const auto *mapped = reinterpret_cast<struct sockaddr_in6 *>(&local);
    inet_ntop(AF_INET, &mapped->sin6_addr.un.u32_addr[3], ip, sizeof(ip));
  }
#endif
  return ip;
}

static esp_err_t answer(httpd_req_t *req, Handler &handler) {
  Request request;
  request.post = req->method == HTTP_POST;
  request.path = req->uri;
  const size_t question = request.path.find('?');
  if (question != std::string::npos) {
    request.query = request.path.substr(question + 1);
    request.path.resize(question);
  }
  char session[48] = "";
  size_t session_len = sizeof(session);
  if (httpd_req_get_cookie_val(req, "session", session, &session_len) == ESP_OK)
    request.session = session;
  request.origin = header(req, "Origin");
  request.host = header(req, "Host");
  if (request.post && !read_body(req, request.body))
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "The form could not be read.");

  const Response response = handler.handle(request);
  httpd_resp_set_status(req, status_line(response.status));
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Content-Security-Policy",
                     "default-src 'none'; style-src 'unsafe-inline'; img-src data:; form-action 'self'; "
                     "frame-ancestors 'none'");
  if (!response.location.empty())
    httpd_resp_set_hdr(req, "Location", response.location.c_str());
  if (!response.set_cookie.empty())
    httpd_resp_set_hdr(req, "Set-Cookie", response.set_cookie.c_str());
  if (!response.page)
    return httpd_resp_send(req, nullptr, 0);
  esp_err_t err = ESP_OK;
  const Write send = [&](const std::string &piece) {
    err = httpd_resp_send_chunk(req, piece.data(), piece.size());
    return err == ESP_OK;
  };
  PageWriter out(send);
  response.page(out);
  out.finish();
  return err == ESP_OK ? httpd_resp_send_chunk(req, nullptr, 0) : err;
}

static bool on_hotspot(httpd_req_t *req) { return local_address(req) == servers.hotspot_address; }

// HTTPS: the settings page, which is not for the open hotspot: anyone there could set its password first.
static esp_err_t serve_home(httpd_req_t *req) {
  if (on_hotspot(req))
    return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Set up Wi-Fi at plain http:// first.");
  return answer(req, *servers.home);
}

// Port 80: on the hotspot its own page; otherwise everything goes to the HTTPS page, by the name the browser used.
static esp_err_t serve_plain(httpd_req_t *req) {
  if (on_hotspot(req))
    return answer(req, *servers.hotspot);
  std::string host = header(req, "Host");
  host = host.substr(0, host.find(':'));
  if (host.empty() || host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") !=
                          std::string::npos)
    host = local_address(req);
  const std::string to = "https://" + host + "/";
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", to.c_str());
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, nullptr, 0);
}

static void route(httpd_handle_t server, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *)) {
  httpd_uri_t any = {};
  any.uri = "/*";
  any.method = method;
  any.handler = handler;
  httpd_register_uri_handler(server, &any);
}

bool start_web_servers(Handler &home, Handler &hotspot, const char *hotspot_address, const Certificate &certificate) {
  servers = {&home, &hotspot, hotspot_address};
  httpd_ssl_config_t https = HTTPD_SSL_CONFIG_DEFAULT();
  https.servercert = reinterpret_cast<const uint8_t *>(certificate.certificate.c_str());
  https.servercert_len = certificate.certificate.size() + 1;  // PEM is read with its end
  https.prvtkey_pem = reinterpret_cast<const uint8_t *>(certificate.key.c_str());
  https.prvtkey_len = certificate.key.size() + 1;
  https.httpd.max_open_sockets = 4;
  https.httpd.lru_purge_enable = true;
  https.httpd.task_priority = PRIORITY;
  https.httpd.uri_match_fn = httpd_uri_match_wildcard;
  httpd_handle_t secure = nullptr;
  esp_err_t err = httpd_ssl_start(&secure, &https);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "HTTPS could not start: %s", esp_err_to_name(err));
    return false;
  }
  route(secure, HTTP_GET, serve_home);
  route(secure, HTTP_POST, serve_home);

  httpd_config_t plain = HTTPD_DEFAULT_CONFIG();
  plain.ctrl_port = 32800;  // not the HTTPS server's
  plain.max_open_sockets = 4;  // a phone opening the hotspot's page asks several things at once
  plain.lru_purge_enable = true;
  plain.task_priority = PRIORITY;
  plain.uri_match_fn = httpd_uri_match_wildcard;
  httpd_handle_t open = nullptr;
  err = httpd_start(&open, &plain);
  if (err == ESP_OK) {
    route(open, HTTP_GET, serve_plain);
    route(open, HTTP_POST, serve_plain);
  } else {
    ESP_LOGW(TAG, "Nothing on port 80: %s", esp_err_to_name(err));
  }
  return true;
}

}  // namespace admin
