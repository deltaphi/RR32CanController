#include "application/services/AccessoryService.h"

#include "config.h"

#include "RR32Can/Constants.h"
#include "RR32Can/RR32Can.h"
#include "RR32Can/messages/Data.h"
#include "RR32Can/messages/Identifier.h"
#include "RR32Can/messages/TurnoutPacket.h"

#include "application/model/TurnoutTypes.h"

namespace application {
namespace services {

void AccessoryService::begin(application::ports::ActionListStore& actionListStore,
                             application::ports::TurnoutMapStore& turnoutMapStore) {
  this->actionListStore = &actionListStore;
  map.begin();
  turnoutMapStore.load(map);
  actionListStore.load(actionList.getDb());
  processor.begin(actionList);
}

void AccessoryService::loop(application::model::InputState& inputState) {
  application::model::InputState::TurnoutKeyArray_t& keys = inputState.getTurnoutKeys();

  for (int i = 0; i < TURNOUT_BUTTONS_COUNT; ++i) {
    if (keys[i].getAndResetEdgeFlag()) {
      handleButton(i, keys[i].getDebouncedValue());
    }
  }

  processor.loop();
}

void AccessoryService::handleMultiturnout(application::model::TurnoutLookupResult result,
                                          RR32Can::TurnoutDirection requestedDirection) {
  RR32Can::TurnoutAddressBase::value_type actionListAddr = result.address.value();

  if (requestedDirection == RR32Can::TurnoutDirection::RED) {
    // Add offset into the green lists
    ++actionListAddr;
  }

#if (LOG_ACTIONLIST == STD_ON)
  printf("Requesting action list %i.\n", actionListAddr);
#endif
  if (!processor.requestActionList(actionListAddr)) {
    printf(
        "An action list is already active. Ignoring request for an additional "
        "one.\n");
  }
}

void AccessoryService::handleButton(uint8_t buttonIndex, uint8_t buttonState) {
  application::model::TurnoutLookupResult turnoutIndex = map.lookupTurnout(buttonIndex);

#if (LOG_BUTTON_PRESS == STD_ON)
  printf("Button %i was %s.\n", buttonIndex, (buttonState == HIGH ? "pressed" : "released"));
#endif

  switch (turnoutIndex.mode) {
    case application::model::TurnoutAddressMode::SingleTurnout: {
      RR32Can::TurnoutDirection direction =
          buttonIndex % 2 == 0 ? RR32Can::TurnoutDirection::RED : RR32Can::TurnoutDirection::GREEN;
      direction = (direction == RR32Can::TurnoutDirection::RED
                       ? RR32Can::TurnoutDirection::GREEN
                       : RR32Can::TurnoutDirection::RED);  // invert, as wiring is reversed

      RR32Can::RR32Can.SendAccessoryPacket(turnoutIndex.address, RR32Can::RailProtocol::MM2,
                                           direction, (buttonState == HIGH ? 1 : 0));
      break;
    }
    case application::model::TurnoutAddressMode::MultiTurnout: {
      if (buttonState == HIGH) {
        handleMultiturnout(turnoutIndex, (buttonIndex % 2 == 0 ? RR32Can::TurnoutDirection::RED
                                                               : RR32Can::TurnoutDirection::GREEN));
      }
      break;
    }
  }
}

bool AccessoryService::executeActionList(uint8_t index) {
  return processor.requestActionList(index);
}

bool AccessoryService::setActionList(
    uint8_t index, const std::vector<application::model::TurnoutAction>& actions) {
  auto& db = actionList.getDb();
  if (index >= db.size()) {
    db.resize(static_cast<size_t>(index) + 1);
  }
  auto it = db.begin();
  std::advance(it, index);
  *it = actions.begin() == actions.end()
            ? application::model::ActionListModel::ActionList_t{}
            : application::model::ActionListModel::ActionList_t(actions.begin(), actions.end());
  return true;
}

void AccessoryService::saveActionLists() {
  actionListStore->store(actionList.getDb());
}

}  // namespace services
}  // namespace application
