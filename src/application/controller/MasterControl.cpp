#include <application/controller/MasterControl.h>
#include <cstring>

#include "RR32Can/RR32Can.h"

namespace application {
namespace controller {

void MasterControl::begin(application::controller::SettingsStorageCbk& settingsCbk,
                          application::controller::TurnoutMapStorageCbk& turnoutMapStorageCallback,
                          application::controller::ActionlistStorageCbk& actionListCallback) {
  systemState = RR32Can::SystemState::UNKNOWN;

  inputState.reset();

  displayModel.begin();
  enterIdle();

  locoControl.begin();
  locoList.begin();

  turnoutControl.begin(actionListCallback, turnoutMapStorageCallback);

  settingsMenu.begin(settingsCbk);
  turnoutMenu.begin(turnoutMapStorageCallback);
}

void MasterControl::loop() {
  // Always evaluate the STOP key with no SHIFT support
  loopStopKey();

  checkStateTransition();
  forwardLoop();

  updateDisplayLoop();

  turnoutControl.loop(inputState);
}

void MasterControl::checkStateTransition() {
  switch (uiMode) {
    case UIMode::IDLE:
    case UIMode::LOCOCONTROL:
    case UIMode::LOCOLIST:
    case UIMode::SETTINGS:
    case UIMode::TURNOUTMAPPING:
      break;
    case UIMode::LOCODOWNLOAD:
      if (millis() - selectionStarted >= 15000 ||
          (!awaitingState && !locoControl.isDownloading() && !locoControl.hasValidEngine())) {
        RR32Can::RR32Can.AbortCurrentConfigRequest();
        locoControl.reset();
        enterIdle();
        printf("Locomotive unavailable or state synchronization timed out.\n");
      } else if (!awaitingState && locoControl.hasValidEngine()) {
        RR32Can::RR32Can.FinishCurrentConfigRequest();
        awaitingState = true;
        locoControl.requestLocoData();
      } else if (awaitingState && velocityKnown && directionKnown) {
        enterLocoControl();
      }
  }
}

void MasterControl::forwardLoop() {
  // Depending on mode, loop the associated control
  switch (uiMode) {
    case UIMode::IDLE:
      idleControl.loop(inputState, *this);
      break;
    case UIMode::LOCOCONTROL:
      locoControl.loop(inputState, *this);
      break;
    case UIMode::LOCODOWNLOAD:
      inputState.consumeEncoderPosition();
      inputState.resetAllEdges();
      break;
    case UIMode::LOCOLIST:
      locoList.loop(inputState, *this);
      break;
    case UIMode::SETTINGS:
      settingsMenu.loop(inputState, *this);
      break;
    case UIMode::TURNOUTMAPPING:
      turnoutMenu.loop(inputState, *this, turnoutControl.getTurnoutMap(),
                       turnoutControl.getActionListModel().getDb());
  }
}

void MasterControl::enterIdle() {
  printf("MasterControl::enterIdle\n");
  uiMode = UIMode::IDLE;
  awaitingState = false;
  idleControl.updateDisplayOnce(displayModel);
}

void MasterControl::enterLocoControl() {
  printf("MasterControl::enterLocoControl\n");
  if (!locoControl.hasValidEngine()) {
    enterIdle();
  } else {
    displayModel.disableCursor();
    uiMode = UIMode::LOCOCONTROL;
    awaitingState = false;
    locoControl.enterLocoControl(inputState);
    inputState.resetAllEdges();
    locoControl.requestLocoData();
    locoControl.updateDisplayOnce(displayModel);
  }
}

void MasterControl::enterLocoList() {
  if (configBusy()) return;
  printf("MasterControl::enterLocoList\n");
  uiMode = UIMode::LOCOLIST;
  locoList.requestDownload();
  inputState.loadEncoderPosition(locoList.getCurrentItem());
  displayModel.disableCursor();
  locoList.forceDisplayUpdate();
}

void MasterControl::enterLocoDownload() {
  const RR32Can::LocomotiveShortInfo* locoInfo = locoList.getSelectedEngine();
  if (locoInfo == nullptr) {
    enterIdle();
  } else {
    uiMode = UIMode::IDLE;
    selectLocomotive(locoInfo->getName());
  }
}

bool MasterControl::selectLocomotive(const char* name) {
  if (configBusy() || name == nullptr || *name == '\0' ||
      strlen(name) > RR32Can::kEngineNameLength) return false;
  RR32Can::LocomotiveShortInfo info;
  info.setName(name);
  locoControl.reset();
  locoControl.setLocoInfo(info);
  awaitingState = velocityKnown = directionKnown = false;
  selectionStarted = millis();
  inputState.loadEncoderPosition(0);
  inputState.resetAllEdges();
  uiMode = UIMode::LOCODOWNLOAD;
  locoControl.updateDisplayOnce(displayModel);
  locoControl.requestLocoFile();
  return true;
}

bool MasterControl::stopLocomotive() {
  auto* loco = activeLocomotive();
  if (!loco) return false;
  RR32Can::RR32Can.SendEmergencyStop(*loco);
  inputState.loadEncoderPosition(0);
  return true;
}

bool MasterControl::setDirection(RR32Can::EngineDirection direction) {
  auto* loco = activeLocomotive();
  if (!loco || (direction != RR32Can::EngineDirection::FORWARD &&
                direction != RR32Can::EngineDirection::REVERSE)) return false;
  stopLocomotive();
  RR32Can::RR32Can.SendEngineDirection(*loco, direction);
  return true;
}

bool MasterControl::setFunction(uint8_t function, bool on) {
  auto* loco = activeLocomotive();
  if (!loco || function >= sizeof(RR32Can::FunctionBits_t) * 8) return false;
  RR32Can::RR32Can.SendEngineFunction(*loco, function, on);
  return true;
}

void MasterControl::enterSettingsMenu() {
  printf("MasterControl::enterSettingsMenu\n");
  uiMode = UIMode::SETTINGS;
  inputState.loadEncoderPosition(settingsMenu.getCurrentItem());
  settingsMenu.forceDisplayUpdate();
}

void MasterControl::enterTurnoutMenu() {
  printf("MasterControl::enterTurnoutMenu\n");
  uiMode = UIMode::TURNOUTMAPPING;
  displayModel.disableCursor();
  turnoutMenu.loadCurrentKey(inputState, turnoutControl.getTurnoutMap(),
                             turnoutControl.getActionListModel().getDb());
}

void MasterControl::updateDisplayLoop() {
  switch (uiMode) {
    case UIMode::IDLE:
      // Was set during entering, nothing to do.
      break;
    case UIMode::LOCOLIST:
      // Handled by LOCOLIST itself
      locoList.updateDisplay(displayModel);
      break;
    case UIMode::LOCODOWNLOAD:
    case UIMode::LOCOCONTROL:
      break;
    case UIMode::SETTINGS:
      settingsMenu.updateDisplay(displayModel);
      break;
    case UIMode::TURNOUTMAPPING:
      turnoutMenu.updateDisplay(displayModel, turnoutControl.getTurnoutMap());
  }

  // Always update the non-text loco artifacts
  locoControl.updateDisplayLoop(displayModel);
}

void MasterControl::loopStopKey() {
  // Read the STOP button
  if (inputState.isStopRisingEdge()) {
    if (displayModel.getSystemOn()) {
      RR32Can::RR32Can.SendSystemStop();
    } else {
      RR32Can::RR32Can.SendSystemGo();
    }
  }
}

RR32Can::Locomotive* MasterControl::getLoco(RR32Can::Locomotive::Uid_t engineUid) {
  RR32Can::Locomotive& loco = locoControl.getLoco();
  if (!locoControl.hasValidEngine()) {
    return nullptr;
  }
  if (loco.getUidMasked() != engineUid) {
    return nullptr;
  }

  return &loco;
}

void MasterControl::setLocoVelocity(RR32Can::Locomotive::Uid_t uid, RR32Can::Velocity_t velocity) {
  if (getLoco(uid) != 0) {
    if (awaitingState) velocityKnown = true;
    locoControl.setReceivedVelocity(velocity, *this);
  }
}

void MasterControl::setLocoVelocity(RR32Can::Velocity_t velocity) {
  if (awaitingState) velocityKnown = true;
  locoControl.setReceivedVelocity(velocity, *this);
}

void MasterControl::setLocoFunction(RR32Can::Locomotive::Uid_t uid, uint8_t functionIdx,
                                    bool functionOn) {
  if (auto* loco = getLoco(uid)) {
    loco->setFunction(functionIdx, functionOn);
  }
}

void MasterControl::setLocoDirection(RR32Can::Locomotive::Uid_t uid,
                                     RR32Can::EngineDirection direction) {
  if (auto* loco = getLoco(uid)) {
    loco->setDirection(direction);
    if (awaitingState && (direction == RR32Can::EngineDirection::FORWARD ||
                          direction == RR32Can::EngineDirection::REVERSE)) directionKnown = true;
  }
}

void MasterControl::changeLocoDirection(RR32Can::Locomotive::Uid_t uid) {
  if (auto* loco = getLoco(uid)) {
    loco->changeDirection();
  }
}

}  // namespace controller
}  // namespace application
