#ifndef __ADAPTERS__WIFI__WIFITRANSPORT_H__
#define __ADAPTERS__WIFI__WIFITRANSPORT_H__

#include "application/ports/TransportPort.h"
#include "hal/wifiManager.h"

namespace adapters {
namespace wifi {

/*
 * \brief Adapts the WiFi CAN gateway client to TransportPort.
 */
class WifiTransport : public application::ports::TransportPort {
 public:
  void begin() { setupWifi(); }

  bool start() override {
    startWifi();
    return true;
  }
  void stop() override { stopWifi(); }
  bool isOperational() const override { return isWifiAvailable(); }
  bool send(const RR32Can::Identifier& id, const RR32Can::Data& data) override {
    if (!isOperational()) {
      return false;
    }
    WiFiSendPacket(id, data);
    return true;
  }
  void loop() override {
    WifiInputLoop([this](const Frame& frame) { deliver(frame); });
  }
  const char* name() const override { return "WiFi"; }
};

}  // namespace wifi
}  // namespace adapters

#endif  // __ADAPTERS__WIFI__WIFITRANSPORT_H__
