# Code review and repair instructions

## Review baseline

- Repository: RR32CanController
- Commit: `768e1ed14e228c84e7e24fa0194aa39556fa88c7`
- Review date: 2026-12-27
- Findings: **38**, numbered R01–R38.
- Paths below are relative to the repository root. Function names are the primary location references; line numbers refer to the reviewed revision.
- Scope: first-party firmware, application models/controllers, storage, console commands, configuration, desktop tests, class generator, and build/CI integration. Installed dependency code was inspected where necessary to establish the behavior of calls made by this project.
- Limits: this is not an exhaustive audit of third-party libraries or an electrical/PCB design review. No physical controller, gateway, CAN bus, or power-loss test was available. Findings marked “inspection” follow from source behavior; they are not claimed as device reproductions. A review cannot establish that no other defects exist.

## Verification performed

| Check | Result |
|---|---|
| `cmake --build build -j 4` | Passed using the existing local dependencies; first-party printf-format warnings appeared. |
| `ctest --test-dir build --output-on-failure` | Passed: one CTest executable containing the current desktop tests. |
| `python3 -B -m unittest discover -s test -p 'test_*.py'` | Passed: four tests. |
| Eight additional temporary desktop probes | Confirmed R01 (empty-list acceptance), R03, R16, R20, R21, R23, R27, and R31. |
| `pio run -e esp32dev` | Could not start: `/opt/homebrew/bin/pio` refers to missing Python `/opt/homebrew/Cellar/platformio/6.2.0_1/libexec/bin/python`. This is a local environment blocker, not evidence that the firmware fails to compile. |

Temporary probes were placed at `/private/tmp/opencode/rr32-review-probes.cpp`, outside the repository. They assert the observed defective behavior to confirm the review; production regression tests should assert the corrected behavior described below. Firmware sources were not changed during this review.

## Instructions for the implementing model

1. Read the finding and its referenced functions before editing.
2. Fix one finding or one explicitly related group at a time.
3. Use the existing architecture and naming. Do not rewrite the application wholesale.
4. Add the regression checks listed under each finding. A check must assert the desired behavior, not preserve the bug.
5. After application changes, rebuild and run the desktop suite. After HAL/configuration changes, also build the firmware with a working PlatformIO installation.
6. Preserve existing stored data through an explicit migration when changing file formats. Do not silently erase preferences.
7. Treat `HumanTurnoutAddress` as **one-based** and `MachineTurnoutAddress` as **zero-based**. Neither wrapper validates its input.
8. For action lists, introduce a dedicated index/count type and a documented finite database limit. Do not use a turnout-address wrapper as a substitute for validating an action-list index.
9. Complete R01–R05 together before considering action-list execution robust. Serialize command handling as described in R04 before relying on iterators being stable.

Priority meanings: **High** = memory errors, lost control commands, persistent data loss, or serious connectivity failure; **Medium** = incorrect feature behavior or important robustness defect; **Low** = tooling/diagnostic/maintenance defect.

## Action lists and console mutation

### R01 — High — Action-list execution dereferences invalid or empty lists

**Location:** `src/application/controller/ActionListControl.cpp`, `requestActionList()` (lines 68–77), `loop()`, `performAction()`; `src/application/model/ActionListModel.cpp`, `printActionList()`.

**Evidence/impact:** `requestActionList()` advances an iterator without checking the index and dereferences it. An in-range empty list is accepted; the next `loop()` calls `performAction()` on its `end()` iterator. Empty entries can be created by sparse console updates, an update with zero actions, or a truncated preferences file. Turnout buttons call this API without the console's bounds check. `printActionList()` has the same unchecked-index pattern. Empty-list acceptance was reproduced.

**Fix steps:**
1. Check that the database is initialized and `index < db->size()` before advancing.
2. Reject an empty selected list, leaving the processor inactive. Alternatively, define an empty list as an immediate successful no-op; never call `performAction()` for it.
3. Validate before changing `currentActionList` or `currentAction`.
4. Apply an equivalent bounds check to `printActionList()`.
5. Make the caller distinguish an invalid list from a busy processor instead of always printing “already active.”

**Verification:** Empty database, index equal to size, index greater than size, and an empty entry must not crash or transmit packets. A valid two-action list must send exactly four correctly ordered on/off packets.

### R02 — High — Console numbers are converted before semantic validation

**Location:** `src/application/ConsoleApplications/actionList.cpp`, `ActionListMain()` and `SetActionList()`; `src/application/ConsoleApplications/switchTurnout.cpp`, `TurnoutMain()`.

**Evidence/impact:** Argtable checks integer syntax but the application does not check ranges. A human index of zero becomes an unsigned machine index of `UINT32_MAX`; negative and very large values also enter unsigned address conversion. `SetActionList()` then resizes/advances using that value. Large indices can exhaust ESP32 memory; zero can overflow `index + 1` before an invalid iterator advance. Turnout addresses and directions are also accepted outside the advertised ranges.

**Fix steps:**
1. Validate signed parsed integers before casting or constructing address objects.
2. Require action-list numbers in `1..kMaxActionLists`, with a finite RAM-appropriate maximum used consistently by storage and menus.
3. Require turnout numbers within the supported human range (currently 1..320).
4. Require the documented directions (currently 0 or 1 for these commands).
5. Validate every pair and the total action count before resizing or clearing any list.
6. Build a temporary list, then replace the old list only after all inputs pass.

