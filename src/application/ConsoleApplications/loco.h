#ifndef __APPLICATION__CONSOLEAPPLICATIONS__LOCO_H__
#define __APPLICATION__CONSOLEAPPLICATIONS__LOCO_H__

#include "application/controller/SerialBridge.h"

namespace application {
namespace ConsoleApplications {
namespace Loco {

void Setup(application::controller::SerialBridge& bridge);
int LocoMain(int argc, char** argv);

}  // namespace Loco
}  // namespace ConsoleApplications
}  // namespace application

#endif  // __APPLICATION__CONSOLEAPPLICATIONS__LOCO_H__
