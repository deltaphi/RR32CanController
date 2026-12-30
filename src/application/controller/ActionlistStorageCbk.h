#ifndef __APPLICATION__CONTROLLER__ACTIONLISTSTORAGECBK_H__
#define __APPLICATION__CONTROLLER__ACTIONLISTSTORAGECBK_H__

#include "application/ports/Storage.h"

namespace application {
namespace controller {

// Backwards-compatible name; the canonical port is ports::ActionListStore.
using ActionlistStorageCbk = application::ports::ActionListStore;

}  // namespace controller
}  // namespace application

#endif  // __APPLICATION__CONTROLLER__ACTIONLISTSTORAGECBK_H__
