#include "pages.h"

#include <cstdio>

#include "form.h"
#include "settings_form.h"

namespace admin {

using ::realtime::Settings;

namespace {

const char STYLE[] = R"(
:root{color-scheme:light dark;--line:#8886;--bad:#c62828;--good:#2e7d32}
body{font:16px/1.4 system-ui,sans-serif;max-width:34em;margin:0 auto;padding:16px}
h1{font-size:1.4em}fieldset{border:1px solid var(--line);border-radius:8px;margin:0 0 16px}
legend{font-weight:600}label{display:block;margin:12px 0 4px}
input,select,textarea{box-sizing:border-box;width:100%;font:inherit;padding:8px}
input[type=checkbox]{width:auto;margin-right:8px}
button{font:inherit;padding:10px 20px;margin:4px 0}
small{display:block;opacity:.7;margin-top:4px}
nav{display:flex;gap:16px;align-items:center;margin-bottom:16px}nav form{margin-left:auto}
nav button{padding:6px 12px}
.log{font:13px/1.4 ui-monospace,monospace;margin:0;padding:4px 0;border-top:1px solid var(--line);overflow-wrap:anywhere}
.log time{opacity:.6;margin-right:8px}.l1{color:var(--bad)}.l2{color:#b57c00}
.error,.done,.warn{border-left:4px solid;padding:8px 12px;overflow-wrap:anywhere}
.error{border-color:var(--bad)}.done{border-color:var(--good)}.warn{border-color:#e6a100}
)";

// Everything up to the page's own content.
std::string head() {
  return std::string("<!doctype html><html lang=en><head><meta charset=utf-8>"
                     "<meta name=viewport content=\"width=device-width,initial-scale=1\"><title>Voice PE</title><style>") +
         STYLE + "</style></head><body><h1>Voice PE</h1>";
}

const char END[] = "</body></html>";

std::string page(const std::string &body) { return head() + body + END; }

// The way between the pages of someone who is logged in.
std::string nav() {
  return "<nav><a href=/>Settings</a><a href=/logs>Logs</a><a href=/device>Device</a>"
         "<form method=post action=/logout><button>Log out</button></form></nav>";
}

std::string line(const char *kind, const std::string &text) {
  return text.empty() ? "" : std::string("<p class=") + kind + " role=status>" + escape_html(text) + "</p>";
}

std::string lines(const Notice &notice) { return line("error", notice.error) + line("done", notice.done); }

std::string hint(const char *text) { return text == nullptr ? "" : std::string("<small>") + text + "</small>"; }

// A labelled input; attributes go into the tag as they are.
std::string input(const char *name, const char *label, const std::string &value, const std::string &attributes,
                  const char *help = nullptr) {
  return std::string("<label for=") + name + ">" + label + "</label><input id=" + name + " name=" + name +
         " value=\"" + escape_html(value) + "\" " + attributes + ">" + hint(help);
}

const char PLAIN[] = "autocapitalize=none autocorrect=off spellcheck=false autocomplete=off";

std::string effort_select(const std::string &chosen) {
  std::string out = "<label for=reasoning_effort>Reasoning effort</label><select id=reasoning_effort "
                    "name=reasoning_effort>";
  for (const char *effort : {"", "minimal", "low", "medium", "high", "xhigh"}) {
    out += std::string("<option value=\"") + effort + "\"" + (chosen == effort ? " selected" : "") + ">" +
           (effort[0] == '\0' ? "server's default" : effort) + "</option>";
  }
  return out + "</select>" + hint("Only some models take this.");
}

std::string server_fields(const Settings &settings, bool key_set) {
  std::string out = "<fieldset><legend>Server</legend>";
  out += input("server", "Address", settings.server, std::string(PLAIN) + " required",
               "ws://host:8000/modelship/v1 or wss://api.openai.com/v1");
  out += input("model", "Model", settings.model, std::string(PLAIN) + " required");
  // new-password keeps the browser from filling the page's password in here
  out += input("api_key", "API key", "", "type=password autocomplete=new-password",
               key_set ? "A key is stored. Leave this empty to keep it." : "No key is stored.");
  if (key_set)
    out += "<label><input type=checkbox name=remove_key value=1>Remove the key</label>";
  if (settings.server.rfind("ws://", 0) == 0 && key_set)
    out += "<p class=warn>ws:// is not encrypted: others on the network can read the key.</p>";
  return out + "</fieldset>";
}

std::string assistant_fields(const Settings &settings) {
  std::string speed;
  if (settings.speed > 0) {
    char text[16];
    std::snprintf(text, sizeof(text), "%.2f", static_cast<double>(settings.speed));
    speed = text;
  }
  const std::string tokens = settings.max_output_tokens > 0 ? std::to_string(settings.max_output_tokens) : "";
  std::string out = "<fieldset><legend>Assistant</legend><label for=instructions>System prompt</label>"
                    "<textarea id=instructions name=instructions rows=9>\n" +
                    escape_html(settings.instructions) + "</textarea><small id=count></small>" +
                    hint("Leave empty for the server's own prompt.");
  out += input("voice", "Voice", settings.voice, PLAIN, "A name the server knows. Empty: the server's default.");
  out += "<details><summary>Advanced</summary>";
  out += input("transcription_model", "Transcription model", settings.transcription_model, PLAIN,
               "Writes out what you said. OpenAI needs it for a language.");
  out += input("language", "Language", settings.language, PLAIN, "Of what you say, such as en.");
  out += input("speed", "Speaking speed", speed, "inputmode=decimal", "0.25 to 1.5");
  out += input("max_output_tokens", "Longest answer, in tokens", tokens, "inputmode=numeric", "1 to 4096");
  return out + effort_select(settings.reasoning_effort) + "</details></fieldset>";
}

// Counts the prompt as it is stored: in bytes.
std::string counter_script() {
  return "<script>const t=document.getElementById('instructions'),c=document.getElementById('count');"
         "const f=()=>{const n=new TextEncoder().encode(t.value).length;c.textContent=n+' of " +
         std::to_string(INSTRUCTIONS_BYTES) + " bytes'};t.addEventListener('input',f);f()</script>";
}

std::string password_input(const char *name, const char *label, const char *kind) {
  return input(name, label, "", std::string("type=password required autocomplete=") + kind);
}

}  // namespace

std::string setup_page(const Notice &notice) {
  return page(lines(notice) +
              "<p>Choose a password for this page.</p><form method=post action=/setup>" +
              password_input("password", "Password", "new-password") +
              password_input("repeat", "The same again", "new-password") +
              hint(("At least " + std::to_string(PASSWORD_MIN) + " characters.").c_str()) +
              "<button>Set password</button></form>");
}

std::string login_page(const Notice &notice) {
  return page(lines(notice) + "<form method=post action=/login>" +
              password_input("password", "Password", "current-password") + "<button>Log in</button></form>");
}

std::string settings_page(const Settings &settings, bool key_set, const std::string &problem, const Notice &notice) {
  return page(nav() + lines(notice) + (problem.empty() ? "" : line("warn", "The last question failed: " + problem)) +
              "<form method=post action=/save>" + server_fields(settings, key_set) + assistant_fields(settings) +
              "<button>Save</button></form>" + counter_script());
}

std::string device_page(const Firmware &firmware, const Notice &notice) {
  return page(nav() + lines(notice) + "<p>Firmware " + escape_html(firmware.version) + ", built " +
              escape_html(firmware.built) + "</p><form method=post action=/password><fieldset><legend>Password</legend>" +
              password_input("current", "Current password", "current-password") +
              password_input("password", "New password", "new-password") +
              password_input("repeat", "The same again", "new-password") +
              hint(("At least " + std::to_string(PASSWORD_MIN) + " characters.").c_str()) +
              "<button>Change password</button></fieldset></form>");
}

std::string logs_head() {
  return head() + nav() + "<p><a href=/logs>Refresh</a>. Cleared when the device restarts.</p>";
}

std::string logs_line(const LogLine &line) {
  char time[64];
  std::snprintf(time, sizeof(time), "<time data-ms=%lu>+%.1f s</time>", static_cast<unsigned long>(line.ms),
                line.ms / 1000.0);
  return "<p class=\"log l" + std::to_string(line.level) + "\">" + time + escape_html(line.text) + "</p>";
}

std::string logs_tail(uint32_t now_ms) {
  return "<p><a href=/logs>Refresh</a></p><script>const now=" + std::to_string(now_ms) +
         ";for(const t of document.querySelectorAll('time'))"
         "t.textContent=new Date(Date.now()-((now-t.dataset.ms)>>>0)).toLocaleTimeString();"
         "scrollTo(0,document.body.scrollHeight)</script>" +
         END;
}

}  // namespace admin
