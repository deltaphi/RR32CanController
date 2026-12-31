#include "application/services/ConnectionService.h"

#include <cstdio>

namespace application {
namespace services {

ConnectionService::ConnectionService(application::ports::TransportPort& canTransport,
                                     application::ports::TransportPort& wifiTransport)
    : canTransport(canTransport), wifiTransport(wifiTransport) {}

void ConnectionService::begin(Channel initialChannel) {
  desiredChannel = initialChannel;
  applyChannel(initialChannel);
}

void ConnectionService::setChannel(Channel channel) {
  if (desiredChannel != channel) {
    desiredChannel = channel;
    applyChannel(channel);
  }
}

void ConnectionService::applyChannel(Channel channel) {
  if (channel == Channel::CAN) {
    wifiTransport.stop();
    canTransport.start();
  } else {
    canTransport.stop();
    wifiTransport.start();
  }
  printf("Connection channel: %s\n", channel == Channel::CAN ? canTransport.name() : wifiTransport.name());
}

void ConnectionService::loop() {
  activeTransport().loop();
}

bool ConnectionService::send(const RR32Can::CanFrame& frame) {
  auto& transport = activeTransport();
  if (!transport.isOperational()) {
    printf("No active communication channel available (%s).\n", transport.name());
    return false;
  }
  return transport.send(frame.id, frame.data);
}

void ConnectionService::setFrameHandler(FrameHandler handler) {
  frameHandler = handler;
  auto forward = [this](const RR32Can::CanFrame& frame) {
    if (frameHandler) {
      frameHandler(frame);
    }
  };
  canTransport.setReceiveHandler(forward);
  wifiTransport.setReceiveHandler(forward);
}

application::ports::TransportPort& ConnectionService::activeTransport() {
  return desiredChannel == Channel::CAN ? canTransport : wifiTransport;
}

}  // namespace services
}  // namespace application
