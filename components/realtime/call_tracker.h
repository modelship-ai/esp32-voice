#pragma once

// The tool calls of a response, which the server runs once the response is done: how many it holds and how many
// have ended, whichever the device hears of first. A call is told from an earlier response's by its item id, since
// the server runs an interrupted response's calls to their end. The receiving task's only. Plain C++.

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace realtime {

class CallTracker {
 public:
  // A response began: the calls of an earlier one no longer count.
  void begin() {
    this->expected_ = this->finished_ = 0;
    this->running_.clear();
  }
  // The response has written a call: its end is one to count.
  void announced(const std::string &item_id) { this->running_.push_back(item_id); }
  // The response is done and holds calls tool calls. True when all of them have ended already.
  bool responded(uint32_t calls) {
    this->expected_ = calls;
    return this->all_ended();
  }
  // A call ended, completed or failed. True when it was the last of the response's.
  bool ended(const std::string &item_id) {
    const auto call = std::find(this->running_.begin(), this->running_.end(), item_id);
    if (call == this->running_.end())
      return false;  // an earlier response's
    this->running_.erase(call);
    this->finished_++;
    return this->all_ended();
  }

 private:
  // Whether the response's calls are all over; the next response starts from none.
  bool all_ended() {
    if (this->expected_ == 0 || this->finished_ < this->expected_)
      return false;
    this->begin();
    return true;
  }

  uint32_t expected_{0};
  uint32_t finished_{0};
  std::vector<std::string> running_;  // the item ids of the calls announced and not ended
};

}  // namespace realtime
