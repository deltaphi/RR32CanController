#ifndef __HAL_CONSOLEMANAGER_H__
#define __HAL_CONSOLEMANAGER_H__

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "application/services/AccessoryService.h"

namespace application {
namespace controller {
class SerialBridge;
}
}  // namespace application

/*
 * \brief Class ConsoleManager
 */
class ConsoleManager {
 public:
  void initialize_console(void);
  void StartTask();
  void setupCommands(application::services::AccessoryService& accessories,
                     application::controller::SerialBridge& serialBridge);
  void StartOutputTask(application::controller::SerialBridge& serialBridge);

 private:
  TaskHandle_t consoleTaskHandle;
  TaskHandle_t outputTaskHandle;
};

#endif  // __HAL_CONSOLEMANAGER_H__
