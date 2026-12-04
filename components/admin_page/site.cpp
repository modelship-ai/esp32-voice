#include "site.h"

#include "device_page.h"
#include "form.h"
#include "login_pages.h"
#include "logs_page.h"
#include "settings_form.h"
#include "settings_page.h"
#include "wifi_pages.h"

namespace admin {

using ::realtime::Settings;

namespace {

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
      return this->logs(request.query == "again");
    if (request.path == "/device" && this->logged_in(request)) {
      Notice notice;
      if (request.query == "changed")
        notice.done = "The password is changed.";
      return this->device_view(notice);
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
    return this->login_view({"That request came from another page.", ""}, 403);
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
    return this->password_view({});
  if (!this->logged_in(request))
    return this->login_view({});
  Notice notice;
  if (request.query == "saved")
    notice.done = "Saved. New settings in use.";
  return this->settings_view(this->settings_, this->behaviour_, notice);
}

Response Site::setup(const Request &request) {
  if (this->host_.has_password())
    return redirect_to("/");  // the password is set once
  const Fields fields = parse_form(request.body);
  const std::string password = field(fields, "password");
  const std::string wrong = password_fault(password, field(fields, "repeat"));
  if (!wrong.empty())
    return this->password_view({wrong, ""}, 400);
  if (!this->host_.set_password(password))
    return this->password_view({"The password could not be stored.", ""}, 500);
  return this->start_session();
}

Response Site::log_in(const Request &request) {
  const int64_t wait = this->login_.wait_ms(this->host_.now_ms());
  if (wait > 0)
    return this->login_view({"Wait " + std::to_string((wait + 999) / 1000) + " s before trying again.", ""}, 429);
  const std::string password = field(parse_form(request.body), "password");
  if (password.size() > PASSWORD_MAX || !this->host_.check_password(password)) {
    this->login_.failed(this->host_.now_ms());
    return this->login_view({"Wrong password.", ""}, 403);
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
    return this->login_view({"Log in again; nothing was saved.", ""}, 403);
  const Fields fields = parse_form(request.body);
  Settings typed;
  Behaviour behaviour;
  std::string wrong = apply_settings_form(fields, this->settings_, typed);
  const std::string behaviour_wrong =
      apply_behaviour_form(fields, this->host_.info().wake_words, this->behaviour_, behaviour);
  if (wrong.empty())
    wrong = behaviour_wrong;
  if (!wrong.empty())
    return this->settings_view(typed, behaviour, {wrong, ""});
  if (!this->host_.save_settings(typed))
    return this->settings_view(typed, behaviour, {"The settings could not be stored.", ""});
  this->settings_ = typed;
  if (!this->host_.save_behaviour(behaviour))
    return this->settings_view(typed, behaviour, {"The wake word and conversation could not be stored.", ""});
  this->behaviour_ = behaviour;
  return redirect_to("/?saved");
}

Response Site::change_password(const Request &request) {
  if (!this->logged_in(request))
    return this->login_view({"Log in again; nothing was changed.", ""}, 403);
  const auto refuse = [&](const std::string &why, int status) { return this->device_view({why, ""}, status); };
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
  const std::string password = field(fields, "new");
  const std::string wrong = password_fault(password, field(fields, "again"));
  if (!wrong.empty())
    return refuse(wrong, 400);
  if (!this->host_.set_password(password))
    return refuse("The password could not be stored.", 500);
  Response response = this->start_session();  // a new session: any other cookie stops working
  response.location = "/device?changed";
  return response;
}

Response Site::logs(bool again) {
  return page_response([this, again](PageWriter &out) {
    const DeviceInfo info = this->host_.info();
    // up to what there is now, or reading could go on as long as the device logs
    const uint32_t end = this->host_.next_log_line();
    const uint32_t count = this->host_.kept_log_lines();
    logs_start(out, info);
    LogCursor cursor;
    LogLine line;
    while (out.open() && cursor.line < end && this->host_.read_log(cursor, line))
      logs_line(out, line);
    logs_end(out, info, count, again);
  });
}

Response Site::wifi_view(const Notice &notice, int status) {
  const DeviceInfo info = this->host_.info();
  const WifiStatus wifi = this->host_.wifi_status();
  const std::vector<Network> networks = this->host_.networks();
  return page_response([=](PageWriter &out) { wifi_page(out, info, wifi, networks, notice); }, status);
}

Response Site::change_wifi(const Request &request) {
  if (!this->logged_in(request))
    return this->login_view({"Log in again; nothing was changed.", ""}, 403);
  WifiEntry entry;
  const std::string wrong = wifi_entry(parse_form(request.body), entry);
  if (!wrong.empty())
    return this->wifi_view({wrong, ""}, 400);
  this->host_.join_network(entry.ssid, entry.password);
  const DeviceInfo info = this->host_.info();
  const std::string ssid = entry.ssid;
  return page_response([=](PageWriter &out) { wifi_restarting_page(out, info, ssid); });
}

// The pages are written when they are sent, from copies taken here.
Response Site::settings_view(const Settings &shown, const Behaviour &behaviour, const Notice &notice) {
  // whether a key is stored is about the settings in use, not about a form that was refused
  const bool key_set = !this->settings_.api_key.empty();
  const std::string problem = this->host_.last_problem();
  const DeviceInfo info = this->host_.info();
  return page_response([=](PageWriter &out) { settings_page(out, info, shown, behaviour, key_set, problem, notice); },
                       notice.error.empty() ? 200 : 400);
}

Response Site::login_view(const Notice &notice, int status) {
  const DeviceInfo info = this->host_.info();
  return page_response([=](PageWriter &out) { login_page(out, info, notice); }, status);
}

Response Site::password_view(const Notice &notice, int status) {
  const DeviceInfo info = this->host_.info();
  return page_response([=](PageWriter &out) { setup_page(out, info, notice); }, status);
}

Response Site::device_view(const Notice &notice, int status) {
  const DeviceInfo info = this->host_.info();
  return page_response([=](PageWriter &out) { device_page(out, info, notice); }, status);
}

bool Site::logged_in(const Request &request) {
  return this->login_.authorised(request.session, this->host_.now_ms());
}

}  // namespace admin
