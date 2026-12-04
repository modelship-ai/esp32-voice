#include "settings_page.h"

#include <cstdio>
#include <iterator>

#include "settings_form.h"
#include "styles.h"

namespace admin {

using ::realtime::Settings;

namespace {

static constexpr Choice EFFORTS[] = {{"", "server's default"}, {"minimal", "minimal"}, {"low", "low"},
                                     {"medium", "medium"},     {"high", "high"},       {"xhigh", "xhigh"}};

void server_fields(PageWriter &out, const Settings &settings, bool key_set) {
  out.raw("<fieldset><legend>Server</legend>");
  input(out, "server", "Address", settings.server, NAME_FIELD, "ws://host:8000/modelship/v1 or wss://api.openai.com/v1");
  input(out, "model", "Model", settings.model, NAME_FIELD);
  // new-password keeps the browser from filling the page's password in here
  password_input(out, "api_key", "API key", "class=m autocomplete=new-password");
  hint(out, key_set ? "A key is stored. Leave this empty to keep it." : "No key is stored.");
  if (key_set)
    out.raw("<label><input type=checkbox name=remove_key value=1>Remove the key</label>");
  if (settings.server.rfind("ws://", 0) == 0 && key_set)
    paragraph(out, "warn", "ws:// is not encrypted: others on the network can read the key.");
  out.raw("</fieldset>");
}

void assistant_fields(PageWriter &out, const Settings &settings) {
  out.raw("<fieldset><legend>Assistant</legend><label for=instructions>System prompt</label>"
          "<textarea id=instructions name=instructions rows=9>\n")  // a first newline in a textarea is not its text
      .text(settings.instructions)
      .raw("</textarea><small>")
      .number(settings.instructions.size())
      .raw(" of ")
      .number(INSTRUCTIONS_BYTES)
      .raw(" bytes. Leave empty for the server's own prompt.</small>");
  input(out, "voice", "Voice", settings.voice, NAME_FIELD, "A name the server knows. Empty: the server's default.");
  out.raw("</fieldset>");
}

void wake_fields(PageWriter &out, const WakeSettings &wake) {
  out.raw("<fieldset><legend>Wake word</legend>");
  select_input(out, "wake_word", "Say", WAKE_WORDS, std::size(WAKE_WORDS), wake.word);
  select_input(out, "wake_sensitivity", "Sensitivity", SENSITIVITIES, std::size(SENSITIVITIES), wake.sensitivity);
  hint(out, "More sensitive misses you less, and wakes by mistake more.");
  out.raw("</fieldset>");
}

void advanced_fields(PageWriter &out, const Settings &settings) {
  char speed[16] = "";
  if (settings.speed > 0)
    std::snprintf(speed, sizeof(speed), "%.2f", static_cast<double>(settings.speed));
  const std::string tokens = settings.max_output_tokens > 0 ? std::to_string(settings.max_output_tokens) : "";
  out.raw("<details><summary>Advanced</summary>");
  input(out, "transcription_model", "Transcription model", settings.transcription_model, NAME_FIELD,
        "Writes out what you said. OpenAI needs it for a language.");
  input(out, "language", "Language", settings.language, NAME_FIELD, "Of what you say, such as en.");
  input(out, "speed", "Speaking speed", speed, "class=m inputmode=decimal", "0.25 to 1.5");
  input(out, "max_output_tokens", "Longest answer, in tokens", tokens, "class=m inputmode=numeric", "1 to 4096");
  select_input(out, "reasoning_effort", "Reasoning effort", EFFORTS, std::size(EFFORTS), settings.reasoning_effort);
  hint(out, "Only some models take this.");
  out.raw("</details>");
}

}  // namespace

void settings_page(PageWriter &out, const DeviceInfo &info, const Settings &settings, const WakeSettings &wake,
                   bool key_set, const std::string &problem, const Notice &notice) {
  begin_page(out, "Settings", styles::SETTINGS);
  page_header(out, info, Section::SETTINGS);
  notices(out, notice);
  paragraph(out, "warn", problem.empty() ? "" : "The last question failed: " + problem);
  out.raw("<form method=post action=/save>");
  server_fields(out, settings, key_set);
  assistant_fields(out, settings);
  wake_fields(out, wake);
  advanced_fields(out, settings);
  out.raw("<div class=act><button>Save</button></div></form>");
  end_page(out, info);
}

}  // namespace admin
