#include "site.h"

#include "form.h"
#include "settings_form.h"

namespace admin {

using ::realtime::Settings;

namespace {

Response html(const std::string &body, int status = 200) {
  Response response;
  response.status = status;
  response.body = body;
  return response;
}

// After a form: the browser fetches the page afresh, so that reloading does not send the form again.
Response redirect(const char *to) {
  Response response;
  response.status = 303;
  response.location = to;
  return response;
}

std::string session_cookie(const std::string &token) {
  return "session=" + token + "; Path=/; Secure; HttpOnly; SameSite=Strict" + (token.empty() ? "; Max-Age=0" : "");
}

}  // namespace

Response Site::handle(const Request &request) {
  if (!request.post)
    return request.path == "/" ? this->show(request) : redirect("/");
  // another site's page must not post here
  if (!request.origin.empty() && request.origin != "https://" + request.host)
    return html(login_page({"That request came from another page.", ""}), 403);
  if (request.path == "/setup")
    return this->setup(request);
  if (request.path == "/login")
    return this->log_in(request);
  if (request.path == "/logout")
    return this->log_out();
  if (request.path == "/save")
    return this->save(request);
  return redirect("/");
}

Response Site::show(const Request &request) {
  if (!this->host_.has_password())
    return html(setup_page({}));
  if (!this->logged_in(request))
    return html(login_page({}));
  Notice notice;
  if (request.query == "saved")
    notice.done = "Saved. Your next question uses these settings.";
  return this->settings_view(this->settings_, notice);
}

Response Site::setup(const Request &request) {
  if (this->host_.has_password())
    return redirect("/");  // the password is set once
  const Fields fields = parse_form(request.body);
  const std::string password = field(fields, "password");
  if (password.size() < PASSWORD_MIN || password.size() > PASSWORD_MAX)
    return html(setup_page({"The password needs " + std::to_string(PASSWORD_MIN) + " to " +
                                std::to_string(PASSWORD_MAX) + " characters.",
                            ""}),
                400);
  if (password != field(fields, "repeat"))
    return html(setup_page({"The two passwords differ.", ""}), 400);
  if (!this->host_.set_password(password))
    return html(setup_page({"The password could not be stored.", ""}), 500);
  return this->start_session();
}

Response Site::log_in(const Request &request) {
  const int64_t wait = this->login_.wait_ms(this->host_.now_ms());
  if (wait > 0)
    return html(login_page({"Wait " + std::to_string((wait + 999) / 1000) + " s before trying again.", ""}), 429);
  const std::string password = field(parse_form(request.body), "password");
  if (password.size() > PASSWORD_MAX || !this->host_.check_password(password)) {
    this->login_.failed(this->host_.now_ms());
    return html(login_page({"Wrong password.", ""}), 403);
  }
  return this->start_session();
}

Response Site::start_session() {
  const std::string token = this->host_.random_token();
  this->login_.succeeded(token, this->host_.now_ms());
  Response response = redirect("/");
  response.set_cookie = session_cookie(token);
  return response;
}

Response Site::log_out() {
  this->login_.end();
  Response response = redirect("/");
  response.set_cookie = session_cookie("");
  return response;
}

Response Site::save(const Request &request) {
  if (!this->logged_in(request))
    return html(login_page({"Log in again; nothing was saved.", ""}), 403);
  Settings typed;
  const std::string wrong = apply_settings_form(parse_form(request.body), this->settings_, typed);
  if (!wrong.empty())
    return this->settings_view(typed, {wrong, ""});
  if (!this->host_.save_settings(typed))
    return this->settings_view(typed, {"The settings could not be stored.", ""});
  this->settings_ = typed;
  return redirect("/?saved");
}

Response Site::settings_view(const Settings &shown, const Notice &notice) {
  // whether a key is stored is about the settings in use, not about a form that was refused
  return html(settings_page(shown, !this->settings_.api_key.empty(), this->host_.last_problem(), notice),
              notice.error.empty() ? 200 : 400);
}

bool Site::logged_in(const Request &request) {
  return this->login_.authorised(request.session, this->host_.now_ms());
}

}  // namespace admin
