#pragma once

// A name server for the hotspot that answers every name with the device's own address, so that a phone's check
// for internet access lands on the device. Plain ESP-IDF.

#include <atomic>
#include <cstdint>

namespace admin {

// Starts a task that answers on address while up is true. up and address must outlive it.
bool start_dns_server(const std::atomic<bool> &up, const uint8_t (&address)[4]);

}  // namespace admin
