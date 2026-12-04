#pragma once

// One WebSocket to a server at a time: opening and closing it, sending text, and putting the server's messages
// back together. Plain ESP-IDF. open, close and send belong to one task; the listener is called on the
// WebSocket's own.

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <esp_websocket_client.h>

#include "session_message.h"

namespace realtime {

class Connection {
 public:
  class Listener {
   public:
    virtual void on_open() = 0;
    // why: what the transport reported, for the log. Also when open() could not start.
    virtual void on_closed(const char *why) = 0;
    // One whole message, which may be written over.
    virtual void on_message(char *message) = 0;
  };

  // Allocates the buffer. False when memory runs out.
  bool setup(Listener *listener);
  // Opens a connection to target, which must outlive it.
  void open(const Target &target);
  // Closes it, if there is one. Its listener is not called again.
  void close();
  // False unless all of text went out.
  bool send(const char *text, size_t len);
  bool connected() const { return this->connected_; }

  // From any task: how long since anything, a pong included, came from the server, and a start for that count.
  uint32_t quiet_ms() const;
  void restart_quiet();
  // From any task: the messages too large to take since the count was reset.
  uint32_t oversize() const { return this->oversize_; }
  void reset_oversize() { this->oversize_ = 0; }

 private:
  static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data);
  void on_data(const esp_websocket_event_data_t *data);

  Listener *listener_{nullptr};
  esp_websocket_client_handle_t ws_{nullptr};
  char *message_{nullptr};  // the message being received
  std::atomic<bool> connected_{false};
  std::atomic<uint32_t> heard_at_ms_{0};
  std::atomic<uint32_t> oversize_{0};
  std::atomic<int> close_code_{0};  // from the server's close frame, 0 for none
};

}  // namespace realtime
