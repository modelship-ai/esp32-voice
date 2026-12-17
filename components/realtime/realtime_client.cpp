#include "realtime_client.h"

#include <esp_log.h>

#include "clock.h"

namespace realtime {

static const char *const TAG = "realtime.client";

bool Client::setup(uint32_t mic_rate) {
  this->lock_ = xSemaphoreCreateMutex();
  if (this->lock_ == nullptr || !this->connection_.setup(this) || !this->uplink_.setup(mic_rate) ||
      !this->downlink_.setup())
    return false;
  return xTaskCreate(&Client::task, "rt_client", 8192, this, 5, nullptr) == pdPASS;
}

// What a new turn starts with: nothing polled, nothing counted, and the microphone's audio from here.
void Client::start_turn() {
  this->connection_.reset_oversize();
  this->downlink_.start_turn();
  this->uplink_.start_turn();
  this->turns_.advance();
}

void Client::connect(const Target &target) {
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  this->next_target_ = target;
  xSemaphoreGive(this->lock_);
  this->uplink_.drop_events();
  this->start_turn();
  this->connection_.restart_quiet();
  this->wanted_ = ++this->connections_;
}

void Client::next_turn() {
  this->clear_input();  // what was sent after the last turn's end is no part of this one
  this->start_turn();
}

void Client::commit_turn() {
  this->turns_.heard();
  this->uplink_.queue_event(commit_message());
  this->uplink_.queue_event(response_message());
}

void Client::continue_turn() {
  this->turns_.chain();
  this->uplink_.queue_event(response_message());
}

void Client::continue_turn_without_tools() {
  this->turns_.chain();
  this->uplink_.queue_event(answer_now_message());
  this->uplink_.queue_event(response_without_tools_message());
}

void Client::interrupt(uint32_t played_bytes, bool complete) {
  const std::string truncation = this->downlink_.truncate_after(played_bytes);
  this->turns_.advance();  // from here the response is no turn's, so the rest of it is dropped
  if (!complete)
    this->uplink_.queue_event(cancel_message());
  if (!truncation.empty())
    this->uplink_.queue_event(truncation);
}

void Client::clear_input() { this->uplink_.queue_event(clear_message()); }

Stats Client::stats() const {
  return {this->uplink_.sent_bytes(), this->uplink_.dropped_bytes(), this->connection_.oversize(),
          this->uplink_.convert_ms(), this->downlink_.reply_bytes()};
}

void Client::on_open() { this->downlink_.report(EventKind::CONNECTED); }

void Client::on_closed(const char *why) { this->downlink_.report(EventKind::DISCONNECTED, why); }

void Client::on_message(char *message) { this->downlink_.take(message); }

// Closes the connection there is and opens the one numbered connection, if that is not 0.
void Client::switch_to(uint32_t connection) {
  this->connection_.close();  // what it still reports carries the old number
  this->current_ = connection;
  if (connection == 0) {
    this->uplink_.drop_events();
    return;
  }
  this->listing_.begin(now_ms());
  this->listing_logged_ = false;
  xSemaphoreTake(this->lock_, portMAX_DELAY);
  this->target_ = this->next_target_;
  xSemaphoreGive(this->lock_);
  this->uplink_.new_connection(this->target_.input_rate);
  ESP_LOGI(TAG, "Sending the microphone's audio at %u Hz", static_cast<unsigned>(this->target_.input_rate));
  this->connection_.open(this->target_);
}

bool Client::tools_listed() {
  const uint32_t now = now_ms();
  const ListingGate::Wait wait = this->listing_.check(now);
  if (wait == ListingGate::Wait::WAITING)
    return false;
  if (!this->listing_logged_) {
    static const char *const HOW[] = {"", "the server listed its tools", "the server lists no tools",
                                      "gave up waiting for the server's tools"};
    ESP_LOGI(TAG, "Sending after %u ms: %s", static_cast<unsigned>(this->listing_.waited_ms(now)),
             HOW[static_cast<uint8_t>(wait)]);
    this->listing_logged_ = true;
  }
  return true;
}

void Client::task(void *arg) {
  auto *self = static_cast<Client *>(arg);
  while (true) {
    const uint32_t wanted = self->wanted_;
    if (wanted != self->current_)
      self->switch_to(wanted);
    else if (self->connection_.connected())
      self->uplink_.send_next(self->connection_, self->target_.session_update, self->tools_listed());
    // catch up without pausing while more than a chunk waits
    vTaskDelay(self->connection_.connected() && self->uplink_.behind() ? 1 : pdMS_TO_TICKS(10));
  }
}

}  // namespace realtime
