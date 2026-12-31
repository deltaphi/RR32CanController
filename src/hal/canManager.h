#ifndef __HAL_CANMANAGER_H__
#define __HAL_CANMANAGER_H__

#include <functional>

#include "config.h"

#include "RR32Can/messages/CanFrame.h"
#include "RR32Can/messages/Data.h"
#include "RR32Can/messages/Identifier.h"

/*
 * \brief Class canManager
 */
class canManager {
 public:
  /// Initialize this class.
  void begin();

  void loop();

  /// Enable the CAN controller.
  void startCan();

  /// Disable the CAN controller.
  void stopCan();

  /// Whether the CAN controller is active and the bus is active.
  bool isActive() const;

  /// Whether CAN startup or shutdown failed.
  bool hasError() const { return canError; }

  void SendPacket(const RR32Can::Identifier& id, const RR32Can::Data& data);

  using FrameHandler = std::function<void(const RR32Can::CanFrame&)>;
  void setFrameHandler(FrameHandler handler) { frameHandler = std::move(handler); }

 private:
  FrameHandler frameHandler;
  void setError(bool error) { canError = error; }
  bool canError = false;
  bool driverInstalled = false;

  /// Whether the CAN driver successfully started
  bool canEnabled = false;

  /// Whether the CAN is not in an error state
  bool canBusActive = false;
};

#endif  // __HAL_CANMANAGER_H__
