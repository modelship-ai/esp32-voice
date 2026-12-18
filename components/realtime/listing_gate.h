#pragma once

// Whether a new connection may send yet. A server that lists MCP tools as its session opens answers a turn that
// ends before the listing is done without them, so the device holds its audio until the server's
// mcp_list_tools events say the listing ended. A server that lists nothing sends no such event, and is waited for
// a moment after session.created only. The receiving task reports what the server sends; the sending task asks.
// Plain C++, so it can be tested on a computer.

#include <atomic>
#include <cstdint>

namespace realtime {

class ListingGate {
 public:
  enum class Wait : uint8_t {
    WAITING,  // not yet
    LISTED,   // every listing the server began has ended, whether it completed or failed
    NONE,     // the server began no listing
    GAVE_UP,  // too long since the connection was asked for: the audio goes without the tools
  };

  // How long after session.created a listing may still be announced; the server sends it right after.
  static constexpr uint32_t ANNOUNCE_MS = 250;
  // How long after the connection was asked for the audio is held at most: the microphone's buffer holds 18 s.
  static constexpr uint32_t GIVE_UP_MS = 3000;

  // Sending task: a connection was asked for.
  void begin(uint32_t now_ms) {
    this->began_ms_ = now_ms;
    this->created_ = false;
    this->listings_ = this->ended_ = 0;
    this->wait_ = Wait::WAITING;
  }

  // Receiving task: the server's events.
  void session_created(uint32_t now_ms) {
    this->created_ms_ = now_ms;
    this->created_ = true;
  }
  void listing_began() { this->listings_++; }
  void listing_ended() { this->ended_++; }

  // Sending task: whether audio may go. Once it may, it may for the connection's life.
  Wait check(uint32_t now_ms) {
    if (this->wait_ != Wait::WAITING)
      return this->wait_;
    const uint32_t listings = this->listings_;
    if (listings > 0 && this->ended_ >= listings)
      this->wait_ = Wait::LISTED;
    else if (listings == 0 && this->created_ && now_ms - this->created_ms_ >= ANNOUNCE_MS)
      this->wait_ = Wait::NONE;
    else if (now_ms - this->began_ms_ >= GIVE_UP_MS)
      this->wait_ = Wait::GAVE_UP;
    return this->wait_;
  }

  // Sending task: how long the connection has been waited for.
  uint32_t waited_ms(uint32_t now_ms) const { return now_ms - this->began_ms_; }

 private:
  uint32_t began_ms_{0};                  // the sending task's
  Wait wait_{Wait::WAITING};              // the sending task's
  std::atomic<uint32_t> created_ms_{0};   // the receiving task's, from here
  std::atomic<bool> created_{false};
  std::atomic<uint32_t> listings_{0};
  std::atomic<uint32_t> ended_{0};
};

}  // namespace realtime
