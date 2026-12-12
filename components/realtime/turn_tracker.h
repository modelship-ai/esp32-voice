#pragma once

// Whose turn it is, and whose the response being received. A response belongs to the turn whose audio ended
// before it began, so what an interrupted turn's response still sends is no one's. The owner counts the turns;
// the receiving task reports the server's side. Plain C++.

#include <atomic>
#include <cstdint>

namespace realtime {

class TurnTracker {
 public:
  // Owner: starts a turn, or abandons the current one's response.
  void advance() {
    this->turn_++;
    this->chained_ = false;
  }
  uint32_t turn() const { return this->turn_.load(); }

  // Owner: the turn's next response is asked for after tool calls: it goes on with the reply of the one before.
  void chain() { this->chained_ = true; }
  bool chained() const { return this->chained_.load(); }

  // The current turn's audio has ended: a response that begins now is its answer.
  void heard() { this->heard_ = this->turn_.load(); }
  // Receiving task: whether a response beginning now would be the current turn's.
  bool awaiting() const { return this->heard_.load() == this->turn_.load(); }
  // Receiving task: a response began. What the reader needs of it is to be set up first.
  void begin_response() { this->response_ = this->heard_.load(); }
  // The turn of the response last begun.
  uint32_t response_turn() const { return this->response_.load(); }
  // Whether that response is the current turn's.
  bool answering() const { return this->response_.load() == this->turn_.load(); }

 private:
  std::atomic<uint32_t> turn_{0};
  std::atomic<uint32_t> heard_{0};
  std::atomic<uint32_t> response_{0};
  std::atomic<bool> chained_{false};
};

}  // namespace realtime
