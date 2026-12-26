# RR32CanSwitchboard
Sketch for a Switchboard talking the Maerklin CAN protocol based on the ESP32 NodeMCU-Board.

## CI Status

* Linux Unittest Build
![CI](https://github.com/deltaphi/RR32CanController/workflows/CI/badge.svg?branch=master&event=push)

* Embedded Build
![PlatformIO CI](https://github.com/deltaphi/RR32CanController/workflows/PlatformIO%20CI/badge.svg?branch=master&event=push)

* Windows Unittest Build
![Windows CI](https://github.com/deltaphi/RR32CanController/workflows/Windows%20CI/badge.svg?branch=master&event=push)

## Software

This project is built using PlatformIO. It makes use of some features that may
not be easily portable to other Arduino-supported MCUs.

### Library Notes

This project makes use of several libraries. Versioned links to those libraries
are available as git submodules. Note that for seom libraries, using forks from
the same source as this project may be required.

Note that the CAN driver from the lib directory *must not* be present when you
want to compile using the ESP32-IDF driver. Otherwise, the Controller will just
attempt to sit there without sending queued messages or receiving any messages
transmitted on the bus.

### WiFi

This sketch only supports runtime-selection of CAN connection vs. WiFi
connection. The WiFi connection information (SSID, Password, IP of CAN-Gateway)
must be hardcoded.

To support hardcoding, a template file "_wificonfig.h" is provided. Copy the
template to "wificonfig.h" and adjust the configuration information to your
needs.

### CAN failure indication

CAN startup failures toggle the board LED every 250 ms without blocking the UI.
Both CAN drivers use this indication. Successful startup or shutdown clears it.
Configure `CAN_ERROR_LED_PIN` (default GPIO 2; `-1` disables indication) and
`CAN_ERROR_LED_ACTIVE_HIGH` (default `1`; use `0` for active-low LEDs) in
`src/config.h` or through build definitions.

### Class generator

Run `python3 classmaker.py --root src --filename application/model/new_model.h`.
Directories are created as needed. This generates `new_model.h` and
`new_model.cpp` with class `NewModel` in namespace `application::model`.
Existing files are not overwritten. Camel-case stems retain their internal
capitals (`canManager` becomes `CanManager`).

### Menuing

#### General concept

General: Shift + Direction Change enters the menu (cycles through menus) or leaves the menu without applying any changes.

Menu Levels:

* Level 0/Default: Loco Control
* Level 1: Loco List
* Level 2: Settings Menu

#### Menuing for Accessories

Menuing is required to map turnout input buttons to turnouts or action lists.

Use **Settings → Turnout mapping** to map a red/green button pair to a
turnout or action-list base address. Both buttons share a mapping.

* Select a turnout button; the display shows its zero-based index and direction
  (even indices are green, odd indices red, matching the current wiring).
* Turn the encoder to choose the human-readable turnout or action-list number.
* Press F0 to switch between turnout and action-list mapping.
* Press the encoder to commit the edited mapping to RAM.
* Press Shift+encoder to save committed mappings to persistent storage and
  return to Settings. An uncommitted edit is not saved.
* Selecting another button discards the current uncommitted edit.

Action lists are created through the `actionList` console command. If the
database is empty, action-list mode displays "No action lists" and cannot
commit a mapping; F0 returns to turnout mode.

#### Menuing for Engine Control

Menuing is required for selecting an engine to control. This involves the following usecases:

* Select locally known engine
    * Show list of locally known Engines
    * Select engine
    * Selected Engine is now the active engine

* Select locally unknown engine
    * Verify that at least one local slot for an engine is open
    * If not:
        * Promt the user to remove an engine from the local database to be able to download a new one.
        * Show list of locally known Engines
        * Select an engine.
        * Selected Engine is marked for replacement
    * If yes:
        * Empty engine slot with lowest index is marked for replacement
    * Download list of Engines & total number of known engines from the master controller.
    * Either: Select engine from the master list
        * Details of Selected engine are downloaded.
    * Either: Scroll up/down beyond the currently known set of engine names.
        * If the engine name is unknown, download list of engines from the master controller.
    * Once the download is complete, the selected engine is now the active engine

#### Encoder Acceleration for Engine Control

Formula for acceleration curve: y = m*x + c. x is the time since the last rotation in the same direction,
y is the number of actual increments to apply.

The acceleration is linear. It should be set up so that there is a cutoff at 500ms (no acceleration when
increments are more than half a second apart) and that an "immediate" half rotation (e.g., within 50ms)
hits the opposite end of engine velocity.

Thus, boundary conditions for an encoder with 24 increments per rotaton are:
1 Tick = m*500ms + c
kMaxEngineVelocity Ticks / 12 increments = m * (50ms / 12 increments) + c

Formulas for calculating m and c:

m = (y1 - y2)/(x1 - x2) = (1 - (kMaxEngineVelocity/12))/(500 - (50/12)) = -0.16

c = y1 - m*x1 = 84.03


#### Settings Menu

Menu Entries:

* Turnout mapping
* Action list mapping
* Default connection settings
* WiFi settings

##### Turnout Mapping

When in the Turnout mapping menu:

* Press a button (red or green) for a turnout
* Display shows the zero-based button index and its green/red direction (line 1)
* Display shows human-readable number of currently mapped turnout
* Use encoder to adjust the number of the turnout
* pressing F0 switches between turnout and action-list mapping
* pressing the encoder commits the mapping to RAM
* pressing another turnout button switches to settings for that button
* pressing shift + encoder saves committed mappings and returns to Settings.

Possible extension: Use the function buttons to increase/decrease in steps of 10


### Unit Testing

This project includes a CMake project.
The CMake project is purely used to run unit tests for some parts of the code on your development machine.
You do not need to deal with unit tests (or the CMake project) unless you want to actively develop the software.
To use the CMake project, create an out-of-tree build directoy (in-tree build will confuse the Automagic of PlatformIO).
Unit testing requires a C++20-capable compiler on your desktop operating system.

## Hardware

### PCB

There is a KiCAD PCB design included for turning this project into a handheld device.
The PCB is designed for the [Strapubox 2090 case](https://www.reichelt.de/kunststoffgehaeuse-129-x-40-x-26-mm-sp-2090-sw-p33828.html?&trstct=pos_0).