**Verification:** Try zero, negative values, `INT_MAX`, out-of-range directions, and a malformed later pair. Each must return an error, send no packets, and preserve the original database.

### R03 — Medium — Action-list counts and requested indices truncate to eight bits

**Location:** `src/application/model/ActionListModel.h`, `getNumActionLists()`; `src/application/controller/ActionListControl.h`, `requestActionList(uint8_t)`; corresponding callers.

**Evidence/impact:** The database and persistence permit more than 255 entries, while the getter and execution API use `uint8_t`. At 256 entries, the reported count becomes zero; an execution request for machine index 256 becomes index zero. Count wrapping was reproduced.

**Fix steps:**
1. Use one suitable index type throughout; use `size_t` for container sizes or a checked wider type.
2. Remove implicit narrowing at console and turnout call sites.
3. Enforce the R02 database limit during loading and creation. If the chosen maximum is below 256, reject larger databases explicitly rather than wrapping.

**Verification:** Boundary counts 255/256/257 must either work consistently or be rejected by the documented limit. A large index must never execute list zero accidentally.

### R04 — High — Console commands race the main loop and can invalidate active iterators

**Location:** `src/hal/ConsoleManager.cpp`, `ConsoleTask()` / `StartTask()`; `src/application/ConsoleApplications/actionList.cpp`, `SetActionList()` / `ExecuteActionList()` / `SaveActionLists()`; `src/application/controller/ActionListControl.*`; `src/application/ConsoleApplications/switchTurnout.cpp`.

**Evidence/impact:** Commands run in a separate FreeRTOS task but directly access the same `std::list` database and processor state used by the Arduino loop. `SetActionList()` clears list nodes that the processor may currently reference. This invalidates an active iterator even if individual accesses are later protected by a mutex. Console turnout commands also transmit through shared station/transport state concurrently with main-loop connection changes.

**Fix steps:**
1. Parse console input into an owned command message and queue it to the main loop.
2. Perform database edits, execution requests, and station transmissions on the main-loop owner task.
3. Reject editing an active list until its final release is sent, or execute an immutable snapshot copied at request time.
4. Save an owner-task snapshot rather than traversing a concurrently mutable database.
5. Implement console turnout pulses as queued nonblocking on/off work instead of independently sending from the console task.

**Verification:** Start a list, request replacement of that same list during its on pulse, and verify an exact matching off packet plus a deterministic edit result. Stress repeated execute/set/save requests while the main loop runs.

### R05 — High — Action-list button mappings allow an invalid partner and reverse direction labels

**Location:** `src/application/controller/TurnoutMenu.cpp`, `updateEncoderLimits()`; `src/application/controller/Turnout.cpp`, `handleButton()` and `handleMultiturnout()`.

**Evidence/impact:** A paired button mapping stores a base list index; one direction adds one. The menu permits the last list as a base, so its partner refers past the database. A database with one list is also treated as sufficient. Separately, even buttons are displayed as green and single-turnout mode treats them as green, but multi-turnout mode passes RED for even buttons, selecting the opposite offset.

**Fix steps:**
1. Keep the existing “base plus adjacent partner” contract explicit: green selects the base, red selects base + 1.
2. Compute button direction once with the same even/odd convention for both modes.
3. For paired mapping, require at least two usable lists and limit the machine base to at most `size - 2` (human maximum `size - 1`).
4. Reject a pair containing an unusable/empty list according to R01's policy.
5. Revalidate stored mappings at execution time in case the database changes.

**Verification:** Test zero, one, two, and three lists. With two distinguishable lists, button 0 must execute the base and button 1 its partner. The final unpaired entry must not be selectable as a base.

## Persistence

### R06 — High — Settings comparison compares the pointer, and only one byte

**Location:** `src/hal/storage/Settings.cpp:34–35`, `Settings::store()`.

**Evidence/impact:** `memcmp(&data, &tmpData, sizeof(Settings) != 0)` compares the bytes of a pointer variable with the settings object. Its length is the boolean result of `sizeof(Settings) != 0`, i.e. one byte. This can unnecessarily rewrite unchanged settings or incorrectly skip a changed value.

**Fix steps:**
1. Compare actual settings fields: currently `data->communicationChannel != tmpData.communicationChannel`.
2. Keep the full-size load-success check.
3. Reject a null `data` pointer before dereferencing or writing it.
4. Prefer field comparison to raw struct comparison, avoiding padding dependence.

**Verification:** An unchanged setting causes no write; each CAN/WIFI transition causes one write and survives reload.

### R07 — High — Preferences loaders accept partial or invalid data and mutate live state

**Location:** `src/hal/storage/Settings.cpp`, `loadData()` / `load()`; `src/hal/storage/TurnoutMap.cpp`, `load()`; `src/hal/storage/ActionListDB.cpp`, `load()`.

**Evidence/impact:** Settings report any nonzero read as success. Turnout-map loading reports success regardless of byte count. Both read directly into live objects. Action-list loading clears the existing database before validation, retains partial/empty lists after short reads, and still returns true. Enum values, addresses, counts, and directions are not validated. Invalid communication-channel bytes leave `activateCommunicationChannel()` with no matching case.

