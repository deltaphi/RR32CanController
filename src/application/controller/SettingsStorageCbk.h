#ifndef __APPLICATION__CONTROLLER__SETTINGSSTORAGECBK_H__
#define __APPLICATION__CONTROLLER__SETTINGSSTORAGECBK_H__

#include "application/ports/Storage.h"

namespace application {
namespace controller {

// Backwards-compatible name; the canonical port is ports::SettingsStore.
using SettingsStorageCbk = application::ports::SettingsStore;

}  // namespace controller
}  // namespace application

#endif  // __APPLICATION__CONTROLLER__SETTINGSSTORAGECBK_H__
