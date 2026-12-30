#ifndef __APPLICATION__PORTS__TRANSPORTPORT_H__
#define __APPLICATION__PORTS__TRANSPORTPORT_H__

#include <functional>

#include "RR32Can/messages/CanFrame.h"
#include "RR32Can/messages/Data.h"
#include "RR32Can/messages/Identifier.h"

namespace application {
namespace ports {

/*
 * \brief A bidirectional CAN-frame transport.
 *
 * The application talks only to this port. CAN and WiFi are interchangeable
 * adapters; the protocol layer does not know which one is active.
 */
class TransportPort {
 public:
  using Frame = RR32Can::CanFrame;
  using ReceiveHandler = std::function<void(const Frame&)>;

  virtual ~TransportPort() = default;

  /// Start the transport. Returns whether it could be started.
  virtual bool start() = 0;

  /// Stop the transport.
  virtual void stop() = 0;

  /// True when the transport is running and able to carry frames.
  virtual bool isOperational() const = 0;

  /// Queue or transmit a frame. Returns false if it could not be sent.
  virtual bool send(const RR32Can::Identifier& id, const RR32Can::Data& data) = 0;

  /// Poll for received frames. Called on the application loop.
  virtual void loop() = 0;

  /// Human-readable transport name for diagnostics.
  virtual const char* name() const = 0;

  virtual void setReceiveHandler(ReceiveHandler handler) { receiveHandler = std::move(handler); }

 protected:
  void deliver(const Frame& frame) {
    if (receiveHandler) {
      receiveHandler(frame);
    }
  }

 private:
  ReceiveHandler receiveHandler;
};

}  // namespace ports
}  // namespace application

#endif  // __APPLICATION__PORTS__TRANSPORTPORT_H__