**Fix steps:**
1. Read into temporary settings/map/database objects.
2. Require complete headers and records; return failure immediately for truncation.
3. Validate channel and mapping enums, address ranges, directions, list counts, and lengths using R02's limits.
4. Validate multi-list references after both databases are loaded.
5. Assign/swap into live state only after the entire file succeeds.
6. Preserve defaults or the previous valid state on failure and report a useful error.

**Verification:** Test every truncation boundary, invalid enum values, oversized count fields, invalid addresses, and valid round trips. Failure must not partially replace live state.

### R08 — High — Preference saves truncate the only copy and ignore write failures

**Location:** All three `src/hal/storage/*.cpp` `store()` implementations; storage callback interfaces and callers.

**Evidence/impact:** Files are opened with `"w"` before a complete replacement exists. Short writes are only printed, and the `void` interfaces cannot report failure to menus or `SaveActionLists()`. Full storage or an interrupted write can destroy previously valid settings. The console reports success regardless.

**Fix steps:**
1. Serialize to a temporary file and verify every write count.
2. Close and validate that file before replacing the previous version.
3. Use the filesystem's supported rename/backup protocol; verify its behavior on SPIFFS rather than assuming a desktop-style atomic overwrite.
4. Keep a recoverable old copy until replacement is complete.
5. Return a success/failure status through the callback interfaces and propagate it to UI/console.

**Verification:** Inject short writes and failures before/during replacement. On the next boot, either the previous complete version or the new complete version must load; an unsuccessful save must be reported.

### R09 — Medium — Action-list loader reads an uninitialized accumulator

**Location:** `src/hal/storage/ActionListDB.cpp:29–32`, subsequent `totalReadBytes += readBytes`.

**Evidence/impact:** `totalReadBytes` is never initialized before addition, which is undefined behavior. The final log prints `readBytes` from the last read instead of the accumulated total.

**Fix steps:** Initialize `totalReadBytes = 0`, use it consistently in the final diagnostic, and print it with `%zu`.

**Verification:** Load a valid multi-record file; the diagnostic total must match the bytes consumed. Compile the storage implementation with uninitialized-variable warnings enabled.

## Communications

### R10 — High — TCP input assumes a whole frame is available after one byte arrives

**Location:** `src/hal/wifiManager.cpp:85–108`, `WifiInputLoop()`.

**Evidence/impact:** `available()` only checks for some bytes. The code then reads four identifier bytes, one DLC byte, and eight payload bytes without checking returned counts. TCP may split those bytes arbitrarily. A timeout processes an incomplete frame, and later bytes are interpreted as the next identifier. Blocking reads also delay input polling and accessory releases.

**Fix steps:**
1. Maintain a persistent 13-byte receive buffer and a count of received bytes.
2. Read only currently available bytes; dispatch only when all 13 bytes have arrived.
3. Validate DLC <= 8 before dispatch.
4. Reset partial-frame state when the connection closes or a documented frame timeout expires.
5. Process a bounded number of complete frames per loop to balance traffic and input responsiveness.

**Verification:** Feed a frame split at every byte boundary, multiple frames in one read, a delayed tail, invalid DLC, and disconnect mid-frame. Dispatch each valid frame exactly once without blocking the main loop waiting for bytes.

### R11 — High — WiFi availability does not reflect gateway connectivity or recover TCP failure

**Location:** `src/hal/wifiManager.cpp`, `wifiEventHandler()`, `isWifiAvailable()`, `stopWifi()`, `WiFiSendPacketTCP()`.

**Evidence/impact:** The GOT_IP handler ignores `tcpSocket.connect()`'s result and sets `wifiConnected = true` anyway. A gateway outage after association does not necessarily produce a WiFi event; the code has no TCP reconnect path. `write()` results are ignored. `stopWifi()` relies on a later event to clear availability and does not stop the UDP socket.

**Fix steps:**
1. Track requested enablement, WiFi/IP readiness, and gateway/TCP readiness separately.
2. Report usable communication only after gateway connection succeeds.
3. Detect disconnects and reconnect with a bounded nonblocking retry schedule.
4. Handle short/failed writes without silently discarding the remainder or splitting frame order.
5. On explicit stop, clear readiness immediately, close both sockets, and reset pending frame state.

**Verification:** Test a reachable access point with an absent gateway, gateway restart without WiFi loss, short writes, and explicit shutdown. Availability must match reality and recovery must occur without reboot.

### R12 — High — WiFi event callbacks manipulate shared sockets and state concurrently

**Location:** `src/hal/wifiManager.cpp`, global `wifiConnected`, `tcpSocket`, `udpSendSocket`, `wifiEventHandler()`; `src/main.cpp`, transport use.

**Evidence/impact:** ESP32 WiFi event callbacks execute on an event task. The handler opens sockets and writes a plain shared boolean while the Arduino loop reads/uses/stops the same objects. The console currently introduces another caller as described in R04. There is no ownership or synchronization protocol; a delayed GOT_IP event can also act after a stop request.

