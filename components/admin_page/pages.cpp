#include "pages.h"

#include <cstdio>

#include "form.h"
#include "settings_form.h"

namespace admin {

using ::realtime::Settings;

// The way between the pages of someone who is logged in.
std::string nav() {
  return "<nav><a href=/>Settings</a><a href=/wifi>Wi-Fi</a><a href=/logs>Logs</a><a href=/device>Device</a>"
         "<form method=post action=/logout><button>Log out</button></form></nav>";
}

namespace {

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
  return page_head() + nav() + "<p><a href=/logs>Refresh</a>. Cleared when the device restarts.</p>";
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
         PAGE_END;
}

}  // namespace admin
