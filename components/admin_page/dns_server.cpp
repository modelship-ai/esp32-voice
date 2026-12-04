#include "dns_server.h"

#include <cstring>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/sockets.h>

namespace admin {

static constexpr size_t QUERY_BYTES = 512;
static constexpr size_t ANSWER_BYTES = 16;

struct Server {
  const std::atomic<bool> *up;
  const uint8_t *address;
};

// Turns the query of length n in packet into its answer; returns the answer's length, or 0 for no answer.
static int answer(uint8_t *packet, int n, const uint8_t *address) {
  if (n < 17 || (packet[2] & 0x80) != 0 || packet[4] != 0 || packet[5] != 1)
    return 0;  // not a query with one question
  int end = 12;
  while (end < n && packet[end] != 0)
    end += packet[end] + 1;
  end += 5;  // the root label, type and class
  if (end > n)
    return 0;
  const bool wants_a = packet[end - 4] == 0 && packet[end - 3] == 1;
  packet[2] = 0x81;
  packet[3] = 0x80;
  packet[6] = 0;
  packet[7] = wants_a ? 1 : 0;
  std::memset(packet + 8, 0, 4);
  if (!wants_a)
    return end;
  const uint8_t record[ANSWER_BYTES] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 30, 0, 4,
                                        address[0], address[1], address[2], address[3]};
  std::memcpy(packet + end, record, sizeof(record));
  return end + sizeof(record);
}

// A socket on the hotspot's address only, so the home network is never answered.
static int open_socket(const uint8_t *address) {
  const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  struct sockaddr_in at = {};
  at.sin_family = AF_INET;
  at.sin_port = htons(53);
  std::memcpy(&at.sin_addr.s_addr, address, 4);
  const struct timeval wait = {1, 0};
  if (sock >= 0 && (bind(sock, reinterpret_cast<struct sockaddr *>(&at), sizeof(at)) != 0 ||
                    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait)) != 0)) {
    close(sock);
    return -1;
  }
  return sock;
}

static void task(void *arg) {
  const Server server = *static_cast<Server *>(arg);
  static uint8_t packet[QUERY_BYTES + ANSWER_BYTES];
  int sock = -1;
  while (true) {
    if (!server.up->load()) {
      if (sock >= 0)
        close(sock);
      sock = -1;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (sock < 0 && (sock = open_socket(server.address)) < 0) {
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    struct sockaddr_in from = {};
    socklen_t from_len = sizeof(from);
    const int n = recvfrom(sock, packet, QUERY_BYTES, 0, reinterpret_cast<struct sockaddr *>(&from), &from_len);
    const int length = n > 0 ? answer(packet, n, server.address) : 0;
    if (length > 0)
      sendto(sock, packet, length, 0, reinterpret_cast<struct sockaddr *>(&from), from_len);
  }
}

bool start_dns_server(const std::atomic<bool> &up, const uint8_t (&address)[4]) {
  static Server server;
  server = {&up, address};
  return xTaskCreate(task, "admin_dns", 4096, &server, 2, nullptr) == pdPASS;
}

}  // namespace admin