**Fix steps:**
1. Make the event callback enqueue a small event and return.
2. Own all socket lifecycle and I/O in the main loop.
3. Discard stale connection events when WiFi is no longer requested, using an enable flag or generation identifier.
4. Do not treat `volatile` as a fix for shared object access.

**Verification:** Rapidly switch CAN/WIFI while delivering connect/disconnect events and pending I/O. No socket operation may execute on the event/console task or reopen a deliberately disabled transport.

### R13 — High — CAN receive/transmit do not validate frame shape before copying/dispatch

**Location:** `src/hal/canManager.cpp:233–258`, receive conversion and `SendPacket()`; receive flag macros.

**Evidence/impact:** Receive copies `message.data_length_code` bytes without checking it against the eight-byte TWAI payload. Send similarly trusts `data.dlc` when copying into an eight-byte destination. Normal library-generated frames use valid lengths, but the boundary itself is unsafe for an invalid DLC. Standard and remote frames are also passed to the Märklin parser even though the comment says remote frames are not used; the defined flags are only used in logging.

**Fix steps:**
1. Reject non-extended and RTR frames before protocol dispatch.
2. Reject lengths greater than `RR32Can::CanDataMaxLength` before copying on both paths.
3. Apply equivalent filtering for the alternative SJA1000 path.
4. Keep the nonblocking/no-message receive path and return a clear failure for invalid outgoing data.

**Verification:** Inject standard, RTR, valid extended, DLC 8, DLC 9, and DLC 15 frames through mocks. Only valid extended data frames may reach the station; no invalid-length copy may occur.

### R14 — High — CAN bus-off has no recovery path and is not reported as an error

**Location:** `src/hal/canManager.cpp`, `loop()` status handling and `startCan()`; `src/main.cpp`, status-LED policy.

**Evidence/impact:** Any state other than `TWAI_STATE_RUNNING` clears `canBusActive`, but `canEnabled` remains true. `startCan()` then returns early. No code initiates bus-off recovery or restarts after recovery, and `hasError()` is not updated for this state or status-query failure. A bus fault can leave control unavailable indefinitely with the error LED off.

**Fix steps:**
1. Implement explicit installed/stopped/running/bus-off/recovering state handling.
2. On bus-off, mark the error and initiate recovery according to the installed TWAI API.
3. Once recovery completes, restart the driver and clear the error only after successful operation.
4. Handle failed status calls by reporting unavailable/error rather than preserving a stale active state.
5. Ensure switching transport and retrying cleanup are compatible with this state machine.

**Verification:** Mock running → bus-off → recovering → stopped → running, plus failed recovery/start calls. The LED/error state must remain asserted while unusable, and communication must recover without reboot.

### R15 — High — Transport changes can separate an accessory's on/off packets

**Location:** `src/main.cpp`, `loop()` / `activateCommunicationChannel()`; `src/application/controller/Turnout.cpp`; `src/application/controller/ActionListControl.cpp`.

**Evidence/impact:** Changing Settings immediately stops one transport and activates another. A held turnout button or active action list may have sent its on packet on the old connection, while its matching off packet is later sent on the new connection or dropped. These connections are not guaranteed to reach the same station. The application marks the new channel selected even if driver transition fails.

**Fix steps:**
1. Track outstanding accessory on commands and their owning transport.
2. Before switching, finish or explicitly release outstanding pulses over the old transport.
3. Defer the switch while releases are pending; handle failure visibly rather than pretending the transition completed.
4. Prevent new accessory work from starting during the transition.
5. Make activation return a result and distinguish requested channel from successfully active channel.

**Verification:** Switch transport halfway through an action-list pulse and while a turnout button is held. Every emitted on packet must receive a matching off packet on its original transport before normal switching completes.

## Locomotive control

### R16 — High — Encoder overshoot clamps locally but does not transmit the clamped speed

**Location:** `src/application/controller/LocoControl.cpp:60–125`, `checkEncoder()`.

**Evidence/impact:** Negative and above-maximum values enter clamp branches, but transmission occurs only inside the in-range `else` block. Turning quickly below zero can set the local encoder to zero while leaving the locomotive running at its previous speed. This was reproduced with velocity 10 and encoder position -1: no speed packet was sent.

**Fix steps:**
1. Compute acceleration and clamp the resulting position.
2. Synchronize the encoder/last-position state as needed.
3. Place the final speed-change comparison and transmission after the clamp branches, so all changed final values can be sent.

**Verification:** Overshoot below zero must send zero speed; overshoot above maximum must send maximum speed. Repeated stationary loops must not send redundant updates.

### R17 — Medium — Acceleration clears its own direction history and uses an incorrect cutoff curve

**Location:** `src/application/controller/LocoControl.cpp`, `checkEncoder()` acceleration block; `src/application/model/InputState.h`, `loadEncoderPosition()`; `README.md`, acceleration boundary conditions.

**Evidence/impact:** After an accelerated step, `checkEncoder()` calls `loadEncoderPosition()`, which resets the remembered direction to NOROTATION. The next same-direction physical step therefore cannot accelerate; continuous rotation alternates between accelerated and unaccelerated steps. Also, the hardcoded slope `-0.16` gives about 4.19 additional ticks at 499 ms, immediately dropping to zero additional ticks at 500 ms, contrary to the documented one-tick slow boundary. The documented slope is itself over-rounded and should not be copied as an exact implementation constant.

