// Drives the settings page's behaviour as a browser would, with a pretend device.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "form.h"
#include "hold_button.h"
#include "hotspot_site.h"
#include "log_text.h"
#include "device_page.h"
#include "logs_page.h"
#include "page_writer.h"
#include "wifi_pages.h"
#include "pending_wifi.h"
#include "settings_codec.h"
#include "settings_form.h"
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

struct Device : admin::SiteHost, admin::HotspotHost {
  std::vector<admin::Network> seen;
  admin::WifiEntry joined, offered;
  int scans = 0;
  admin::WifiStatus wifi_status() override { return {"Home <net>", -41, "192.168.1.47"}; }
  void join_network(const std::string &ssid, const std::string &password) override { joined = {ssid, password}; }
  std::vector<admin::Network> networks() override { return seen; }
  void request_scan() override { scans++; }
  void offer_wifi(const admin::WifiEntry &entry) override { offered = entry; }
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
  admin::Behaviour behaviour{"okay_nabu"};
  bool save_behaviour(const admin::Behaviour &value) override {
    behaviour = value;
    return true;
  }
  std::string last_problem() override { return problem; }
  std::string random_token() override { return "token" + std::to_string(++tokens); }
  int64_t now_ms() override { return now; }
  admin::WakeWords words = {{"okay_nabu", "Okay Nabu"}, {"hey_jarvis", "Hey Jarvis"}, {"alexa", "Alexa"}};
  bool five_ghz = false;
  admin::DeviceInfo info() override {
    return {"voice-pe-abc123", "9.8.7", "some day", "es.ph", "the chip", 4320, 62, 34, 2786,
            "Test <board>", "big button", five_ghz, words};
  }
  uint32_t kept_log_lines() override { return log.lines(); }
  char room[2000];
  admin::LogBuffer log;
  Device() { log.use(room, sizeof(room)); }
  void say(uint8_t level, const std::string &text) { log.add(++said * 1000, level, text.data(), text.size()); }
  uint32_t said = 0;
  uint32_t next_log_line() override { return log.next_line(); }
  bool read_log(admin::LogCursor &cursor, admin::LogLine &out) override { return log.read(cursor, out); }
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

// The page of a response, as the browser receives it, and in how many pieces.
static std::string text_of(const Response &response, int *pieces = nullptr) {
  std::string all;
  int count = 0;
  const admin::Write send = [&](const std::string &piece) {
    all += piece;
    count++;
    return true;
  };
  if (response.page) {
    admin::PageWriter out(send);
    response.page(out);
    out.finish();
  }
  if (pieces != nullptr)
    *pieces = count;
  return all;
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
  admin::Site site(device, built_in, admin::default_behaviour(device.words));

  // first visit: choose a password
  check(has(text_of(site.handle(get())), "action=/setup"), "the first visit asks for a password");
  check(has(text_of(site.handle(get())), "<h1>Test &lt;board&gt;</h1>") &&
            has(text_of(site.handle(get())), "\xc2\xb7 Test &lt;board&gt;</title>"),
        "pages are headed by the board's title");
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
  check(has(text_of(site.handle(get("token1"))), "Be nice."), "the page shows the settings in use");
  check(has(text_of(site.handle(get())), "action=/login"), "without the cookie it asks for the password");
  check(has(text_of(site.handle(get("tokenX"))), "action=/login"), "a made-up cookie is no login");
  device.now += admin::Login::IDLE_MS + 1;
  check(has(text_of(site.handle(get("token1"))), "action=/login"), "an unused session ends");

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
  std::string shown = text_of(site.handle(after));
  check(has(shown, "Saved."), "it says so");
  check(!has(shown, "sk-secret123"), "the key is never shown");
  check(!has(shown, "<script>alert") && has(shown, "&lt;/textarea&gt;"), "text is escaped");
  check(has(shown, "name=remove_key") && has(shown, "others on the network can read the key"), "ws:// with a key warns");

  site.handle(post("/save", form("ws://host:8000/modelship/v1/", "", ""), "token2"));
  check(device.saved.api_key == "sk-secret123" && device.saved.instructions.empty(),
        "an empty key field keeps the key; an empty prompt clears it");
  response = site.handle(post("/save", form("wss://evil.example/v1", "", ""), "token2"));
  check(response.status == 400 && device.saves == 2, "another server needs the key typed again");
  check(!has(text_of(response), "sk-secret123"), "a refused form doesn't show it either");
  check(site.handle(post("/save", form("wss://api.openai.com/v1", "", "", "&remove_key=1"), "token2")).status == 303 &&
            device.saved.api_key.empty(),
        "or removed");

  for (const std::string &bad :
       {form("https://x", "", ""), form("ws://a b", "", ""), form("ws://x", "has space", ""),
        form("ws://x", "", std::string(4000, 'a')), form("ws://x", "", "", "&speed=2"),
        form("ws://x", "", "", "&max_output_tokens=abc"), form("ws://x", "", "", "&reasoning_effort=lots"),
        form("ws://x", "", "", "&mic_audio=loud")})
    check(site.handle(post("/save", bad, "token2")).status == 400, "bad values are refused");
  check(device.saves == 3, "and nothing is saved");
  check(site.handle(post("/save", form("ws://x", "", std::string(3999, 'a')), "token2")).status == 303,
        "the longest prompt fits");

  // the audio sent
  check(site.handle(post("/save", form("ws://x", "", "", "&mic_audio=raw"), "token2")).status == 303 &&
            device.saved.mic_audio == "raw" &&
            has(text_of(site.handle(get("token2"))), "<option value=\"raw\" selected>"),
        "raw audio is saved and shown");

  // taking turns
  check(site.handle(post("/save", form("ws://x", "", "", "&turn_detection=server_vad&silence_duration_ms=1200&"
                                                          "vad_threshold=0.6&prefix_padding_ms=200&eagerness=low"),
                         "token2")).status == 303 &&
            device.saved.turn_detection == "server_vad" && device.saved.silence_duration_ms == 1200 &&
            device.saved.vad_threshold == 0.6f && device.saved.prefix_padding_ms == 200 && device.saved.eagerness == "low",
        "how a turn ends is saved");
  check(has(text_of(site.handle(get("token2"))), "<option value=\"server_vad\" selected>") &&
            has(text_of(site.handle(get("token2"))), "value=\"1200\""),
        "and shown");
  const std::string turns = text_of(site.handle(get("token2")));
  check(has(turns, "<div class=judged><label for=eagerness>") && has(turns, "<div class=paused><label for=silence_duration_ms>") &&
            has(turns, "[value=semantic_vad]:checked)) .judged") && has(turns, "[value=server_vad]:checked)) .paused"),
        "each way of ending a turn has its own fields, which the style shows for it alone");
  check(has(turns, "placeholder=500") && has(turns, "placeholder=0.5") && has(turns, "placeholder=300") &&
            has(turns, "Empty: the server's default, 500.") && has(turns, "Empty: the server's default, 0.5.") &&
            has(turns, "Empty: the server's default, 300."),
        "the turn fields show the server's defaults");
  size_t last = 0;
  bool in_order = true;
  for (const char *card : {"Server", "Wake word", "Conversation", "Taking turns"}) {
    const size_t at = turns.find(std::string("<legend>") + card + "</legend>");
    in_order &= at != std::string::npos && at > last;
    last = at;
  }
  check(in_order && turns.find("<summary>Advanced</summary>") > last, "the cards' order");
  const size_t voice = turns.find("name=voice");
  check(voice > turns.find("name=model") && voice < turns.find("name=api_key"), "the voice is under the model");
  check(turns.find("<textarea id=instructions") > turns.find("<summary>Advanced</summary>"),
        "the system prompt is under Advanced");
  check(has(turns, "<select id=turn_detection name=turn_detection><option value=\"semantic_vad\">") &&
            !has(turns, "<option value=\"\">server's default</option><option value=\"semantic_vad\""),
        "there are two ways of ending a turn to pick from");
  check(site.handle(post("/save", form("ws://x", "", ""), "token2")).status == 303 &&
            device.saved.turn_detection == "semantic_vad",
        "a form that doesn't say gets the one that judges");
  Settings unsaid, said;
  said.turn_detection = "server_vad";
  admin::choose_turn_detection(unsaid);
  admin::choose_turn_detection(said);
  check(unsaid.turn_detection == "semantic_vad" && said.turn_detection == "server_vad",
        "and so do stored settings that don't");
  for (const char *bad : {"&turn_detection=none", "&eagerness=eager", "&silence_duration_ms=50", "&vad_threshold=2",
                          "&prefix_padding_ms=x"})
    check(site.handle(post("/save", form("ws://x", "", "", bad), "token2")).status == 400, "bad turn values are refused");

  // the wake word and the conversation
  std::string page_now = text_of(site.handle(get("token2")));
  check(has(page_now, "<option value=\"okay_nabu\" selected>Okay Nabu") && has(page_now, "<option value=\"moderate\" selected>") &&
            has(page_now, "<option value=\"off\" selected>No") && has(page_now, "<option value=\"5\" selected>5 minutes"),
        "a device starts with Okay Nabu, moderately sensitive, not listening again, and 5 minutes of memory");
  const int saves = device.saves;
  check(site.handle(post("/save", form("ws://x", "", "", "&wake_word=alexa&wake_sensitivity=very&follow_up=on&memory=15"),
                         "token2")).status == 303 &&
            device.behaviour.wake_word == "alexa" && device.behaviour.sensitivity == "very" &&
            device.behaviour.follows_up() && device.behaviour.memory_ms() == 15 * 60 * 1000,
        "other choices are saved");
  check(has(text_of(site.handle(get("token2"))), "<option value=\"alexa\" selected>Alexa"), "and shown");
  site.handle(post("/save", form("ws://x", "", ""), "token2"));
  check(device.behaviour.wake_word == "alexa" && device.behaviour.memory == "15", "a form without them keeps them");
  check(site.handle(post("/save", form("ws://x", "", "", "&memory=60"), "token2")).status == 400 &&
            device.saves == saves + 2 && device.behaviour.memory == "15",
        "an unlisted value is refused, and nothing is saved");
  admin::Behaviour read_back;
  check(admin::decode_behaviour(admin::encode_behaviour(device.behaviour), device.words, read_back) && read_back.wake_word == "alexa" &&
            read_back.sensitivity == "very" && read_back.follow_up == "on" && read_back.memory == "15",
        "the stored choices read back");
  check(admin::decode_behaviour("hey_jarvis\nmoderate", device.words, read_back) && read_back.wake_word == "hey_jarvis" &&
            read_back.follow_up == "off" && read_back.memory == "5",
        "what an earlier firmware stored reads, with the rest as a device starts");
  check(!admin::decode_behaviour("computer\nvery", device.words, read_back) &&
            !admin::decode_behaviour("alexa", device.words, read_back) &&
            read_back.wake_word == "hey_jarvis",
        "broken bytes don't");
  check(admin::Behaviour{"alexa", "very", "on", "0"}.memory_ms() == 0, "memory can be off");

  // a board that recognises no wake word itself
  const admin::WakeWords all = device.words;
  device.words.clear();
  check(admin::default_behaviour(device.words).wake_word.empty() &&
            !has(text_of(site.handle(get("token2"))), "name=wake_word"),
        "has no wake word to pick");
  check(admin::decode_behaviour("\nvery\non\n1", device.words, read_back) && read_back.memory == "1" &&
            !admin::decode_behaviour("alexa\nvery", device.words, read_back),
        "and stores none");
  device.words = all;

  device.problem = "server error: <bad> voice";
  check(has(text_of(site.handle(get("token2"))), "server error: &lt;bad&gt; voice"), "the last problem is shown");

  // the logs and device pages are for who is logged in
  Request logs = get("token2"), page = get("token2"), stranger = get();
  logs.path = "/logs";
  page.path = "/device";
  stranger.path = "/logs";
  check(site.handle(stranger).location == "/" && !site.handle(stranger).page, "no logs without a login");
  stranger.path = "/device";
  check(site.handle(stranger).location == "/", "nor the device page");
  device.say(3, "realtime: You said: <b>hi</b>");
  device.say(1, "realtime: it broke");
  std::string text = text_of(site.handle(logs));
  check(has(text, "You said: &lt;b&gt;hi&lt;/b&gt;") && has(text, "class=\"log l1\"><time>+0:00:02</time><b>realtime</b> it broke</p>"),
        "the log is shown, escaped, with its level and time");
  check(text.find("You said") < text.find("it broke"), "oldest first");
  for (int i = 0; i < 100; i++)
    device.say(3, "line number " + std::to_string(i) + " " + std::string(80, 'x'));
  int pieces = 0;
  text = text_of(site.handle(logs), &pieces);
  check(!has(text, "it broke") && has(text, "line number 99 ") && !has(text, "line number 50 "),
        "a full log drops its oldest lines");
  check(has(text, "</html>") && pieces > 3, "and the page is whole, sent in pieces");
  check(has(text_of(site.handle(page)), "<dt>Firmware</dt><dd>9.8.7</dd><dt>Built</dt><dd>some day</dd>"), "the firmware is named");

  // changing the password
  const auto change = [&](const char *current, const char *next, const char *session = "token2") {
    return site.handle(post("/password", std::string("current=") + current + "&new=" + next + "&again=" + next,
                            session));
  };
  check(change("long+enough", "another+one", "").status == 403, "not without a login");
  check(change("wrong", "another+one").status == 403 && device.password == "long enough", "not with a wrong one");
  check(change("long+enough", "another+one").status == 429, "and guessing has to wait");
  device.now += 60000;
  check(change("long+enough", "short").status == 400, "the new one has the same rules");
  response = change("long+enough", "another+one");
  check(response.location == "/device?changed" && device.password == "another one", "the password changes");
  check(has(response.set_cookie, "session=token3;") && has(text_of(site.handle(get("token2"))), "action=/login") &&
            has(text_of(site.handle(get("token3"))), "action=/save"),
        "and the old session ends");

  // a log message as ESPHome writes it
  const std::string raw = "\033[0;32m[I][admin:058][httpd]: Done]: really\033[0m";
  check(admin::log_text("admin", raw.data(), raw.size()) == "admin: Done]: really", "colours and prefix go");

  // lines that wrap around the end of the memory read back whole
  char tiny[100];
  admin::LogBuffer ring;
  ring.use(tiny, sizeof(tiny));
  admin::LogCursor cursor;
  admin::LogLine line;
  check(!ring.read(cursor, line), "an empty log");
  for (int i = 0; i < 50; i++) {
    const std::string said(i % 30, static_cast<char>('a' + i % 26));
    ring.add(i, 3, said.data(), said.size());
    admin::LogCursor newest;
    std::string last;
    while (ring.read(newest, line))
      last = line.text;
    check(last == said && line.ms == static_cast<uint32_t>(i), "ring");
  }

  // the Wi-Fi page, behind the password
  device.seen = admin::tidy_networks({{"weak", -80, true}, {"", -10, true}, {"Strong \"one\"", -40, false}, {"weak", -60, true}});
  check(device.seen.size() == 2 && device.seen[0].ssid == "Strong \"one\"" && device.seen[1].rssi == -60,
        "each named network once, strongest first");
  Request wifi = get("token3");
  wifi.path = "/wifi";
  text = text_of(site.handle(wifi));
  check(has(text, "Connected to <b>Home &lt;net&gt;</b>") && has(text, "value=\"Strong &quot;one&quot;\"") && has(text, "2.4 GHz"),
        "networks are listed, escaped");
  device.five_ghz = true;
  check(!has(text_of(site.handle(wifi)), "2.4 GHz"), "a radio with 5 GHz doesn't say it has only 2.4");
  device.five_ghz = false;
  wifi.query = "scan";
  check(site.handle(wifi).location == "/wifi" && device.scans == 1, "scan again");
  stranger.path = "/wifi";
  check(site.handle(stranger).location == "/", "not without a login");
  check(site.handle(post("/wifi", "network=weak&hidden=&password=longpassword")).status == 403 && device.joined.ssid.empty(),
        "nor changed without one");
  check(site.handle(post("/wifi", "hidden=&password=longpassword", "token3")).status == 400, "a network must be chosen");
  check(site.handle(post("/wifi", "network=weak&password=short", "token3")).status == 400, "WPA passwords are 8 or more");
  response = site.handle(post("/wifi", "network=weak&hidden=Hidden+one&password=longpassword", "token3"));
  check(response.status == 200 && device.joined.ssid == "Hidden one" && device.joined.password == "longpassword",
        "a typed name wins over the picked one");
  check(!has(text_of(response), "longpassword"), "the password is not echoed");

  // the hotspot: plain HTTP, choosing a network and nothing else
  admin::HotspotSite hotspot(device, "192.168.7.1");
  Request spot;
  spot.path = "/generate_204";
  spot.host = "connectivitycheck.gstatic.com";
  response = hotspot.handle(spot);
  check(response.status == 302 && response.location == "http://192.168.7.1/", "any other name is sent to the page");
  spot.host = "192.168.7.1";
  spot.path = "/";
  text = text_of(hotspot.handle(spot));
  check(has(text, "action=/wifi") && !has(text, "href=/logs") && !has(text, "api_key"), "the page is the network form alone");
  for (const char *path : {"/logs", "/device", "/save", "/login"}) {
    spot.path = path;
    check(hotspot.handle(spot).location == "/", "nothing else is there");
  }
  spot.path = "/scan";
  check(hotspot.handle(spot).location == "/" && device.scans == 2, "scan again there too");
  spot.post = true;
  spot.path = "/wifi";
  spot.body = "network=weak&password=bad";
  check(hotspot.handle(spot).status == 400 && device.offered.ssid.empty(), "checked there too");
  spot.body = "network=weak&password=longpassword";
  device.joined = {};
  text = text_of(hotspot.handle(spot));
  check(device.offered.ssid == "weak" && device.joined.ssid.empty(), "a choice waits for the button");
  check(has(text, "press the big button") && has(text, "https://voice-pe-abc123.local"), "and says where to go next");

  admin::PendingWifi pending;
  admin::WifiEntry taken;
  check(!pending.take(taken, 0) && !pending.waiting(0), "nothing waits at first");
  pending.offer(device.offered, 1000);
  check(pending.waiting(1000 + 59000) && !pending.waiting(1000 + 60000), "a choice waits 60 s");
  check(!pending.take(taken, 70000), "and then is gone");
  pending.offer(device.offered, 80000);
  check(pending.take(taken, 81000) && taken.ssid == "weak" && !pending.take(taken, 81000), "and is taken once");

  using admin::Press;
  admin::HoldButton button;
  button.press(100);
  check(button.tick(200) == Press::NONE && button.countdown(200) == -1, "just pressed");
  check(button.release(600) == Press::SHORT, "a short press acts on release");
  button.press(1000);
  check(button.countdown(1000 + 1500) == 0 && button.countdown(1000 + 5750) == 50, "then a countdown");
  check(button.release(1000 + 5000) == Press::NONE && button.countdown(1000 + 6000) == -1, "let go, it is neither");
  button.press(20000);
  check(button.tick(29999) == Press::NONE, "not before 10 s");
  check(button.tick(30000) == Press::RESET && button.tick(30100) == Press::NONE, "reset, once");
  check(button.release(30200) == Press::NONE, "and no short press after it");
  button.press(4294967000u);
  check(button.release(100) == Press::SHORT, "the clock may wrap");

  // what the design asks of every page: no script, and the log's newest line reachable without one
  logs.session = page.session = "token3";
  Request spot_page;
  spot_page.path = "/";
  spot_page.host = "192.168.7.1";
  for (const std::string &shown : {text_of(site.handle(get("token3"))), text_of(site.handle(logs)), text_of(site.handle(page)),
                                   text_of(site.handle(get())), text_of(hotspot.handle(spot_page))}) {
    check(!has(shown, "<script") && has(shown, "<link rel=icon href=\"data:,\">"), "no script, no icon request");
  }
  check(has(text_of(site.handle(get("token3"))), "<a href=/logs#end>Logs</a>") && has(text_of(site.handle(logs)), "<div id=end>"),
        "the logs open at their end");
  Request again = logs;
  again.query = "again";
  const std::string first = text_of(site.handle(logs)), second = text_of(site.handle(again));
  check(first.rfind("Refresh</a>") > first.rfind("</p>") && has(first, "href=\"/logs?again#end\">Refresh") &&
            has(second, "href=\"/logs#end\">Refresh"),
        "Refresh is below the lines and always changes the address");
  check(admin::signal_bars(-41) == 4 && admin::signal_bars(-63) == 3 && admin::signal_bars(-76) == 2 && admin::signal_bars(-90) == 1,
        "signal bars");
  check(admin::since_start(4323000) == "+1:12:03" && admin::uptime_text(4320) == "1 h 12 min" &&
            admin::uptime_text(59) == "0 min" && admin::uptime_text(183600) == "2 d 3 h",
        "times");

  response = site.handle(post("/logout", "", "token3"));
  check(has(response.set_cookie, "Max-Age=0") && has(text_of(site.handle(get("token3"))), "action=/login"), "log out");

  Settings full = built_in, back;
  full.api_key = "k";
  full.instructions = "two\nlines 3\nspeed 1\n";
  full.voice = "marin";
  full.transcription_model = "t";
  full.language = "en";
  full.mic_audio = "raw";
  full.speed = 1.25f;
  full.max_output_tokens = 500;
  full.reasoning_effort = "low";
  full.turn_detection = "semantic_vad";
  full.eagerness = "high";
  full.silence_duration_ms = 700;
  full.vad_threshold = 0.5f;
  full.prefix_padding_ms = 100;
  check(admin::decode_settings(admin::encode_settings(full), back) && back.turn_detection == "semantic_vad" &&
            back.eagerness == "high" && back.silence_duration_ms == 700 && back.vad_threshold == 0.5f &&
            back.prefix_padding_ms == 100,
        "the turn settings read back");
  check(admin::decode_settings(admin::encode_settings(full), back) && back.instructions == full.instructions &&
            back.server == full.server && back.model == full.model && back.api_key == "k" && back.voice == "marin" &&
            back.transcription_model == "t" && back.language == "en" && back.mic_audio == "raw" && back.speed == 1.25f &&
            back.max_output_tokens == 500 && back.reasoning_effort == "low",
        "stored settings read back");
  const std::string stored = admin::encode_settings(full);
  Settings untouched = built_in;
  for (const std::string &broken : {std::string("junk"), stored.substr(0, stored.size() - 3), std::string()})
    check(!admin::decode_settings(broken, untouched) && untouched.instructions == "Be nice.", "broken bytes are not");

  std::printf(failed == 0 ? "settings page: ok\n" : "settings page: %d failed\n", failed);
  return failed != 0;
}
