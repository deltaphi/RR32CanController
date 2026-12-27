#include "application/controller/TurnoutMenu.h"

#include "application/controller/MasterControl.h"

namespace application {
namespace controller {

void TurnoutMenu::begin(application::controller::TurnoutMapStorageCbk& turnoutMapStorageCbk) {
  currentKey = 0;
  this->turnoutMapStorageCbk = &turnoutMapStorageCbk;
}

void TurnoutMenu::loadCurrentKey(application::model::InputState& inputState,
                                 application::model::TurnoutMap& turnoutMap,
                                 const application::model::ActionListModel::DB_t& actionListDb) {
  currentResult = turnoutMap.lookupTurnout(currentKey);
  updateEncoderLimits(actionListDb);
  const auto position =
      limiter.limitedValue(RR32Can::HumanTurnoutAddress(currentResult.address).value());
  inputState.loadEncoderPosition(position);
  if (!noActionLists ||
      currentResult.mode == application::model::TurnoutAddressMode::SingleTurnout) {
    currentResult.address = RR32Can::HumanTurnoutAddress(position);
  }
  displayUpdateNeeded = true;
}

void TurnoutMenu::updateEncoderLimits(
    const application::model::ActionListModel::DB_t& actionListDb) {
  noActionLists = actionListDb.empty();
  switch (currentResult.mode) {
    case application::model::TurnoutAddressMode::SingleTurnout:
      limiter.setMin(RR32Can::HumanTurnoutAddress(RR32Can::kTurnoutAddressMin).value());
      limiter.setMax(RR32Can::HumanTurnoutAddress(RR32Can::kTurnoutAddressMax).value());
      break;

    case application::model::TurnoutAddressMode::MultiTurnout:
      limiter.setMin(1);
      limiter.setMax(noActionLists ? 1 : actionListDb.size());
      break;
  }
}

void TurnoutMenu::loop(application::model::InputState& inputState, MasterControl& masterControl,
                       application::model::TurnoutMap& turnoutMap,
                       const application::model::ActionListModel::DB_t& actionListDb) {
  if (inputState.isEncoderRisingEdge()) {
    if (inputState.isShiftPressed()) {
      // Persisently save current mapping and exit the menu.
      turnoutMapStorageCbk->store(turnoutMap);
      masterControl.enterSettingsMenu();
    } else {
      // Store current mapping in volatile storage.
      if (currentResult.mode == application::model::TurnoutAddressMode::SingleTurnout ||
          !noActionLists) {
        turnoutMap.setLookupTurnout(currentKey, currentResult);
      }
    }
  } else {
    application::model::InputState::FunctionKeyArray_t& functionKey = inputState.getFunctionKeys();
    if (NUM_FBUTTONS > 0 && functionKey[0].getAndResetRisingEdge()) {
      currentResult.mode = SwitchMode(currentResult.mode);
      updateEncoderLimits(actionListDb);
      const auto position =
          limiter.limitedValue(RR32Can::HumanTurnoutAddress(currentResult.address).value());
      inputState.loadEncoderPosition(position);
      if (!noActionLists ||
          currentResult.mode == application::model::TurnoutAddressMode::SingleTurnout) {
        currentResult.address = RR32Can::HumanTurnoutAddress(position);
      }
      displayUpdateNeeded = true;
    }

    // On encoder rotation, change the current mapping
    if (inputState.isEncoderMoved()) {
      application::model::InputState::EncoderPosition_t encoderNewPosition =
          inputState.encoder.getPosition();

      application::model::InputState::EncoderPosition_t limitedPosition =
          limiter.limitedValue(encoderNewPosition);

      if (limitedPosition != encoderNewPosition) {
        // Hit a limit
        inputState.loadEncoderPosition(limitedPosition);
      }
      if (!noActionLists ||
          currentResult.mode == application::model::TurnoutAddressMode::SingleTurnout) {
        currentResult.address = RR32Can::HumanTurnoutAddress(limitedPosition);
      }
      displayUpdateNeeded = true;
      inputState.consumeEncoderPosition();
    }

    // On turnout button press, map another turnout.
    application::model::InputState::TurnoutKeyArray_t& turnoutKeys = inputState.getTurnoutKeys();
    for (int i = 0; i < TURNOUT_BUTTONS_COUNT; ++i) {
      if (turnoutKeys[i].getAndResetRisingEdge()) {
        // Button was released, select the key.
        currentKey = i;
        loadCurrentKey(inputState, turnoutMap, actionListDb);
        break;
      }
    }
  }
}

void TurnoutMenu::updateDisplay(application::model::DisplayModel& displayManager,
                                const application::model::TurnoutMap& turnoutMap) {
  if (displayUpdateNeeded) {
    snprintf(displayManager.getWritableBuffer(0), STRING_DATATYPE_LENGTH, "Button: %i (%s)",
             currentKey, currentKey % 2 == 0 ? "G" : "R");
    RR32Can::HumanTurnoutAddress address = currentResult.address;

    if (noActionLists &&
        currentResult.mode == application::model::TurnoutAddressMode::MultiTurnout) {
      snprintf(displayManager.getWritableBuffer(1), STRING_DATATYPE_LENGTH, "No action lists");
    } else {
      snprintf(
          displayManager.getWritableBuffer(1), STRING_DATATYPE_LENGTH, "%s: %lu",
          (currentResult.mode == application::model::TurnoutAddressMode::SingleTurnout ? "Turnout"
                                                                                       : "ActionL"),
          static_cast<unsigned long>(address.value()));
    }

    displayUpdateNeeded = false;
  }
}

}  // namespace controller
}  // namespace application
