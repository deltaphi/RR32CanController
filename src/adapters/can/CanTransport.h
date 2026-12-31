#ifndef __ADAPTERS__CAN__CANTRANSPORT_H__
#define __ADAPTERS__CAN__CANTRANSPORT_H__

#include "application/ports/TransportPort.h"
#include "hal/canManager.h"

namespace adapters {
namespace can {

/*
 * \brief Adapts the ESP32 CAN driver to TransportPort.
 */
class CanTransport : public application::ports::TransportPort {
 public:
  CanTransport() = default;

  void begin() { manager.begin(); }
  bool start() override {
    manager.startCan();
    return manager.isActive();
  }
  void stop() override { manager.stopCan(); }
  bool isOperational() const override { return manager.isActive(); }
  bool send(const RR32Can::Identifier& id, const RR32Can::Data& data) override {
    if (!manager.isActive()) {
      return false;
    }
    manager.SendPacket(id, data);
    return true;
  }
  void loop() override { manager.loop(); }
  const char* name() const override { return "CAN"; }

  void setReceiveHandler(ReceiveHandler handler) override {
    application::ports::TransportPort::setReceiveHandler(std::move(handler));
    manager.setFrameHandler([this](const Frame& frame) { deliver(frame); });
  }

  bool hasError() const { return manager.hasError(); }
  bool isActive() const { return manager.isActive(); }

 private:
  canManager manager;
};

}  // namespace can
}  // namespace adapters

#endif  // __ADAPTERS__CAN__CANTRANSPORT_H__
