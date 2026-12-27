# Encoder-only CAN controller

Build/upload from the repository root:

```sh
pio run -e esp32-encoder-only
pio run -e esp32-encoder-only -t upload
pio device monitor -b 115200
```

This firmware profile uses an ESP32 DevKit, CAN transceiver and rotary encoder
with a normally-open pushbutton. No display, external buttons or shift register
is required. CAN is selected regardless of a previous handheld Wi-Fi setting.

## Wiring

| Signal | ESP32 GPIO |
|---|---|
| CAN transceiver RX output | 4 |
| CAN transceiver TX input | 5 |
| Encoder A | 18 |
| Encoder B | 23 |
| Encoder pushbutton | 16 |
| Optional onboard status LED | 2 |

Connect encoder common and the other button contact to ground. A, B and the
pushbutton use internal pull-ups to 3.3 V; external pull-ups can be used for
longer wiring. The button is debounced for 25 ms and acts on press. Use a
3.3-V-compatible CAN transceiver, suitable power supply, common bus ground and
CAN termination appropriate to the existing bus. USB/UART0 provides the serial
console at 115200 baud, 8N1. These are wiring instructions, not a fabricated PCB
design.

Rotation changes speed using the existing acceleration curve. Pressing the
encoder sends a locomotive stop followed by a direction reversal. There is no
Shift/menu action on this profile.

## Serial commands

```text
loco list
loco select "Engine name"
loco save
loco default
loco forget
loco stop
loco direction forward
loco direction reverse
loco function 0 on
loco function 0 off
track go
track stop
status
feedback changes
feedback off
```

Commands are queued to the main loop. `Queued` acknowledges receipt; subsequent
lines report execution. `sent` means a CAN command was issued, not that the
command station confirmed it. Status/change feedback reflects received state.
Feedback is off after reboot and reports changes at most four times per second.
Boot, download and error diagnostics may still appear.

`loco list` requests the entire `lokliste`, streams each index/name and prints
`complete` with an entry count (including zero for an empty list). Entries are
provisional until completion. A stream error, 15-second deadline or full serial
output queue produces `INCOMPLETE`; retry the command. No fixed locomotive-count
limit is imposed. Encoder control continues while listing, and listing does not
change the active or saved locomotive. Configuration downloads are serialized;
another list/select command while one is running returns busy.

`loco select` downloads locomotive information and synchronizes current speed
and direction before enabling the encoder. Movement and presses during loading
are discarded. An unavailable locomotive or missing state feedback leaves the
controller idle after a maximum of 15 seconds.

`loco save` explicitly saves the successfully selected locomotive's **name** in
NVS under the versioned `rr32-controller/loco-v1` key. No full locomotive data,
speed or direction is written. Selecting another locomotive does not save it.
On reboot the saved name is downloaded and selected if available. A failed
startup download does not erase the saved name. A renamed locomotive must be
selected and saved again.

`loco forget` deletes only the startup default; the active locomotive remains
selected until changed or rebooted. Save/delete results report NVS success or
failure. `loco default` reports the persisted value.

## Bench verification

After uploading, verify operation with your actual command station:

1. List engines, select one, turn/press the encoder and inspect CAN feedback.
2. Save it, reboot without a terminal, and confirm selection and speed pickup.
3. Select another engine without saving; reboot and confirm the saved one wins.
4. Forget the default, reboot and confirm idle until serial selection.
5. Disconnect the station at startup: confirm timeout, no encoder commands and
   retention of the saved default.
6. List while controlling an engine; test direction presses for contact bounce.
