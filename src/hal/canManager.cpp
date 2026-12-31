#include "canManager.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

#if (CAN_DRIVER_SJA1000 == STD_ON)
#include <CAN.h>
#endif

#if (CAN_DRIVER_ESP32IDF == STD_ON)
#include "driver/gpio.h"
#include "driver/twai.h"

#endif

#include "RR32Can/RR32Can.h"

/// Initialize this class.
void canManager::begin() {
  canEnabled = false;
  canBusActive = false;
  setError(false);
}

/// Enable the CAN controller.
void canManager::startCan() {
  if (canEnabled) {
    return;
  }
  canBusActive = false;

#if (CAN_DRIVER_ESP32IDF == STD_ON)
  // Retry cleanup if an earlier uninstall failed.
  if (driverInstalled) {
    if (twai_driver_uninstall() != ESP_OK) {
      setError(true);
      return;
    }
    driverInstalled = false;
  }
  // Initialize configuration structures using macro initializers
  twai_general_config_t g_config =
      TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX_PIN, CAN_RX_PIN, TWAI_MODE_NORMAL);
  g_config.tx_queue_len = 5;
  g_config.rx_queue_len = 100;
  twai_timing_config_t t_config = TWAI_TIMING_CONFIG_250KBITS();
  twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

  // Install CAN driver
  if (twai_driver_install(&g_config, &t_config, &f_config) == ESP_OK) {
    driverInstalled = true;
    printf("Driver installed\n");
  } else {
    printf("Failed to install driver\n");
    setError(true);
    return;
  }

  // Start CAN driver
  if (twai_start() == ESP_OK) {
    printf("Driver started\n");
  } else {
    printf("Failed to start driver\n");
    if (twai_driver_uninstall() == ESP_OK) {
      driverInstalled = false;
    }
    setError(true);
    return;
  }
#endif

  // start the CAN bus at 250 kbps
#if (CAN_DRIVER_SJA1000 == STD_ON)
  if (!CAN.begin(250E3)) {
    Serial.println("Starting CAN failed!");
    setError(true);
    return;
  }
#endif
  canEnabled = true;
  canBusActive = true;
  setError(false);
}

/// Disable the CAN controller.
void canManager::stopCan() {
  canBusActive = false;
#if (CAN_DRIVER_ESP32IDF == STD_ON)
  // Stop CAN driver
  if (!canEnabled || twai_stop() == ESP_OK) {
    printf("CAN Driver stopped\n");
  } else {
    printf("Failed to stop CAN driver\n");
    setError(true);
    return;
  }
  canEnabled = false;

  // Uninstall CAN driver
  if (!driverInstalled || twai_driver_uninstall() == ESP_OK) {
    driverInstalled = false;
    printf("CAN Driver uninstalled\n");
  } else {
    printf("Failed to uninstall CAN driver\n");
    setError(true);
    return;
  }
#endif
#if (CAN_DRIVER_SJA1000 == STD_ON)
  if (canEnabled) {
    CAN.end();
  }
#endif
  canEnabled = false;
  setError(false);
}

/// Whether the CAN controller is active and the bus is active.
bool canManager::isActive() const { return canEnabled && canBusActive; }

#if (CAN_DRIVER_ESP32IDF == STD_ON)
#define IS_EXTENDED (message.flags & TWAI_MSG_FLAG_EXTD)
#define IS_RTR (message.flags & TWAI_MSG_FLAG_RTR)
#endif
#if (CAN_DRIVER_SJA1000 == STD_ON)
#define IS_EXTENDED (CAN.packetExtended())
#define IS_RTR (CAN.packetRtr())
#endif

