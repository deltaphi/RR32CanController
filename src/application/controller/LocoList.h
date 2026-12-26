#ifndef __APPLICATION__CONTROLLER__LOCOLIST_H__
#define __APPLICATION__CONTROLLER__LOCOLIST_H__

#include <array>

#include <RR32Can/Locomotive.h>
#include <RR32CanEngineDb/LoklisteConsumer.h>
#include <RR32CanEngineDb/util/ConfigDataStreamParser.h>

#include "application/controller/AbstractMenu.h"
#include "application/model/DisplayModel.h"
#include "application/model/InputState.h"

namespace application {
namespace controller {

class MasterControl;

/*
 * \brief Class LocoList
 */
class LocoList : public application::controller::AbstractMenu,
                 public RR32Can::LokListeConsumerCallback {
 public:
  void begin() override;
  void loop(application::model::InputState& inputState, MasterControl& masterControl) override;

  /// Callback when a menu item is selected.
  void advanceMenu(MenuItemIndex_t menuItem, MasterControl& masterControl) override;

  /// Callback when the menu is aborted (shift+encoder)
  void abortMenu(MasterControl& masterControl) override;

  const RR32Can::LocomotiveShortInfo* getSelectedEngine();

  void getMenuItems(MenuItems_t& menuItems) override;

  MenuItemIndex_t getTotalMenuLength() override { return engineCount; }

  void requestDownload();
  RR32Can::LocomotiveShortInfo* getLokInfoShort(uint32_t index) override;

 private:
  // Fixed storage keeps addresses stable throughout a download.
  static constexpr size_t kMaxEngines = 256;
  std::array<RR32Can::LocomotiveShortInfo, kMaxEngines> engines;
  RR32Can::LoklisteConsumer browser{*this};
  RR32Can::ConfigDataStreamParser parser{};
  MenuItemIndex_t engineCount = 0;
  bool downloading = false;
  bool downloadFailed = false;
  bool storageExceeded = false;
  uint32_t downloadStarted = 0;
};

}  // namespace controller
}  // namespace application

#endif  // __APPLICATION__CONTROLLER__LOCOLIST_H__
