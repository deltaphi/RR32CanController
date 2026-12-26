#include "application/controller/LocoList.h"
#include <application/controller/MasterControl.h>

#include "RR32Can/RR32Can.h"
#include "application/view/UIAssets.h"

namespace application {
namespace controller {

void LocoList::begin() {
  AbstractMenu::begin();
  limiter.setMin(0);
  limiter.setMax(0);
}

void LocoList::abortMenu(MasterControl& masterControl) {
  RR32Can::RR32Can.AbortCurrentConfigRequest();
  downloading = false;
  masterControl.enterSettingsMenu();
}

void LocoList::advanceMenu(MenuItemIndex_t menuItem, MasterControl& masterControl) {
  if (getSelectedEngine() != nullptr) {
    masterControl.enterLocoDownload();
  }
}

void LocoList::loop(application::model::InputState& inputState, MasterControl& masterControl) {
  if (downloading) {
    const bool timedOut = millis() - downloadStarted >= 15000;
    if (!parser.isProcessing() || timedOut) {
      downloadFailed = timedOut || storageExceeded || !browser.isStreamComplete();
      RR32Can::RR32Can.FinishCurrentConfigRequest();
      downloading = false;
      engineCount = 0;
      if (!downloadFailed) {
        // The returned indices may be sparse. Compact names for the menu.
        for (size_t i = 0; i < engines.size(); ++i) {
          if (engines[i].isNameKnown()) {
            if (static_cast<size_t>(engineCount) != i) {
              engines[engineCount] = engines[i];
            }
            ++engineCount;
          }
        }
      }
      limiter.setMax(engineCount > 0 ? engineCount - 1 : 0);
      forceDisplayUpdate();
    }
  }
  AbstractMenu::loop(inputState, masterControl);
}

void LocoList::getMenuItems(MenuItems_t& menuItems) {
  if (downloading || downloadFailed || engineCount == 0) {
    menuItems.offset = 0;
    menuItems.numItems = 1;
    menuItems.items[0] = downloading       ? application::view::kFetching
                         : storageExceeded ? "Too many engines"
                         : downloadFailed  ? "Download failed"
                                           : "No engines";
    return;
  }

  const MenuItemIndex_t remaining = engineCount - menuItems.offset;
  if (menuItems.numItems > remaining) {
    menuItems.numItems = remaining > 0 ? remaining : 0;
  }
  for (MenuItemIndex_t i = 0; i < menuItems.numItems; ++i) {
    menuItems.items[i] = engines[menuItems.offset + i].getName();
  }
}

void LocoList::requestDownload() {
  // Detach the previous parser before preparing this one; Station also aborts
  // its previous request when starting a new download.
  RR32Can::RR32Can.AbortCurrentConfigRequest();
  parser.reset();
  browser.setStreamAborted();
  for (auto& engine : engines) {
    engine.reset();
  }
  engineCount = 0;
  downloadFailed = false;
  storageExceeded = false;
  downloading = true;
  downloadStarted = millis();
  AbstractMenu::begin();
  limiter.setMax(0);
  forceDisplayUpdate();
  parser.startStream(&browser);
  RR32Can::RR32Can.RequestLokliste(&parser);
}

RR32Can::LocomotiveShortInfo* LocoList::getLokInfoShort(uint32_t index) {
  if (index >= engines.size()) {
    storageExceeded = true;
    return nullptr;
  }
  return &engines[index];
}

const RR32Can::LocomotiveShortInfo* LocoList::getSelectedEngine() {
  const auto index = getCurrentItem();
  if (downloading || downloadFailed || index < 0 || index >= engineCount) {
    return nullptr;
  }
  return &engines[index];
}

}  // namespace controller
}  // namespace application