void canManager::loop() {
  if (!canEnabled) {
    return;
  }

  // Check for new message
#if (CAN_DRIVER_ESP32IDF == STD_ON)
  twai_status_info_t status_info;
  if (twai_get_status_info(&status_info) != ESP_OK) {
    printf("Failed to fetch status info\n");
    return;
  } else {
    canBusActive = status_info.state == TWAI_STATE_RUNNING;

    if (status_info.msgs_to_rx > 0) {
#if (LOG_CAN_IN_MSG == STD_ON)
      printf("RMC: %i, Missed: %i, ", status_info.msgs_to_rx, status_info.rx_missed_count);
#endif
    } else {
      // nohting to do
      return;
    }
  }
#endif

#if (CAN_DRIVER_SJA1000 == STD_ON)
  // Process CAN Frames
  if (CAN.getRmc() > 0) {
#if (LOG_CAN_IN_MSG == STD_ON)
    Serial.print("RMC: ");
    Serial.print(CAN.getRmc(), DEC);
    Serial.print(", ");
#endif
  } else {
    return;
  }
#endif

  // Messages present, receive

#if (CAN_DRIVER_ESP32IDF == STD_ON)
  twai_message_t message{};
  if (twai_receive(&message, pdMS_TO_TICKS(10000)) != ESP_OK) {
    printf("Failed to receive message\n");
    return;
  }
#endif

#if (CAN_DRIVER_SJA1000 == STD_ON)
  int packetSize = CAN.parsePacket();
  long packetId = CAN.packetId(); /* long is 32 bit */
#endif

#if (LOG_CAN_IN_MSG == STD_ON)
  Serial.print(F("Received frame ("));
  if (IS_EXTENDED) {
    if (IS_RTR) {
      Serial.print(F("extended, remote)."));
    } else {
      Serial.print(F("extended, data).  "));
    }
  } else {
    if (IS_RTR) {
      Serial.print(F("regular,  remote). "));
    } else {
      Serial.print(F("regular,  data).   "));
    }
  }

  Serial.print(F(" ID 0x"));
#if (CAN_DRIVER_SJA1000 == STD_ON)
  Serial.print(packetId, HEX);
#endif
#if (CAN_DRIVER_ESP32IDF == STD_ON)
  Serial.print(message.identifier, HEX);
#endif

  Serial.print(" Length: ");
#if (CAN_DRIVER_SJA1000 == STD_ON)
  if (CAN.packetRtr()) {
    Serial.print(CAN.packetDlc());
  } else {
    Serial.print(packetSize);
  }
#endif
#if (CAN_DRIVER_ESP32IDF == STD_ON)
  Serial.print(message.data_length_code);
#endif

  Serial.print(". Data Bytes (HEX):");
#if (CAN_DRIVER_SJA1000 == STD_ON)
  uint8_t* buf = CAN.getRxBuf();
#endif

#if (CAN_DRIVER_ESP32IDF == STD_ON)
  uint8_t* buf = message.data;
#endif
  for (uint8_t i = 0; i < 8; ++i) {
    Serial.print(" ");
    Serial.print(buf[i], HEX);
  }
  Serial.println();
#endif

  // Read the data bytes into a local buffer.
  // Maerklin does not use remote frames, so we don't care about them.
  RR32Can::Data maerklinData;
  maerklinData.reset();
#if (CAN_DRIVER_SJA1000 == STD_ON)
  maerklinData.dlc = packetSize;
  CAN.readBytes(maerklinData.data, 8);
  RR32Can::Identifier maerklinIdentifier = RR32Can::Identifier::GetIdentifier(packetId);
#endif

#if (CAN_DRIVER_ESP32IDF == STD_ON)
  maerklinData.dlc = message.data_length_code;
  memcpy(maerklinData.data, message.data, message.data_length_code);
  RR32Can::Identifier maerklinIdentifier = RR32Can::Identifier::GetIdentifier(message.identifier);
#endif

  if (frameHandler) {
    frameHandler({maerklinIdentifier, maerklinData});
  } else {
    RR32Can::RR32Can.HandlePacket({maerklinIdentifier, maerklinData});
  }
}

void canManager::SendPacket(const RR32Can::Identifier& id, const RR32Can::Data& data) {
#if (CAN_DRIVER_ESP32IDF == STD_ON)
  twai_message_t message{};

  message.flags = TWAI_MSG_FLAG_EXTD;
  message.identifier = id.makeIdentifier();
  message.data_length_code = data.dlc;
  memcpy(message.data, data.data, message.data_length_code);
  if (twai_transmit(&message, pdMS_TO_TICKS(100)) == ESP_OK) {
#if (LOG_CAN_OUT_MSG == STD_ON)
    printf("Message queued for transmission\n");
#endif
  } else {
    printf("Failed to queue message for transmission\n");
  }
#endif

#if (CAN_DRIVER_SJA1000 == STD_ON)
  // Send packet on CAN
  CAN.beginExtendedPacket(id.makeIdentifier());
  for (int i = 0; i < data.dlc; ++i) {
    CAN.write(data.data[i]);
  }
  CAN.endPacket();
#endif
}
