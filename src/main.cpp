#include <Arduino.h>

#include "SPIFFS.h"

#include "config.h"

#include "hal/canManager.h"

#include <RR32Can/RR32Can.h>
#include "RR32Can/callback/TxCbk.h"

#include "hal/ConsoleManager.h"
#include "hal/DisplayDriver.h"
#include "hal/Input.h"
#include "hal/LocoConsole.h"
#include "hal/StatusLed.h"
#include "hal/storage/ActionListDB.h"
#include "hal/storage/Settings.h"
#include "hal/storage/TurnoutMap.h"
#include "hal/wifiManager.h"

#include "application/controller/MasterControl.h"

application::controller::MasterControl masterControl;

canManager canMgr;
hal::StatusLed statusLed;

ConsoleManager consoleMgr;
hal::LocoConsole locoConsole;

hal::DisplayDriver displayDriver;

application::model::Settings::CommunicationChannel_t activeCommunicationChannel;

hal::storage::Settings settingsStorage;
hal::storage::TurnoutMap turnoutMapStorage;
hal::storage::ActionListDB actionListStorage;

hal::Input input;

class TxCbk : public RR32Can::callback::TxCbk {
  /**
   * \brief Send an arbitrary packet via CAN
   */
  void SendPacket(const RR32Can::CanFrame& frame) override {
    if (activeCommunicationChannel == application::model::Settings::CommunicationChannel_t::CAN &&
        canMgr.isActive()) {
      canMgr.SendPacket(frame.id, frame.data);
    } else if (activeCommunicationChannel ==
                   application::model::Settings::CommunicationChannel_t::WIFI &&
               isWifiAvailable()) {
      WiFiSendPacket(frame.id, frame.data);
    } else {
      printf("No active communication channels available.\n");
    }
  }
};

TxCbk txCbk;

void activateCommunicationChannel(application::model::Settings::CommunicationChannel_t channel);

void setup() {
  statusLed.begin(STATUS_LED_PIN, STATUS_LED_ACTIVE_HIGH);
  // Start serial and wait for its initialization
  consoleMgr.initialize_console();

  printf("\n###################\nCAN Turnout Control\n###################\n");

  // Open SPIFFS to be able to store settings
  if (SPIFFS.begin(true)) {
    printf("SPIFFS mount succeeded.\n");
  } else {
    printf("SPIFFS mount failed.\n");
  }

  masterControl.begin(settingsStorage, turnoutMapStorage, actionListStorage);
  displayDriver.begin();
  input.begin(masterControl.getInputState());

  const application::model::Settings& userSettings = masterControl.getUserSettings();

  canMgr.begin();
  setupWifi();

  activeCommunicationChannel = userSettings.communicationChannel;
#if HARDWARE_VERSION == HW_ENCODER_ONLY
  activeCommunicationChannel = application::model::Settings::CommunicationChannel_t::CAN;
#endif
  activateCommunicationChannel(activeCommunicationChannel);

  RR32Can::Station::CallbackStruct callbacks;
  callbacks.tx = &txCbk;
  callbacks.system = &masterControl;
  callbacks.engine = &masterControl;
  callbacks.accessory = &masterControl;
  RR32Can::RR32Can.begin(RR32CanUUID, callbacks);

#if HARDWARE_VERSION != HW_ENCODER_ONLY
  consoleMgr.setupCommands(masterControl.getActionListModel(),
                           masterControl.getActionListProcessor(), actionListStorage);
#endif

  locoConsole.begin(masterControl);
  consoleMgr.StartTask();
}

void loop() {
  RR32Can::RR32Can.loop();

  input.loop();

  masterControl.loop();
  locoConsole.loop();

  WifiInputLoop();

  canMgr.loop();

  application::model::Settings::CommunicationChannel_t newChannel =
      masterControl.getUserSettings().communicationChannel;
#if HARDWARE_VERSION == HW_ENCODER_ONLY
  newChannel = application::model::Settings::CommunicationChannel_t::CAN;
#endif

  if (activeCommunicationChannel != newChannel) {
    activateCommunicationChannel(newChannel);
    activeCommunicationChannel = newChannel;
  }

  // Application-level indication policy; extend here for other status sources.
  statusLed.setMode(canMgr.hasError() ? hal::StatusLed::Mode::Blink : hal::StatusLed::Mode::Off);
  statusLed.loop();

  auto& displayModel = masterControl.getDisplayModel();
  displayModel.setCan(canMgr.isActive());
  displayModel.setWifi(isWifiAvailable());
  displayDriver.loop(displayModel);
}

void activateCommunicationChannel(application::model::Settings::CommunicationChannel_t channel) {
  switch (channel) {
    case application::model::Settings::CommunicationChannel_t::CAN:
      stopWifi();
      canMgr.startCan();
      break;

    case application::model::Settings::CommunicationChannel_t::WIFI:
      canMgr.stopCan();
      startWifi();
      break;
  }
}
