#include "session_message.h"

#include <cstdio>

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

Target make_target(const Settings &settings, uint32_t rate) {
  return {connect_url(settings), request_headers(settings), session_update(settings, rate)};
}

std::string session_update(const Settings &settings, uint32_t rate) {
  const std::string format = "{\"type\":\"audio/pcm\",\"rate\":" + std::to_string(rate) + "}";
  Object input, output, audio, session;
  input.value("format", format);
  input.value("transcription",
              Object().text("model", settings.transcription_model).text("language", settings.language).json());
  output.value("format", format).text("voice", settings.voice);
  output.value("speed", settings.speed > 0 ? decimal(settings.speed) : "");
  audio.value("input", input.json()).value("output", output.json());
  session.text("type", "realtime").text("instructions", settings.instructions);
  session.value("max_output_tokens",
                settings.max_output_tokens > 0 ? std::to_string(settings.max_output_tokens) : "");
  session.value("reasoning", Object().text("effort", settings.reasoning_effort).json());
  session.value("audio", audio.json());
  return Object().text("type", "session.update").value("session", session.json()).json();
}

}  // namespace realtime
