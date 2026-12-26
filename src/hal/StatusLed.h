#ifndef __HAL_STATUSLED_H__
#define __HAL_STATUSLED_H__

#include <cstdint>

namespace hal {

/// Reusable LED output. Call all methods from the same task.
class StatusLed {
 public:
  enum class Mode { Off, On, Blink };

  /// A negative pin disables GPIO output.
  void begin(int pin, bool activeHigh = true);
  /// Blink interval is the duration of each on/off phase, in milliseconds.
  /// Reapplying the same mode and interval preserves the blink phase.
  void setMode(Mode mode, uint32_t intervalMs = 250);
  void loop();

 private:
  void write(bool on);

  int pin = -1;
  bool activeHigh = true;
  bool on = false;
  Mode mode = Mode::Off;
  uint32_t intervalMs = 250;
  uint32_t lastToggle = 0;
};

}  // namespace hal

#endif  // __HAL_STATUSLED_H__
