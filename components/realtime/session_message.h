#pragma once

// What a connection is opened with, made from the settings. Plain C++, so it can be tested on a computer.

#include <cstdint>
#include <string>

#include "settings.h"

namespace realtime {

// Everything a connection needs.
struct Target {
  std::string url;
  std::string headers;  // of the opening request; holds the API key
  std::string session_update;
  uint32_t input_rate;  // of the microphone's audio, as the session.update declares it
};

// mic_rate is the rate of the microphone's audio, here and below.
Target make_target(const Settings &settings, uint32_t mic_rate);
// The rate that audio is sent at.
uint32_t input_rate(const Settings &settings, uint32_t mic_rate);
// The WebSocket address: the settings' server and model.
std::string connect_url(const Settings &settings);
// The opening request's headers: the API key, if there is one.
std::string request_headers(const Settings &settings);
// The session.update event: PCM16 in at input_rate() and out at REPLY_RATE, and what the settings choose.
std::string session_update(const Settings &settings, uint32_t mic_rate);

// The events the device sends in a running session. Each carries DEVICE_EVENT_ID, which a server's error about it
// quotes, so that such an error ends nothing.
static constexpr const char *DEVICE_EVENT_ID = "device";
// Drops audio appended and not yet taken as a turn.
std::string clear_message();
// Stops the response being made.
std::string cancel_message();
// Ends the turn with the audio the server holds, which server turn detection has not ended.
std::string commit_message();
// Asks for the answer to a turn the device ended.
std::string response_message();
// The text of the user message answer_now_message adds: the API's own term, the same in any conversation's language.
static constexpr const char *ANSWER_NOW = "{\"tool_choice\": \"none\"}";
// Adds a user message ANSWER_NOW to the conversation. Sent before response_without_tools_message: a server that drops
// the tools for tool_choice "none" leaves the earlier calls in the prompt, and a model whose prompt ends with their
// results writes its next call as text.
std::string answer_now_message();
// Asks for a response in which the model may call no tool, tool_choice "none".
std::string response_without_tools_message();
// Tells the server that only the first audio_end_ms of a spoken message was heard.
std::string truncate_message(const std::string &item_id, uint32_t audio_end_ms);

}  // namespace realtime
