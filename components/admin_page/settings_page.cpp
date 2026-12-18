#include "settings_page.h"

#include <cstdio>
#include <iterator>

#include "settings_form.h"
#include "styles.h"

namespace admin {

using ::realtime::Settings;

namespace {

// both are the server's to do; the first is what choose_turn_detection() picks
static constexpr Choice TURN_DETECTIONS[] = {
    {"semantic_vad", "it judges you have finished"}, {"server_vad", "you pause for a set time"}};
static constexpr Choice EAGERNESSES[] = {
    {"", "server's default"}, {"low", "low: waits longest"}, {"medium", "medium"}, {"high", "high: answers soonest"},
    {"auto", "auto"}};

// the first is what a device sends when nothing is chosen
static constexpr Choice MIC_AUDIO[] = {{"converted", "converted to 24 kHz"}, {"raw", "raw, at the microphone's rate"}};

static constexpr Choice EFFORTS[] = {{"", "server's default"}, {"minimal", "minimal"}, {"low", "low"},
                                     {"medium", "medium"},     {"high", "high"},       {"xhigh", "xhigh"}};

void server_fields(PageWriter &out, const Settings &settings, bool key_set) {
  out.raw("<fieldset><legend>Server</legend>");
  input(out, "server", "Address", settings.server, NAME_FIELD, "ws://host:8000/modelship/v1 or wss://api.openai.com/v1");
  input(out, "model", "Model", settings.model, NAME_FIELD);
  input(out, "voice", "Voice", settings.voice, NAME_FIELD, "A name the server knows. Empty: the server's default.");
  // new-password keeps the browser from filling the page's password in here
  password_input(out, "api_key", "API key", "class=m autocomplete=new-password");
  hint(out, key_set ? "A key is stored. Leave this empty to keep it." : "No key is stored.");
  if (key_set)
    out.raw("<label><input type=checkbox name=remove_key value=1>Remove the key</label>");
  if (settings.server.rfind("ws://", 0) == 0 && key_set)
    paragraph(out, "warn", "ws:// is not encrypted: others on the network can read the key.");
  out.raw("</fieldset>");
}

void prompt_field(PageWriter &out, const Settings &settings) {
  out.raw("<label for=instructions>System prompt</label>"
          "<textarea id=instructions name=instructions rows=9>\n")  // a first newline in a textarea is not its text
      .text(settings.instructions)
      .raw("</textarea><small>")
      .number(settings.instructions.size())
      .raw(" of ")
      .number(INSTRUCTIONS_BYTES)
      .raw(" bytes. Leave empty for the server's own prompt.</small>");
}

// nothing on a board that recognises none
void wake_fields(PageWriter &out, const WakeWords &wake_words, const Behaviour &behaviour) {
  if (wake_words.empty())
    return;
  out.raw("<fieldset><legend>Wake word</legend>");
  select_input(out, "wake_word", "Say", wake_words.data(), wake_words.size(), behaviour.wake_word);
  select_input(out, "wake_sensitivity", "Sensitivity", SENSITIVITIES, std::size(SENSITIVITIES), behaviour.sensitivity);
  hint(out, "More sensitive misses you less, and wakes by mistake more.");
  out.raw("</fieldset>");
}

void conversation_fields(PageWriter &out, const Behaviour &behaviour) {
  out.raw("<fieldset><legend>Conversation</legend>");
  select_input(out, "follow_up", "Listen again after a reply", FOLLOW_UPS, std::size(FOLLOW_UPS), behaviour.follow_up);
  hint(out, "Without the wake word: 8 seconds after a question, 4 otherwise.");
  select_input(out, "memory", "Remember the conversation for", MEMORIES, std::size(MEMORIES), behaviour.memory);
  hint(out, "After the last reply. Anyone who wakes it meanwhile joins in. Longer ones cost more per reply.");
  out.raw("</fieldset>");
}

void turn_fields(PageWriter &out, const Settings &settings) {
  const auto number = [](int value) { return value > 0 ? std::to_string(value) : std::string(); };
  char threshold[16] = "";
  if (settings.vad_threshold > 0)
    std::snprintf(threshold, sizeof(threshold), "%.2f", static_cast<double>(settings.vad_threshold));
  out.raw("<fieldset><legend>Taking turns</legend>");
  select_input(out, "turn_detection", "Your turn ends when", TURN_DETECTIONS, std::size(TURN_DETECTIONS),
               settings.turn_detection);
  // the style shows the fields of the choice made, with no script
  out.raw("<div class=judged>");
  select_input(out, "eagerness", "Eagerness", EAGERNESSES, std::size(EAGERNESSES), settings.eagerness);
  hint(out, "How long it waits when you sound unfinished.");
  out.raw("</div><div class=paused>");
  // the placeholders are the server's defaults, modelship's and OpenAI's alike, which an empty field leaves in place
  input(out, "silence_duration_ms", "Length of the pause, in ms", number(settings.silence_duration_ms),
        "class=m inputmode=numeric placeholder=500",
        "100 to 10000. Shorter answers sooner but may cut you off mid-sentence; longer suits slow speakers. "
        "Empty: the server's default, 500.");
  input(out, "vad_threshold", "Speech threshold", threshold, "class=m inputmode=decimal placeholder=0.5",
        "0.05 to 1. Raise it if noise or a TV starts turns; lower it if quiet speech is missed. "
        "Empty: the server's default, 0.5.");
  input(out, "prefix_padding_ms", "Audio kept before speech, in ms", number(settings.prefix_padding_ms),
        "class=m inputmode=numeric placeholder=300",
        "1 to 5000. Audio kept from before your speech was heard: raise it if your first word is cut off. "
        "Empty: the server's default, 300.");
  out.raw("</div></fieldset>");
}

void advanced_fields(PageWriter &out, const Settings &settings) {
  char speed[16] = "";
  if (settings.speed > 0)
    std::snprintf(speed, sizeof(speed), "%.2f", static_cast<double>(settings.speed));
  const std::string tokens = settings.max_output_tokens > 0 ? std::to_string(settings.max_output_tokens) : "";
  out.raw("<details><summary>Advanced</summary>");
  prompt_field(out, settings);
  select_input(out, "mic_audio", "Audio sent to the server", MIC_AUDIO, std::size(MIC_AUDIO), settings.mic_audio);
  hint(out, "OpenAI takes only 24 kHz.");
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

void settings_page(PageWriter &out, const DeviceInfo &info, const Settings &settings, const Behaviour &behaviour,
                   bool key_set, const std::string &problem, const Notice &notice) {
  begin_page(out, info, "Settings", styles::SETTINGS);
  page_header(out, info, Section::SETTINGS);
  notices(out, notice);
  paragraph(out, "warn", problem.empty() ? "" : "The last question failed: " + problem);
  out.raw("<form method=post action=/save>");
  server_fields(out, settings, key_set);
  wake_fields(out, info.wake_words, behaviour);
  conversation_fields(out, behaviour);
  turn_fields(out, settings);
  advanced_fields(out, settings);
  out.raw("<div class=act><button>Save</button></div></form>");
  end_page(out, info);
}

}  // namespace admin
