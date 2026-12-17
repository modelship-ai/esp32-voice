#include "session_message.h"

#include <cstdio>

#include "event.h"

namespace realtime {

namespace {

std::string quoted(const std::string &value) {
  std::string out = "\"";
  for (const char c : value) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char escape[8];
      std::snprintf(escape, sizeof(escape), "\\u%04x", c);
      out += escape;
    } else {
      out += c;  // UTF-8 goes as it is
    }
  }
  return out + '"';
}

// A JSON object that leaves out what was not chosen.
class Object {
 public:
  Object &value(const char *key, const std::string &json) {
    if (!json.empty()) {
      this->body_ += this->body_.empty() ? "\"" : ",\"";
      this->body_ += key;
      this->body_ += "\":" + json;
    }
    return *this;
  }
  Object &text(const char *key, const std::string &text) {
    return this->value(key, text.empty() ? "" : quoted(text));
  }
  // The object, or nothing when it holds nothing.
  std::string json() const { return this->body_.empty() ? "" : "{" + this->body_ + "}"; }

 private:
  std::string body_;
};

std::string decimal(float value) {
  char out[16];
  std::snprintf(out, sizeof(out), "%.2f", static_cast<double>(value));
  return out;
}

std::string percent_encoded(const std::string &value) {
  static const char HEX[] = "0123456789ABCDEF";
  std::string out;
  for (const char c : value) {
    const auto byte = static_cast<unsigned char>(c);
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~') {
      out += c;
    } else {
      out += '%';
      out += HEX[byte >> 4];
      out += HEX[byte & 0xf];
    }
  }
  return out;
}

// An event of the device's, with rest added to it.
Object device_event(const char *type) {
  Object event;
  event.text("type", type).text("event_id", DEVICE_EVENT_ID);
  return event;
}

std::string pcm_format(uint32_t rate) {
  return "{\"type\":\"audio/pcm\",\"rate\":" + std::to_string(rate) + "}";
}

// The turn detection chosen, with the fields of its kind; nothing when none is.
std::string turn_detection(const Settings &settings) {
  if (settings.turn_detection.empty())
    return "";
  Object chosen;
  chosen.text("type", settings.turn_detection);
  if (settings.turn_detection == "semantic_vad") {
    chosen.text("eagerness", settings.eagerness);
  } else {
    chosen.value("threshold", settings.vad_threshold > 0 ? decimal(settings.vad_threshold) : "");
    chosen.value("silence_duration_ms",
                 settings.silence_duration_ms > 0 ? std::to_string(settings.silence_duration_ms) : "");
    chosen.value("prefix_padding_ms",
                 settings.prefix_padding_ms > 0 ? std::to_string(settings.prefix_padding_ms) : "");
  }
  return chosen.json();
}

}  // namespace

std::string connect_url(const Settings &settings) {
  std::string url = settings.server;
  if (!url.empty() && url.back() == '/')
    url.pop_back();
  return url + "/realtime?model=" + percent_encoded(settings.model);
}

std::string request_headers(const Settings &settings) {
  if (settings.api_key.empty())
    return "";
  for (const char c : settings.api_key) {
    if (c <= 0x20 || c >= 0x7f)
      return "";  // not a key: a line break here would add a header of its own
  }
  return "Authorization: Bearer " + settings.api_key + "\r\n";
}

Target make_target(const Settings &settings, uint32_t mic_rate) {
  return {connect_url(settings), request_headers(settings), session_update(settings, mic_rate),
          input_rate(settings, mic_rate)};
}

uint32_t input_rate(const Settings &settings, uint32_t mic_rate) {
  return settings.mic_audio == "raw" ? mic_rate : REPLY_RATE;
}

std::string session_update(const Settings &settings, uint32_t mic_rate) {
  Object input, output, audio, session;
  input.value("format", pcm_format(input_rate(settings, mic_rate)));
  input.value("transcription",
              Object().text("model", settings.transcription_model).text("language", settings.language).json());
  input.value("turn_detection", turn_detection(settings));
  output.value("format", pcm_format(REPLY_RATE)).text("voice", settings.voice);
  output.value("speed", settings.speed > 0 ? decimal(settings.speed) : "");
  audio.value("input", input.json()).value("output", output.json());
  session.text("type", "realtime").text("instructions", settings.instructions);
  session.value("max_output_tokens",
                settings.max_output_tokens > 0 ? std::to_string(settings.max_output_tokens) : "");
  session.value("reasoning", Object().text("effort", settings.reasoning_effort).json());
  session.value("audio", audio.json());
  return Object().text("type", "session.update").value("session", session.json()).json();
}

std::string clear_message() { return device_event("input_audio_buffer.clear").json(); }

std::string cancel_message() { return device_event("response.cancel").json(); }

std::string commit_message() { return device_event("input_audio_buffer.commit").json(); }

std::string response_message() { return device_event("response.create").json(); }

std::string answer_now_message() {
  const std::string content = "[" + Object().text("type", "input_text").text("text", ANSWER_NOW).json() + "]";
  const std::string item = Object().text("type", "message").text("role", "user").value("content", content).json();
  return device_event("conversation.item.create").value("item", item).json();
}

std::string response_without_tools_message() {
  return device_event("response.create").value("response", Object().text("tool_choice", "none").json()).json();
}

std::string truncate_message(const std::string &item_id, uint32_t audio_end_ms) {
  return device_event("conversation.item.truncate")
      .text("item_id", item_id)
      .value("content_index", "0")
      .value("audio_end_ms", std::to_string(audio_end_ms))
      .json();
}

}  // namespace realtime
