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

  ownedSettingsService = std::make_unique<application::services::SettingsService>(settingsCbk);
  ownedSettingsService->begin();
  settingsService = ownedSettingsService.get();
  settingsMenu.begin(*settingsService);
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
    case UIMode::LOCODOWNLOAD:
      break;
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
    case UIMode::LOCODOWNLOAD: {
      if (uiLocoDownload) {
        if (locoControl.hasValidEngine()) {
          RR32Can::RR32Can.FinishCurrentConfigRequest();
          uiLocoDownload = false;
          enterLocoControl();
        } else if (millis() - uiLocoDownloadStarted >= 15000) {
          RR32Can::RR32Can.AbortCurrentConfigRequest();
          locoControl.reset();
          uiLocoDownload = false;
          enterIdle();
        } else if (!locoControl.isDownloading()) {
          // Stream ended without full details; wait for timeout or retry selection.
        }
        break;
      }
      const LocoSelection::LoopResult result = locoSelection.loop(locoControl, inputState);
      if (result == LocoSelection::LoopResult::Succeeded) {
        enterLocoControl();
      } else if (result == LocoSelection::LoopResult::Failed) {
        printf("Locomotive unavailable or state synchronization timed out.\n");
        enterIdle();
      }
      break;
    }
    case UIMode::LOCOLIST:
      locoList.loop(inputState, *this);
      break;
    case UIMode::SETTINGS:
      settingsMenu.loop(inputState, *this);
      break;
    case UIMode::TURNOUTMAPPING:
      turnoutMenu.loop(inputState, *this, turnoutControl.turnoutMap(),
                       turnoutControl.actionLists().getDb());
  }
}

void MasterControl::enterIdle() {
  printf("MasterControl::enterIdle\n");
  uiMode = UIMode::IDLE;
  idleControl.updateDisplayOnce(displayModel);
}

void MasterControl::enterLocoControl() {
  printf("MasterControl::enterLocoControl\n");
  if (!locoControl.hasValidEngine()) {
    enterIdle();
  } else {
    displayModel.disableCursor();
    uiMode = UIMode::LOCOCONTROL;
    locoControl.enterLocoControl(inputState);
    inputState.resetAllEdges();
    locoControl.requestLocoData();
    locoControl.updateDisplayOnce(displayModel);
  }
}

void MasterControl::enterLocoList() {
  if (configBusy()) {
    return;
  }
  printf("MasterControl::enterLocoList\n");
  uiMode = UIMode::LOCOLIST;
  locoList.requestDownload();
  inputState.loadEncoderPosition(locoList.getCurrentItem());
  displayModel.disableCursor();
  locoList.forceDisplayUpdate();
}

void MasterControl::enterLocoDownload() {
  printf("MasterControl::enterLocoDownload\n");
  const RR32Can::LocomotiveShortInfo* locoInfo = locoList.getSelectedEngine();
  if (locoInfo == nullptr) {
    enterIdle();
  } else {
    beginUiLocoDownload(*locoInfo);
  }
}

bool MasterControl::selectLocomotive(const char* name) {
  if (configBusy() || name == nullptr || *name == '\0' ||
      strlen(name) > RR32Can::kEngineNameLength) {
    return false;
  }
  RR32Can::LocomotiveShortInfo info;
  info.setName(name);
  return beginLocoSelection(info, true);
}

bool MasterControl::beginUiLocoDownload(const RR32Can::LocomotiveShortInfo& locoInfo) {
  if (!locoControl.setLocoInfo(locoInfo)) {
    if (locoControl.hasValidEngine()) {
      enterLocoControl();
      return true;
    }
    locoControl.reset();
    if (!locoControl.setLocoInfo(locoInfo)) {
      enterIdle();
      return false;
    }
  }
  inputState.loadEncoderPosition(0);
  inputState.resetAllEdges();
  uiMode = UIMode::LOCODOWNLOAD;
  uiLocoDownload = true;
  uiLocoDownloadStarted = millis();
  locoControl.updateDisplayOnce(displayModel);
  locoControl.requestLocoFile();
  return true;
}

bool MasterControl::beginLocoSelection(const RR32Can::LocomotiveShortInfo& locoInfo,
                                       bool synchronizeState) {
  const LocoSelection::StartResult result = locoSelection.start(locoInfo, locoControl);
  if (result == LocoSelection::StartResult::AlreadySelected) {
    enterLocoControl();
    return true;
  }
  if (result == LocoSelection::StartResult::Failed) {
    enterIdle();
    return false;
  }

  inputState.loadEncoderPosition(0);
  inputState.resetAllEdges();
  uiMode = UIMode::LOCODOWNLOAD;
  uiLocoDownload = !synchronizeState;
  locoControl.updateDisplayOnce(displayModel);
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
  turnoutMenu.loadCurrentKey(inputState, turnoutControl.turnoutMap(),
                             turnoutControl.actionLists().getDb());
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
      turnoutMenu.updateDisplay(displayModel, turnoutControl.turnoutMap());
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
    locoSelection.noteVelocityReceived();
    locoControl.setReceivedVelocity(velocity, *this);
  }
}

void MasterControl::setLocoVelocity(RR32Can::Velocity_t velocity) {
  locoSelection.noteVelocityReceived();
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
    if (direction == RR32Can::EngineDirection::FORWARD ||
        direction == RR32Can::EngineDirection::REVERSE) {
      locoSelection.noteDirectionReceived();
    }
  }
}

void MasterControl::changeLocoDirection(RR32Can::Locomotive::Uid_t uid) {
  if (auto* loco = getLoco(uid)) {
    loco->changeDirection();
  }
}

}  // namespace controller
}  // namespace application