**Fix steps:**
1. Separate programmatic position synchronization from acceleration-history reset.
2. After an acceleration adjustment, preserve the current physical direction as the remembered direction.
3. Continue resetting direction history for menu entry and externally imposed speed changes; synchronize received position changes through an appropriate helper.
4. Derive the curve from the documented endpoint values using floating-point arithmetic, rather than a two-decimal slope.
5. Explicitly distinguish total ticks from extra ticks: the encoder has already contributed the physical movement.
6. Document rounding and cutoff behavior and make it monotonic near both cutoffs.

**Verification:** Feed at least six consecutive same-direction rotations with identical fast intervals. Equivalent steps after the initial direction-establishing step must receive consistent acceleration. At and near 500 ms, movement must approach one total tick without a five-to-one discontinuity; a direction reversal must reset acceleration.

### R18 — Medium — Individual locomotive downloads have no failure timeout or same-engine retry

**Location:** `src/application/controller/MasterControl.cpp`, LOCODOWNLOAD state and `enterLocoDownload()`; `src/application/controller/LocoControl.cpp`, `setLocoInfo()` / `requestLocoFile()`.

**Evidence/impact:** Unlike the locomotive-list download, the individual-engine download only transitions when full details become available. Missing/aborted responses can leave “Fetching” indefinitely. Selecting the same name afterward returns false from `setLocoInfo()`; if details are still invalid, `enterLocoDownload()` goes idle instead of retrying.

**Fix steps:**
1. Track individual-download start time, completion, and failure.
2. On timeout/abort, detach the parser and show a failure state with a retry path.
3. Skip downloading a same-name engine only when its existing details are valid.
4. Finish/detach the station's config request on successful completion as well.

**Verification:** No response, malformed/aborted response, successful response, and retrying the same failed engine must all have deterministic outcomes. Verify no parser remains attached after leaving the operation.

### R19 — High — Incoming locomotive function indices reach an unchecked shift

**Location:** `src/application/controller/MasterControl.cpp`, `setLocoFunction()`; installed dependency `RR32Can/Locomotive.h`, `LocomotiveData::setFunction()`.

**Evidence/impact:** A received function index is passed directly into the dependency's `mask <<= function`. `FunctionBits_t` is `uint32_t`; indices >= 32 cause undefined behavior. Network/CAN input supplies the index, and this application boundary does not reject it.

**Fix steps:**
1. Check `functionIdx < std::numeric_limits<RR32Can::FunctionBits_t>::digits` before calling `setFunction()`.
2. If the application supports a smaller function range, also enforce that documented range.
3. Ignore/report invalid indices without mutating locomotive state.

**Verification:** Indices 0, the highest supported index, 32, and 255 must be handled without invalid shifts; invalid values must preserve all function bits.

## Menus, input, and display

### R20 — Medium — Generic menu maximum is a count rather than the last index

**Location:** `src/application/controller/AbstractMenu.cpp:9–12`, `begin()`; `SettingsMenu::getTotalMenuLength()`.

**Evidence/impact:** `limiter.setMax(getTotalMenuLength())` permits item 3 in a three-item Settings menu. The encoder can select a blank/nonexistent entry. Reproduced by selecting index 3.

**Fix steps:** Set maximum to `count > 0 ? count - 1 : 0`; explicitly disable selection for a zero-item menu. Keep the locomotive list's dynamically calculated limits consistent.

**Verification:** With three items, only indices 0..2 are selectable; scrolling downward at index 2 must keep the selection there.

### R21 — Medium — Clamping the menu encoder leaves `currentItem` invalid

**Location:** `src/application/controller/AbstractMenu.cpp:26–38`, `loop()`.

**Evidence/impact:** `currentItem` receives the raw position. The out-of-range branch clamps only the encoder through `loadEncoderPosition()`, which also consumes the position change. Therefore `currentItem` can remain -1 or too large indefinitely. Reproduced: encoder became 0 while the current item remained -1.

**Fix steps:**
1. Assign `currentItem = limitedValue` on both branches.
2. Keep encoder and consumed position synchronized.
3. Notify/update the display when the effective selection changes.
4. Validate selection again before calling `advanceMenu()`.

**Verification:** Scroll past either boundary, then immediately press the encoder. The actual boundary item must be selected and the displayed cursor must remain valid.

### R22 — High — Turnout-map bounds check permits the first invalid array index

**Location:** `src/application/model/TurnoutMap.cpp:23–32`, `rangeCheckedMapAt()`.

**Evidence/impact:** The guard uses `button > TURNOUT_MAP_LENGTH` instead of `>=` after converting the button to a pair index. A button equal to `TURNOUT_BUTTONS_COUNT` indexes one past the map. The zero-turnout configuration also has no valid fallback element, so `length - 1` is not a valid recovery.

**Fix steps:**
1. Reject button indices >= `TURNOUT_BUTTONS_COUNT` before conversion.
2. Handle an empty map explicitly without forming an invalid reference.
3. Prefer a checked result/pointer for invalid lookups; propagate failure to callers.
4. If preserving clamping for nonempty maps, use `>=` and document the fallback.

