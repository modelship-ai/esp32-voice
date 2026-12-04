#include "site.h"

#include "form.h"
#include "settings_form.h"
#include "wifi_pages.h"

namespace admin {

using ::realtime::Settings;

namespace {

constexpr size_t PIECE_BYTES = 2048;  // of a streamed page

// Why password can't be the page's, or an empty string.
std::string password_fault(const std::string &password, const std::string &repeat) {
  if (password.size() < PASSWORD_MIN || password.size() > PASSWORD_MAX)
    return "The password needs " + std::to_string(PASSWORD_MIN) + " to " + std::to_string(PASSWORD_MAX) + " characters.";
  return password == repeat ? "" : "The two passwords differ.";
}

std::string session_cookie(const std::string &token) {
  return "session=" + token + "; Path=/; Secure; HttpOnly; SameSite=Strict" + (token.empty() ? "; Max-Age=0" : "");
}

}  // namespace

Response Site::handle(const Request &request) {
  if (!request.post) {
    if (request.path == "/")
      return this->show(request);
    // the other pages are for who is logged in
    if (request.path == "/logs" && this->logged_in(request))
      return this->logs();
    if (request.path == "/device" && this->logged_in(request)) {
      Notice notice;
      if (request.query == "changed")
        notice.done = "The password is changed.";
      return html_response(device_page(this->host_.firmware(), notice));
    }
    if (request.path == "/wifi" && this->logged_in(request)) {
      if (request.query == "scan") {
        this->host_.request_scan();
        return redirect_to("/wifi");
      }
      return this->wifi_view({});
    }
    return redirect_to("/");
  }
  // another site's page must not post here
  if (!request.origin.empty() && request.origin != "https://" + request.host)
    return html_response(login_page({"That request came from another page.", ""}), 403);
  if (request.path == "/setup")
    return this->setup(request);
  if (request.path == "/login")
    return this->log_in(request);
  if (request.path == "/logout")
    return this->log_out();
  if (request.path == "/save")
    return this->save(request);
  if (request.path == "/password")
    return this->change_password(request);
  if (request.path == "/wifi")
    return this->change_wifi(request);
  return redirect_to("/");
}

Response Site::show(const Request &request) {
  if (!this->host_.has_password())
    return html_response(setup_page({}));
  if (!this->logged_in(request))
    return html_response(login_page({}));
  Notice notice;
  if (request.query == "saved")
    notice.done = "Saved. Your next question uses these settings.";
  return this->settings_view(this->settings_, notice);
}

Response Site::setup(const Request &request) {
  if (this->host_.has_password())
    return redirect_to("/");  // the password is set once
  const Fields fields = parse_form(request.body);
  const std::string password = field(fields, "password");
  const std::string wrong = password_fault(password, field(fields, "repeat"));
  if (!wrong.empty())
    return html_response(setup_page({wrong, ""}), 400);
  if (!this->host_.set_password(password))
    return html_response(setup_page({"The password could not be stored.", ""}), 500);
  return this->start_session();
}

Response Site::log_in(const Request &request) {
  const int64_t wait = this->login_.wait_ms(this->host_.now_ms());
  if (wait > 0)
    return html_response(login_page({"Wait " + std::to_string((wait + 999) / 1000) + " s before trying again.", ""}), 429);
  const std::string password = field(parse_form(request.body), "password");
  if (password.size() > PASSWORD_MAX || !this->host_.check_password(password)) {
    this->login_.failed(this->host_.now_ms());
    return html_response(login_page({"Wrong password.", ""}), 403);
  }
  return this->start_session();
}

Response Site::start_session() {
  const std::string token = this->host_.random_token();
  this->login_.succeeded(token, this->host_.now_ms());
  Response response = redirect_to("/");
  response.set_cookie = session_cookie(token);
  return response;
}

Response Site::log_out() {
  this->login_.end();
  Response response = redirect_to("/");
  response.set_cookie = session_cookie("");
  return response;
}

Response Site::save(const Request &request) {
  if (!this->logged_in(request))
    return html_response(login_page({"Log in again; nothing was saved.", ""}), 403);
  Settings typed;
  const std::string wrong = apply_settings_form(parse_form(request.body), this->settings_, typed);
  if (!wrong.empty())
    return this->settings_view(typed, {wrong, ""});
  if (!this->host_.save_settings(typed))
    return this->settings_view(typed, {"The settings could not be stored.", ""});
  this->settings_ = typed;
  return redirect_to("/?saved");
}

Response Site::change_password(const Request &request) {
  if (!this->logged_in(request))
    return html_response(login_page({"Log in again; nothing was changed.", ""}), 403);
  const Firmware firmware = this->host_.firmware();
  const auto refuse = [&](const std::string &why, int status) {
    return html_response(device_page(firmware, {why, ""}), status);
  };
  // guessing the current password here waits as guessing it at the login does
  const int64_t wait = this->login_.wait_ms(this->host_.now_ms());
  if (wait > 0)
    return refuse("Wait " + std::to_string((wait + 999) / 1000) + " s before trying again.", 429);
  const Fields fields = parse_form(request.body);
  const std::string current = field(fields, "current");
  if (current.size() > PASSWORD_MAX || !this->host_.check_password(current)) {
    this->login_.failed(this->host_.now_ms());
    return refuse("The current password is wrong.", 403);
  }
  const std::string password = field(fields, "password");
  const std::string wrong = password_fault(password, field(fields, "repeat"));
  if (!wrong.empty())
    return refuse(wrong, 400);
  if (!this->host_.set_password(password))
    return refuse("The password could not be stored.", 500);
  Response response = this->start_session();  // a new session: any other cookie stops working
  response.location = "/device?changed";
  return response;
}

Response Site::logs() {
  Response response;
  response.stream = [this](const Write &write) {
    // up to what there is now, or reading could go on as long as the device logs
    const uint32_t end = this->host_.next_log_line();
    std::string piece = logs_head();
    LogCursor cursor;
    LogLine line;
    while (cursor.line < end && this->host_.read_log(cursor, line)) {
      piece += logs_line(line);
      if (piece.size() >= PIECE_BYTES) {
        if (!write(piece))
          return;
        piece.clear();
      }
    }
    write(piece + logs_tail(static_cast<uint32_t>(this->host_.now_ms())));
  };
  return response;
}

Response Site::wifi_view(const Notice &notice, int status) {
  return html_response(wifi_page(this->host_.current_network(), this->host_.networks(), notice), status);
}

Response Site::change_wifi(const Request &request) {
  if (!this->logged_in(request))
    return html_response(login_page({"Log in again; nothing was changed.", ""}), 403);
  WifiEntry entry;
  const std::string wrong = wifi_entry(parse_form(request.body), entry);
  if (!wrong.empty())
    return this->wifi_view({wrong, ""}, 400);
  this->host_.join_network(entry.ssid, entry.password);
  return html_response(wifi_restarting_page(entry.ssid));
}

Response Site::settings_view(const Settings &shown, const Notice &notice) {
  // whether a key is stored is about the settings in use, not about a form that was refused
  return html_response(settings_page(shown, !this->settings_.api_key.empty(), this->host_.last_problem(), notice),
              notice.error.empty() ? 200 : 400);
}

bool Site::logged_in(const Request &request) {
  return this->login_.authorised(request.session, this->host_.now_ms());
}

}  // namespace admin
