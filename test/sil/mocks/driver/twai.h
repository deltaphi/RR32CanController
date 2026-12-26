#pragma once

#include <cstdint>

constexpr int ESP_OK = 0;
constexpr int TWAI_MODE_NORMAL = 0;
constexpr int TWAI_STATE_RUNNING = 1;
constexpr int TWAI_MSG_FLAG_EXTD = 1;
constexpr int TWAI_MSG_FLAG_RTR = 2;
#define pdMS_TO_TICKS(ms) (ms)
#define TWAI_GENERAL_CONFIG_DEFAULT(tx, rx, mode) \
  twai_general_config_t {}

struct twai_general_config_t {
  int tx_queue_len;
  int rx_queue_len;
};
struct twai_timing_config_t {};
struct twai_filter_config_t {};
inline twai_timing_config_t TWAI_TIMING_CONFIG_250KBITS() { return {}; }
inline twai_filter_config_t TWAI_FILTER_CONFIG_ACCEPT_ALL() { return {}; }
struct twai_status_info_t {
  int state;
  unsigned msgs_to_rx;
  unsigned rx_missed_count;
};
struct twai_message_t {
  unsigned flags;
  uint32_t identifier;
  uint8_t data_length_code;
  uint8_t data[8];
};

int twai_driver_install(const twai_general_config_t*, const twai_timing_config_t*,
                        const twai_filter_config_t*);
int twai_start();
int twai_stop();
int twai_driver_uninstall();
int twai_get_status_info(twai_status_info_t*);
int twai_receive(twai_message_t*, unsigned);
int twai_transmit(const twai_message_t*, unsigned);