**Verification:** Check the last valid button, the first invalid button, 255, and zero-turnout hardware. Invalid access must not read or write adjacent memory.

### R23 — Medium — Turnout-key reset loops use the offset instead of the key count

**Location:** `src/application/model/InputState.cpp:20–22,37–39`, `reset()` / `resetAllEdges()`.

**Evidence/impact:** Default hardware has 40 turnout keys but both loops visit only `TURNOUT_BUTTONS_OFFSET` (8). Most keys are not reset, and most pending edges survive `resetAllEdges()`. The latter was reproduced.

**Fix steps:**
1. Iterate `for (auto& key : turnoutKeys)` in both functions.
2. Define the initial logical key state consistently with active-high pressed semantics.
3. Reset encoder history with `loadEncoderPosition(0)` rather than only `encoder.setPosition(0)`.

**Verification:** Set state/edges on every key, reset, and verify every entry, especially the last. Repeat with the hardware-2 count and an empty array.

### R24 — Medium — Input initialization exits before a complete shift-register scan

**Location:** `src/hal/Input.cpp`, `begin()` and `shiftIn_reset()`; installed `AsyncShiftIn` 1.0.0 initialization behavior.

**Evidence/impact:** `begin()` waits for `initialized`, which is set by any reset callback. AsyncShiftIn initializes at the end of a synthetic scan and its first loop enters the reset state before sampling input bits. Thus the supposed initial full sweep has not occurred when edges are cleared. Initial input states later appear as operational transitions.

**Fix steps:**
1. Track whether all configured input bits have actually been sampled.
2. Complete initialization only after the final bit of the first real scan, or the reset following that completed scan.
3. Clear startup edges after that scan using the corrected R23 implementation.
4. Give GPIO inputs an equivalent baseline sample before clearing edges.

**Verification:** Mock the initial reset callback before any bit callbacks; initialization must remain incomplete. After one real scan, startup states must not emit turnout commands or menu actions.

### R25 — High for nonzero offsets — Function-key shift-register indexing adds the offset

**Location:** `src/hal/Input.cpp:150–154`, `shiftIn_shift()`.

**Evidence/impact:** After confirming a bit lies within the function-key interval, the code does `bitNumber += KEY_BIT_F_OFFSET`. Array indexing requires subtracting the interval start. The current zero offset masks the error; a nonzero offset can select the wrong key or write out of bounds.

**Fix steps:** Compute a separate index `bitNumber - KEY_BIT_F_OFFSET`; validate it against `functionKeys.size()`. Add a configuration assertion that the configured function-key count fits the array.

**Verification:** With a test offset of 2 and five function keys, bits 2..6 must map to indices 0..4, and surrounding bits must not access the array.

### R26 — Medium — Several state objects depend on static zero-initialization

**Location:** `src/DebouncedDualKey.h`, member declarations and `forceDebounce()`; `src/application/model/DisplayModel.h` / `.cpp`, state fields and `begin()`; `src/application/model/InputState.h`, `lastEncoderState`; `src/application/controller/AbstractMenu.h` / `.cpp`, display state and `begin()`.

**Evidence/impact:** `forceDebounce()` compares an uninitialized previous state on a default-initialized local key. `DisplayModel::begin()` calls setters that compare uninitialized members. Menu initialization does not initialize its display flag/window origin. The firmware's global `masterControl` masks many of these defects, but local objects and existing test fixtures do not uniformly use value initialization.

**Fix steps:**
1. Add explicit member initializers for all scalar state.
2. Initialize key state, last sample, debounce counter, and edge flag consistently.
3. Make every `begin()`/`reset()` establish a complete documented state, including cursor and encoder history.
4. Initialize menu display origin and dirty flag so a new menu has a defined first rendering.

**Verification:** Default-initialize each object on the stack without `{}`, call its lifecycle method, and verify deterministic initial state. Use an uninitialized-memory checker where available.

### R27 — Medium — Display-buffer updates can omit termination and retain old suffixes

**Location:** `src/application/model/DisplayModel.cpp:20–30`, `updateBuffer()`.

**Evidence/impact:** The function permits copying all 17 bytes into a 17-byte buffer without adding NUL. A shorter non-NUL-terminated input also leaves the previous suffix intact. The OLED driver later consumes the buffer as a C string. Full-buffer nontermination was reproduced.

**Fix steps:**
1. Treat the maximum visible text length as `STRING_CHAR_LENGTH` (16).
2. Copy at most that many input bytes into a temporary zero-initialized line.
3. Explicitly terminate after the copied content.
4. Compare the resulting full line against the old line and update only when different.
5. Avoid `getWritableBuffer()` before comparison if preserving a meaningful dirty flag.

**Verification:** Test 0, 1, 16, 17, and larger input lengths, including nonterminated arrays. Replacing a long line with a short line must remove the old suffix; unchanged text must not require redraw.

### R28 — Medium — Function display truncates F8 and higher

**Location:** `src/application/model/DisplayModel.h`, `setFunctionBits(uint8_t)`; `src/hal/DisplayDriver.cpp`, eight-iteration function display; `LocoControl::loop()`.

