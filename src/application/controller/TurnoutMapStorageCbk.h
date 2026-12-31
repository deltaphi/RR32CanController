#ifndef __APPLICATION__CONTROLLER__TURNOUTMAPSTORAGECBK_H__
#define __APPLICATION__CONTROLLER__TURNOUTMAPSTORAGECBK_H__

#include "application/ports/Storage.h"

namespace application {
namespace controller {

// Backwards-compatible name; the canonical port is ports::TurnoutMapStore.
using TurnoutMapStorageCbk = application::ports::TurnoutMapStore;

}  // namespace controller
}  // namespace application

#endif  // __APPLICATION__CONTROLLER__TURNOUTMAPSTORAGECBK_H__
