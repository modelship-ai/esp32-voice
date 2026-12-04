// Drives the settings page's behaviour as a browser would, with a pretend device.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "form.h"
#include "settings_codec.h"
#include "site.h"

using admin::Request;
using admin::Response;
using realtime::Settings;

static int failed = 0;

static void check(bool ok, const char *what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    failed++;
  }
}

static bool has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }

struct Device : admin::SiteHost {
  std::string password, problem;
  Settings saved;
  int saves = 0, tokens = 0;
  int64_t now = 1000;
  bool has_password() override { return !password.empty(); }
  bool set_password(const std::string &value) override { return !(password = value).empty(); }
  bool check_password(const std::string &value) override { return value == password; }
  bool save_settings(const Settings &settings) override {
    saved = settings;
    saves++;
    return true;
  }
  std::string last_problem() override { return problem; }
  std::string random_token() override { return "token" + std::to_string(++tokens); }
  int64_t now_ms() override { return now; }
};

static std::string encoded(const std::string &value) {
  std::string out;
  for (const unsigned char c : value) {
    char hex[4];
    std::snprintf(hex, sizeof(hex), "%%%02X", c);
    out += hex;
  }
  return out;
}

static Request get(const char *session = "") {
  Request request;
  request.path = "/";
  request.session = session;
  request.host = "voice-pe.local";
  return request;
}

static Request post(const char *path, const std::string &body, const std::string &session = "") {
  Request request = get(session.c_str());
  request.post = true;
  request.path = path;
  request.body = body;
  request.origin = "https://voice-pe.local";
  return request;
}

// The settings form as a browser sends it.
static std::string form(const char *server, const char *key, const std::string &prompt, const char *more = "") {
  return "server=" + encoded(server) + "&model=assistant&api_key=" + encoded(key) + "&instructions=" + encoded(prompt) +
         "&voice=&transcription_model=&language=&speed=&max_output_tokens=&reasoning_effort=" + more;
}

