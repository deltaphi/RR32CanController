#ifndef HAL_LOCOCONSOLE_H
#define HAL_LOCOCONSOLE_H

#include "application/controller/MasterControl.h"
#include "application/controller/SerialLocoList.h"
#include "hal/storage/DefaultLocomotive.h"

namespace hal {

// Commands only cross tasks as copied values. CAN, storage and controller state
// are accessed exclusively by begin()/loop() on the Arduino main task.
class LocoConsole {
 public:
  void begin(application::controller::MasterControl& control);
  void loop();

 private:
  void status(char* text, size_t size);
  application::controller::MasterControl* control = nullptr;
  application::controller::SerialLocoList list;
  storage::DefaultLocomotive storage;
  bool listing = false;
  bool selectionPending = false;
  bool feedback = false;
  unsigned long lastFeedback = 0;
  char previousStatus[160]{};
};

}  // namespace hal
#endif
