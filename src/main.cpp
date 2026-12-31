#include <Arduino.h>

#include "SPIFFS.h"

#include "config.h"

#include "adapters/can/CanTransport.h"
#include "adapters/wifi/WifiTransport.h"
#include "application/services/ConnectionService.h"

#include <RR32Can/RR32Can.h>
#include "RR32Can/callback/TxCbk.h"

#include "hal/ConsoleManager.h"
#include "hal/DisplayDriver.h"
#include "hal/Input.h"
#include "hal/StatusLed.h"
#include "hal/storage/ActionListDB.h"
#include "hal/storage/Settings.h"
#include "hal/storage/TurnoutMap.h"

#include "application/controller/MasterControl.h"
#include "application/controller/SerialBridge.h"

application::controller::MasterControl masterControl;

adapters::can::CanTransport canTransport;
adapters::wifi::WifiTransport wifiTransport;
application::services::ConnectionService connectionService(canTransport, wifiTransport);
hal::StatusLed statusLed;

ConsoleManager consoleMgr;
application::controller::SerialBridge serialBridge;

hal::DisplayDriver displayDriver;

hal::storage::Settings settingsStorage;
hal::storage::TurnoutMap turnoutMapStorage;
hal::storage::ActionListDB actionListStorage;

hal::Input input;

class TxCbk : public RR32Can::callback::TxCbk {
  /**
   * \brief Send an arbitrary packet via CAN
   */
  void SendPacket(const RR32Can::CanFrame& frame) override {
    connectionService.send(frame);
  }
};

TxCbk txCbk;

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

  canTransport.begin();
  wifiTransport.begin();
  connectionService.setFrameHandler(
      [](const RR32Can::CanFrame& frame) { RR32Can::RR32Can.HandlePacket(frame); });
  connectionService.begin(userSettings.communicationChannel);

  RR32Can::Station::CallbackStruct callbacks;
  callbacks.tx = &txCbk;
  callbacks.system = &masterControl;
  callbacks.engine = &masterControl;
  callbacks.accessory = &masterControl;
  RR32Can::RR32Can.begin(RR32CanUUID, callbacks);

  consoleMgr.setupCommands(masterControl.accessories(), serialBridge);

  consoleMgr.StartOutputTask(serialBridge);
  consoleMgr.StartTask();
}

void loop() {
  RR32Can::RR32Can.loop();

  input.loop();

  masterControl.loop();
  serialBridge.loop(masterControl);

  connectionService.setChannel(masterControl.getUserSettings().communicationChannel);
  connectionService.loop();

  // Application-level indication policy; extend here for other status sources.
  statusLed.setMode(canTransport.hasError() ? hal::StatusLed::Mode::Blink
                                             : hal::StatusLed::Mode::Off);
  statusLed.loop();

  auto& displayModel = masterControl.getDisplayModel();
  displayModel.setCan(connectionService.isCanOperational());
  displayModel.setWifi(connectionService.isWifiOperational());
  displayDriver.loop(displayModel);
}