int main() {
  Device device;
  Settings built_in;
  built_in.server = "ws://host:8000/modelship/v1";
  built_in.model = "assistant";
  built_in.instructions = "Be nice.";
  admin::Site site(device, built_in);

  // first visit: choose a password
  check(has(site.handle(get()).body, "action=/setup"), "the first visit asks for a password");
  check(site.handle(post("/save", form("ws://x", "", ""))).status == 403, "nothing is saved without a password");
  check(site.handle(post("/setup", "password=short&repeat=short")).status == 400, "a short password is refused");
  check(site.handle(post("/setup", "password=long+enough&repeat=long+enougH")).status == 400, "a mistyped one too");
  Request foreign = post("/setup", "password=long+enough&repeat=long+enough");
  foreign.origin = "https://evil.example";
  check(site.handle(foreign).status == 403 && device.password.empty(), "another page can't post");
  Response response = site.handle(post("/setup", "password=long+enough&repeat=long+enough"));
  check(response.status == 303 && device.password == "long enough", "the password is set");
  check(has(response.set_cookie, "session=token1;") && has(response.set_cookie, "Secure; HttpOnly; SameSite=Strict"),
        "and logs in");
  check(site.handle(post("/setup", "password=another+one&repeat=another+one")).status == 303 &&
            device.password == "long enough",
        "it can't be set twice");

  // logged in or not
  check(has(site.handle(get("token1")).body, "Be nice."), "the page shows the settings in use");
  check(has(site.handle(get()).body, "action=/login"), "without the cookie it asks for the password");
  check(has(site.handle(get("tokenX")).body, "action=/login"), "a made-up cookie is no login");
  device.now += admin::Login::IDLE_MS + 1;
  check(has(site.handle(get("token1")).body, "action=/login"), "an unused session ends");

  // wrong passwords: longer and longer waits
  check(site.handle(post("/login", "password=wrong")).status == 403, "a wrong password is refused");
  check(site.handle(post("/login", "password=long+enough")).status == 429, "and the next has to wait");
  device.now += 1000;
  check(site.handle(post("/login", "password=wrong")).status == 403, "after 1 s");
  device.now += 1000;
  check(site.handle(post("/login", "password=long+enough")).status == 429, "then 2 s");
  device.now += 1000;
  response = site.handle(post("/login", "password=long+enough"));
  check(response.status == 303 && has(response.set_cookie, "session=token2;"), "the right one logs in");

  // saving
  const std::string prompt = "Say \"hi\" </textarea><script>alert(1)</script>\r\nthen caf\xc3\xa9 & stop";
  response = site.handle(post("/save", form(" ws://host:8000/modelship/v1 ", "sk-secret123", prompt), "token2"));
  check(response.status == 303 && response.location == "/?saved" && device.saves == 1, "a good form is saved");
  check(device.saved.server == "ws://host:8000/modelship/v1" && device.saved.api_key == "sk-secret123",
        "spaces around a field go");
  check(device.saved.instructions == "Say \"hi\" </textarea><script>alert(1)</script>\nthen caf\xc3\xa9 & stop",
        "line breaks are stored as one character");
  Request after = get("token2");
  after.query = "saved";
  std::string shown = site.handle(after).body;
  check(has(shown, "Saved."), "it says so");
  check(!has(shown, "sk-secret123"), "the key is never shown");
  check(!has(shown, "<script>alert") && has(shown, "&lt;/textarea&gt;"), "text is escaped");
  check(has(shown, "name=remove_key") && has(shown, "others on the network can read the key"), "ws:// with a key warns");

  site.handle(post("/save", form("ws://host:8000/modelship/v1/", "", ""), "token2"));
  check(device.saved.api_key == "sk-secret123" && device.saved.instructions.empty(),
        "an empty key field keeps the key; an empty prompt clears it");
  response = site.handle(post("/save", form("wss://evil.example/v1", "", ""), "token2"));
  check(response.status == 400 && device.saves == 2, "another server needs the key typed again");
  check(!has(response.body, "sk-secret123"), "a refused form doesn't show it either");
  check(site.handle(post("/save", form("wss://api.openai.com/v1", "", "", "&remove_key=1"), "token2")).status == 303 &&
            device.saved.api_key.empty(),
        "or removed");

  for (const std::string &bad :
       {form("https://x", "", ""), form("ws://a b", "", ""), form("ws://x", "has space", ""),
        form("ws://x", "", std::string(4000, 'a')), form("ws://x", "", "", "&speed=2"),
        form("ws://x", "", "", "&max_output_tokens=abc"), form("ws://x", "", "", "&reasoning_effort=lots")})
    check(site.handle(post("/save", bad, "token2")).status == 400, "bad values are refused");
  check(device.saves == 3, "and nothing is saved");
  check(site.handle(post("/save", form("ws://x", "", std::string(3999, 'a')), "token2")).status == 303,
        "the longest prompt fits");

  device.problem = "server error: <bad> voice";
  check(has(site.handle(get("token2")).body, "server error: &lt;bad&gt; voice"), "the last problem is shown");

  response = site.handle(post("/logout", "", "token2"));
  check(has(response.set_cookie, "Max-Age=0") && has(site.handle(get("token2")).body, "action=/login"), "log out");

  // what is stored comes back as it was
  Settings full = built_in, back;
  full.api_key = "k";
  full.instructions = "two\nlines 3\nspeed 1\n";
  full.voice = "marin";
  full.transcription_model = "t";
  full.language = "en";
  full.speed = 1.25f;
  full.max_output_tokens = 500;
  full.reasoning_effort = "low";
  check(admin::decode_settings(admin::encode_settings(full), back) && back.instructions == full.instructions &&
            back.server == full.server && back.model == full.model && back.api_key == "k" && back.voice == "marin" &&
            back.transcription_model == "t" && back.language == "en" && back.speed == 1.25f &&
            back.max_output_tokens == 500 && back.reasoning_effort == "low",
        "stored settings read back");
  const std::string stored = admin::encode_settings(full);
  Settings untouched = built_in;
  for (const std::string &broken : {std::string("junk"), stored.substr(0, stored.size() - 3), std::string()})
    check(!admin::decode_settings(broken, untouched) && untouched.instructions == "Be nice.", "broken bytes are not");

  std::printf(failed == 0 ? "settings page: ok\n" : "settings page: %d failed\n", failed);
  return failed != 0;
}
