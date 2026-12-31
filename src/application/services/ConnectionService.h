#ifndef __APPLICATION__SERVICES__CONNECTIONSERVICE_H__
#define __APPLICATION__SERVICES__CONNECTIONSERVICE_H__

#include "application/model/Settings.h"
#include "RR32Can/messages/CanFrame.h"
#include "application/ports/TransportPort.h"

namespace application {
namespace services {

/*
 * \brief Owns the active transport and performs channel switching.
 *
 * All outgoing frames go through send(); incoming frames are forwarded to the
 * configured frame handler regardless of which transport delivered them.
 */
class ConnectionService {
 public:
  using Channel = application::model::Settings::CommunicationChannel_t;
  using FrameHandler = application::ports::TransportPort::ReceiveHandler;

  ConnectionService(application::ports::TransportPort& canTransport,
                    application::ports::TransportPort& wifiTransport);

  /// Select the initial channel and start the corresponding transport.
  void begin(Channel initialChannel);

  /// Request a channel change. Stops the old transport and starts the new one.
  void setChannel(Channel channel);
  Channel channel() const { return desiredChannel; }

  void loop();

  /// Send a frame on the active transport. Returns false if none is available.
  bool send(const RR32Can::CanFrame& frame);

  bool isCanOperational() const { return canTransport.isOperational(); }
  bool isWifiOperational() const { return wifiTransport.isOperational(); }

  /// Set the handler called for frames received on the active transport.
  void setFrameHandler(FrameHandler handler);

 private:
  void applyChannel(Channel channel);
  application::ports::TransportPort& activeTransport();

  application::ports::TransportPort& canTransport;
  application::ports::TransportPort& wifiTransport;
  Channel desiredChannel = Channel::CAN;
  FrameHandler frameHandler;
};

}  // namespace services
}  // namespace application

#endif  // __APPLICATION__SERVICES__CONNECTIONSERVICE_H__
