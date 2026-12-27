# Working on RR32CanController

## Layout

- ESP32 Arduino firmware is built with PlatformIO and C++20. Run build commands
  from the repository root, not `Hardware/`.
- `src/main.cpp` wires the application, HAL and RR32Can callbacks together.
- `src/application/` contains models, controllers and existing console commands.
- `src/hal/` contains ESP32 GPIO, CAN, display, serial and storage integrations.
- `src/config.h` defines hardware capabilities and pin mappings;
  `include/RR32Can_config.h` configures the CAN library.
- `Hardware/` contains board designs and wiring documentation.
- `test/sil/` is the CMake/GoogleTest host test harness, with Arduino/HAL mocks.
- `.pio/` and `build/` are generated. Do not edit downloaded library sources to
  implement application changes. Dependencies are pinned in `platformio.ini`.

## Build and verification

Firmware environments:

| Environment | `HARDWARE_VERSION` |
|---|---|
| `esp32-prototype-v1` | 1: first prototype |
| `esp32-prototype-v2` | 2: second prototype |
| `esp32-handheld` | 3: handheld with GPIO buttons |
| `esp32-encoder-only` | 4: encoder and pushbutton, serial UI |

Use `pio run -e <environment>` to build; add `-t upload` only when hardware
upload is requested. Serial monitoring uses `pio device monitor -b 115200`.
Shared settings live in `[env]`; each environment explicitly selects its profile.
Version 0 is an incomplete manual-configuration placeholder.

For host tests:

```sh
pio pkg install -e esp32-prototype-v1
cmake --preset Linux
cmake --build --preset build-Linux
ctest --test-dir build --output-on-failure
```

The `Linux` preset also works with the native compiler on macOS. CMake downloads
GoogleTest during configuration and reads RR32Can headers/sources from
`.pio/libdeps/esp32-prototype-v1/RR32CanLibrary`; update those paths when renaming
the environment.
Use the Windows presets for the configured Visual Studio generator.

`ApplicationSilTest` covers application/CAN/status behavior. `EncoderHardwareTest`
builds the encoder-only input path and tests default-locomotive persistence with
a host NVS substitute. Add new test files to `test/sil/CMakeLists.txt`.
Application sources are globbed at configure time: rerun configuration after
adding application source files.

Build affected firmware profiles and run relevant host tests after changes.
Do not claim hardware/CAN-bus verification from a successful software build.
If `pio` has a broken Python shebang, check for a working
`~/.platformio/penv/bin/pio` before changing the environment.

## Behavior and architecture

- Keep CAN calls and controller mutations on the main Arduino task. New serial
  commands in `hal/LocoConsole` cross tasks as copied requests through a bounded
  queue; serial output is queued separately to avoid blocking encoder polling.
- RR32Can permits one configuration download at a time. Coordinate list,
  selection and menu downloads through `MasterControl::configBusy()` and the
  external-download flag. Detach the parser when finishing or aborting.
- The active locomotive and persisted startup default are independent.
  `loco save` explicitly writes the active locomotive's name to NVS;
  `loco forget` deletes only the saved default. Ordinary selection and failed
  startup downloads must not overwrite or erase it.
- The versioned NVS key is `rr32-controller/loco-v1`; full locomotive information
  is downloaded, not persisted. Preserve record validation and failure reporting.
- Wait for valid locomotive details and speed/direction synchronization before
  enabling encoder control. Discard rotation and button edges during loading.
- The encoder pushbutton sends a stop followed by direction reversal. The
  encoder-only profile must not initialize GPIOs for absent buttons or displays.
- `loco list` streams the complete list independently of menu storage, preserving
  the active/default selection. Report partial, timed-out or dropped output as
  incomplete, not successful.
- See `Hardware/EncoderOnly/README.md` for wiring, commands and bench checks.

## Editing

Follow surrounding C++ style and `.clang-format`. Keep board-specific decisions
in the hardware profile/HAL, and reuse controller operations between menus and
serial commands. Preserve existing hardware profiles and unrelated user changes.
Use host mocks for deterministic timing and failure cases rather than introducing
ESP32 dependencies into application logic.
