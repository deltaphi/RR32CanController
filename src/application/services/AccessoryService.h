#ifndef __APPLICATION__SERVICES__ACCESSORYSERVICE_H__
#define __APPLICATION__SERVICES__ACCESSORYSERVICE_H__

#include <vector>

#include "application/controller/ActionListControl.h"
#include "application/model/InputState.h"
#include "application/model/TurnoutMap.h"
#include "application/ports/Storage.h"

namespace application {
namespace services {

/*
 * \brief Owns turnout mappings, action lists and their execution.
 *
 * UI screens and console commands operate on this service instead of
 * mutating the models or the storage ports directly.
 */
class AccessoryService {
 public:
  void begin(application::ports::ActionListStore& actionListStore,
             application::ports::TurnoutMapStore& turnoutMapStore);
  void loop(application::model::InputState& inputState);

  application::model::TurnoutMap& turnoutMap() { return map; }
  application::model::ActionListModel& actionLists() { return actionList; }
  application::controller::ActionListControl& actionListProcessor() {
    return processor;
  }

  /// Request execution of an action list by machine index.
  bool executeActionList(uint8_t index);

  /// Create or replace an action list. Returns false if index is out of range.
  bool setActionList(uint8_t index, const std::vector<application::model::TurnoutAction>& actions);

  /// Persist the current action lists.
  void saveActionLists();

 private:
  void handleButton(uint8_t buttonIndex, uint8_t buttonState);
  void handleMultiturnout(application::model::TurnoutLookupResult result,
                          RR32Can::TurnoutDirection requestedDirection);

  application::model::TurnoutMap map;
  application::model::ActionListModel actionList;
  application::controller::ActionListControl processor;
  application::ports::ActionListStore* actionListStore = nullptr;
};

}  // namespace services
}  // namespace application

#endif  // __APPLICATION__SERVICES__ACCESSORYSERVICE_H__
