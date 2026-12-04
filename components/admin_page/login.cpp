#include "login.h"

namespace admin {

int64_t Login::wait_ms(int64_t now) const { return now < this->blocked_until_ ? this->blocked_until_ - now : 0; }

void Login::failed(int64_t now) {
  // 1, 2, 4 … seconds
  int64_t wait = this->failures_ < 6 ? 1000LL << this->failures_ : LONGEST_WAIT_MS;
  this->failures_++;
  this->blocked_until_ = now + wait;
}

void Login::succeeded(const std::string &token, int64_t now) {
  this->token_ = token;
  this->used_at_ = now;
  this->failures_ = 0;
  this->blocked_until_ = 0;
}

bool Login::authorised(const std::string &token, int64_t now) {
  if (this->token_.empty() || token != this->token_)
    return false;
  if (now - this->used_at_ > IDLE_MS) {
    this->end();
    return false;
  }
  this->used_at_ = now;
  return true;
}

void Login::end() { this->token_.clear(); }

}  // namespace admin