**Evidence/impact:** Five function buttons plus shifted F1–F4 control F0..F8. The model accepts only eight bits even though `RR32Can::FunctionBits_t` is 32 bits, and the display renders only F0..F7. Shift+F4 can toggle F8 without any matching visible status.

**Fix steps:**
1. Change the setter parameter to `RR32Can::FunctionBits_t`.
2. Choose a compact layout showing all nine locally controllable functions, or an explicitly labeled bank/page.
3. Keep the button-to-function numbering and visible numbering consistent.

**Verification:** Toggle F8 through both local and received updates. Its state must remain in the model and be visibly distinguishable.

## Hardware configuration and optional builds

### R29 — High on hardware version 3 — GPIO keys conflict with CAN pins

**Location:** `src/config.h`, CAN pin definitions and `KEY_GPIO_SHIFT` / `KEY_GPIO_F1`.

**Evidence/impact:** GPIO mode assigns Shift to GPIO4 and F1 to GPIO5; CAN uses GPIO4 for RX and GPIO5 for TX. Hardware version 3 enables GPIO function keys while CAN remains enabled/default. The same pads cannot independently serve buttons and CAN, so those keys/CAN cannot operate as configured.

**Fix steps:**
1. Verify the intended hardware-3 schematic/wiring before choosing replacement pins.
2. Provide a conflict-free pin profile, or explicitly disable CAN for that profile if the board is WiFi-only.
3. Add compile-time pin-conflict checks for enabled peripherals.
4. Update the profile documentation to match physical wiring.

**Verification:** Compile the hardware-3 profile and check all enabled pin assignments for collisions. On hardware, exercise Shift/F1 while sending and receiving CAN traffic if CAN is supported.

### R30 — Medium — Advertised configuration switches do not produce consistent builds

**Location:** `src/config.h`; `src/hal/DisplayDriver.*`; `src/main.cpp`; `src/application/model/InputState.h`; `src/application/model/TurnoutMap.h`.

**Evidence/impact:** `HARDWARE_VERSION` is unconditionally defined, overriding a build-supplied value. `HARDWARE_VERION` is misspelled. The shift-register capacity check references undefined `NUM_TURNOUT_BITS`, making it ineffective. Disabling the display removes its class but leaves unconditional use/definitions. Disabling the encoder removes required pin/count macros while code still uses them. Zero-turnout hardware defines a nonstandard zero-length raw map array.

**Fix steps:**
1. Make profile and feature defaults overrideable with `#ifndef`.
2. Correct `HARDWARE_VERION` and validate supported profile values.
3. Check `TURNOUT_BUTTONS_OFFSET + TURNOUT_BUTTONS_COUNT <= SHIFT_REGISTER_LENGTH` and validate other mapped bit ranges.
4. Provide no-op/guarded implementations for genuinely optional display/encoder features, or reject unsupported combinations with clear compile-time errors.
5. Use `std::array<..., TURNOUT_MAP_LENGTH>` for a potentially empty map and implement the empty behavior from R22.
6. Add a firmware build matrix for supported profiles/combinations.

**Verification:** Compile versions 1, 2, and 3 through build definitions. Compile every documented feature-off mode, or obtain its intentional explanatory error rather than unrelated missing-symbol failures.

## Console usability and tooling

### R31 — Medium — `actionList list` and `save` require an irrelevant index; subcommands accept prefixes

**Location:** `src/application/ConsoleApplications/actionList.cpp:31–38,69–77`.

**Evidence/impact:** A shared `arg_int1` makes the list index mandatory for every subcommand, including `list` and `save`. Both bare forms were reproduced as parse failures. `strncmp(..., strlen(expected))` also accepts strings such as `executeExtra` and `setAnything`, potentially performing unintended operations.

**Fix steps:**
1. Make the shared index optional at parsing time, then require exactly one for `set` and `execute`.
2. Reject extraneous action pairs for commands that do not accept them.
3. Use exact subcommand matching (`strcmp` or equivalent).
4. Update help text to document each accepted form.

**Verification:** `actionList list` and `actionList save` succeed without an index. Missing indices for set/execute and suffixed subcommand names fail without side effects.

### R32 — Low — Printed “compact” action lists cannot be replayed as commands

**Location:** `src/application/model/ActionListModel.cpp:30–36`, `printActionLists()`; console `DumpActionLists()`.

**Evidence/impact:** Output starts with `actionList <number> ...`, but the parser requires `actionList set <number> ...`. The compact form therefore cannot restore the database as printed.

**Fix steps:** Emit the required `set` subcommand and valid one-based indices; document which output lines are replayable. Coordinate zero-action handling with R01/R02.

**Verification:** Capture each serialized line for a populated database, replay it into an empty model, and compare the resulting actions and indices.

### R33 — Medium for optional builds — Logging switches contain compile errors

**Location:** `src/hal/Input.cpp`, `LOG_KEYS_DEBOUNCE` block; `src/hal/ConsoleManager.cpp`, `CONFIG_LOG_COLORS` blocks.

**Evidence/impact:** Debounce logging refers to nonexistent `TurnoutControl::keyArray`. The color-enabled terminal fallback assigns `prompt` before its only declaration inside the later loop. `LOG_COLOR_CYAN` also needs an explicit defining include when that code is enabled.

