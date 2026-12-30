# Software architecture

The firmware is organized around ports, services and adapters.

## Ports

Application code depends on interfaces, not hardware libraries:

- `application/ports/TransportPort.h` — a bidirectional CAN-frame transport.
- `application/ports/Storage.h` — persistence for settings, turnout maps and
  action lists.

## Services

- `ConnectionService` owns the active transport. CAN and WiFi are started and
  stopped behind one interface, outgoing frames are routed to the selected
  transport, and incoming frames are forwarded to the protocol layer.
- `SettingsService` owns user settings and persistence policy.
- `AccessoryService` owns turnout mappings, action lists, execution and their
  storage. The console and UI call this service instead of mutating models or
  storage directly.

## Adapters and composition

- `adapters/can/CanTransport` wraps the ESP32 CAN driver.
- `adapters/wifi/WifiTransport` wraps the WiFi CAN gateway client.
- `hal/storage/*` implement the storage ports using SPIFFS.
- `main.cpp` is the composition root: it wires adapters into services and
  connects the RR32Can protocol station to the active transport.

## UI and serial

The existing controller screens and serial console remain at the edge of the
application. They call the services rather than owning transport or storage
state. `MasterControl` is being reduced to a UI/protocol coordinator as
controllers are moved onto services incrementally.