**Fix steps:**
1. Log the actual `inputState` key arrays with their real bounds.
2. Define the prompt once in scope before probing and use it in the loop.
3. Include the appropriate ESP logging header explicitly if retaining the color constant.
4. Build these switches enabled in a configuration check.

**Verification:** Compile with debounce logging enabled and with console colors enabled. Both branches must compile and produce sensible output.

### R34 — Medium — Class generator validates the class name but not namespace components

**Location:** `classmaker.py`, `makeNamespaces()` and `main()`.

**Evidence/impact:** Directory names are inserted verbatim into namespace declarations. A valid filesystem path such as `bad-dir/model.h`, `123/model.h`, or `class/model.h` produces invalid C++. Existing tests cover hyphens only in the filename, not directory namespaces.

**Fix steps:**
1. Validate each namespace component against C++ identifier rules and reserved keywords before creating directories/files.
2. Prefer rejecting invalid namespace components with a clear error; keep filesystem/include paths unchanged.
3. Apply reserved-identifier checks to generated names/guards as appropriate; existing double-underscore guards occupy reserved C++ identifier space.

**Verification:** Valid nested names compile. Hyphenated, digit-leading, keyword, and reserved namespace components fail before any file is created.

### R35 — Medium — Desktop build has undocumented external bootstrap requirements

**Location:** `CMakeLists.txt`, `.pio/libdeps/esp32dev/RR32CanLibrary` source glob; `test/sil/CMakeLists.txt`, argtable path; `README.md`, Unit Testing.

**Evidence/impact:** The desktop build consumes RR32CanLibrary from PlatformIO's generated dependency directory and argtable from an initialized submodule. CMake does not fetch/check these prerequisites itself. The README says to create an out-of-tree CMake build but omits the required PlatformIO dependency bootstrap and submodule initialization. A fresh clone following those instructions lacks required sources/headers.

**Fix steps:**
1. Document exact fresh-clone commands: initialize submodules, install the pinned PlatformIO dependencies, configure, build, and run CTest.
2. Add configure-time checks for required library headers/sources and argtable sources, with actionable errors.
3. Optionally replace the generated-directory dependency with an explicit pinned CMake dependency, but do not silently select a different library revision.
4. State the actual CMake/compiler prerequisites used by the presets.

**Verification:** Follow only README instructions in a clean checkout. Desktop configure/build/tests must succeed or report a specific missing prerequisite before compilation.

### R36 — Medium — Python regression tests are absent from CI

**Location:** `test/test_classmaker.py`; `.github/workflows/main.yml`, `wintest.yml`, `platformio.yaml`, `clang-format.yml`.

**Evidence/impact:** The class generator has four Python tests, but none of the workflows runs them. CI can remain green while generator behavior regresses.

**Fix steps:** Add `python -B -m unittest discover -s test -p 'test_*.py'` to a Linux job with the C++ compiler required by the syntax test. Keep it a separate visible step.

**Verification:** Confirm the workflow executes all Python tests and fails when an assertion is intentionally broken in a disposable test change.

### R37 — Low — Size diagnostics use incompatible printf formats

**Location:** `src/application/model/ActionListModel.cpp:18,24`; `src/application/ConsoleApplications/actionList.cpp:147`; `src/hal/storage/*.cpp` byte-count diagnostics.

**Evidence/impact:** `%i` is used for container sizes and `size_t` byte counts, including `sizeof(...)`. Desktop compilation emitted warnings for the application occurrences. Varargs format mismatches are undefined behavior and are not portable across 32/64-bit targets.

**Fix steps:**
1. Use `%zu` for `size_t`.
2. Use exact-width integer format macros or deliberate matching casts for other fixed-width values.
3. Enable format warnings for first-party code in desktop and firmware builds.
4. Include storage sources in a compilable test/stub target so these warnings are checked too.

**Verification:** First-party sources compile without format warnings on the desktop and ESP32 toolchains; printed counts match actual sizes.

### R38 — Low — CI branch filters and status badges disagree

**Location:** `.github/workflows/clang-format.yml`, push filter `master`; other build workflows, push filter `main`; `README.md`, CI badges.

**Evidence/impact:** Formatting runs on pushes to `master`, while Linux/Windows/firmware builds run on pushes to `main`. PR triggers reduce the exposure but direct pushes to either branch do not run the same checks. README badges target `master`, and the Linux badge names `CI` while the workflow is named `Linux CI`.

**Fix steps:**
1. Determine the repository's actual protected/default branch.
2. Align push filters to that branch, retaining PR checks.
3. Use workflow-file-based badge URLs and the actual branch for all badges.

**Verification:** A push to the intended integration branch triggers all required checks; README badges resolve to the correct workflows and branch.

## Suggested implementation order

1. **Memory/control correctness:** R01–R05, R13, R16–R17, R19, R22.
2. **Durable state:** R06–R09.
3. **Transport ownership and recovery:** R04, R10–R15.
4. **Input/menu/download behavior:** R18, R20–R30.
5. **Command/tooling/CI correctness:** R31–R38.

Use the per-finding verification criteria as acceptance conditions. Passing the pre-existing tests alone is insufficient: those tests do not exercise most storage, WiFi, action-list, and control-boundary failure paths described here.
