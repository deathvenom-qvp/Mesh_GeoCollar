# Meshtastic firmware for the AIO GPS collar

Board revision v0.11: two boards. The BASE carries the RAK3112 module (ESP32-S3 with the SX1262 LoRa radio
inside), USB-C, both chargers and battery plugs, the BOOT and RESET buttons, the RGBW status LED and the screen
header. The HAT carries the L76K GPS (moved there in v0.11), the shock stage, the vibration motor and the
buzzer, and plugs onto the base through a keyed 2 x 8 connector (J8 female / J9 male on the base, J10 male /
J11 female on the hat, so it only fits one way). One or two batteries (battery 2 is optional).
Section 3 covers the battery handling, section 4 the button, section 5 the status LED. Nothing here has run on
hardware yet.

These files add the collar board to the Meshtastic firmware (https://github.com/meshtastic/firmware) and add a
small module that gives the ESP32-S3 OpenShock-style Shock / Vibrate / Sound / Stop control, so the board needs
only one microcontroller.

## 1. Build and flash

From the root of this repository (needs git, python3 and PlatformIO 6.2.0: `pip install platformio==6.2.0`):

```
firmware/build.sh aio-collar          # production (no display)
firmware/build.sh aio-collar-oled     # debug build with the SSD1306 on header J5
```

The script checks out Meshtastic (the newest release of the series in `firmware/MESHTASTIC_VERSION`), copies
`variants/esp32s3/aio_collar/` into its `variants/esp32s3/` and `src/modules/` into
`src/modules/optional/AioCollar/`, adds one battery hook to Meshtastic's `src/Power.cpp` (section 3), and builds.
Meshtastic 2.8 and later pick up a module in `src/modules/optional/` by themselves (it calls `setupAioCollar()`
from `AioCollar.h`); the battery hook is the only change to a Meshtastic file, and the script puts `Power.cpp` back
before every build. The images end up in `firmware/.meshtastic/.pio/build/aio-collar/`: `firmware-*.factory.bin` is
the whole flash for a new board (write it at 0x0), `firmware-*.bin` the app alone, for updates.

GitHub builds the same firmware on every push and pull request (CI job "Firmware build (AIO collar)"); the two
images are attached to each run as the artifact `aio-collar-firmware`.

To flash from the checkout: `cd firmware/.meshtastic && pio run -e aio-collar -t upload`.
The board uses the ESP32-S3 native USB port. If the port does not appear, hold the BOOT button
(SW2, left edge, it is also the BOOT strap), tap RESET (SW1, right edge), release SW2 to enter the ROM
bootloader, then upload again.
After boot, SW2 is the Meshtastic user button (`BUTTON_PIN 0`); section 4 covers its sleep use.

Pin map: see the comment block at the top of `variant.h`.
LoRa: SX1262 inside the RAK3112 (NSS 7, SCK 5, MOSI 6, MISO 3, RESET 8, BUSY 48, DIO1 47, RF switch power
GPIO4, RF switch direction from DIO2, TCXO from DIO3 at 1.8 V; compare with Meshtastic's stock rak3312 variant,
which uses the same module, before the first build).
GPS (on the hat): Quectel L76K on GPIO44 (ESP RX) / GPIO43 (ESP TX) at 9600 baud through the hat connector,
power switch GPIO14 (active low). v0.11 has no GPS WAKEUP, PPS or reset line.
Status LED (RGBW, common anode): green GPIO42, blue GPIO21, white GPIO13, all active low; red through the
chargers' ~CHG line, which GPIO12 can also pull low (section 5).
Battery 1: GPIO1 through a 1:2 divider. Battery 2: GPIO2, same divider. Charger pause lines:
GPIO45 (charger 1) and GPIO46 (charger 2), high = paused. USB present: GPIO11.
Charging: GPIO12 (low = either charger is charging; the same line as the red LED).
Hat lines: buzzer GPIO40, vibration motor GPIO39, shock ARM GPIO38, shock PULSE GPIO41, shock sense GPIO10.
GPIO9 (the v0.10 spare hat line) is not connected in v0.11.

In the app, set External Notification: "Output vibra" = GPIO 39, "Output buzzer" = GPIO 40 with
"Use PWM buzzer" on, so message alerts can beep or buzz.

## 2. The collar module (OpenShock-style control)

The build in section 1 already includes it. Put the node numbers that may control the collar (the base station
or your handheld) in the build flags, either in `variants/esp32s3/aio_collar/platformio.ini` or for one build:

```
PLATFORMIO_BUILD_FLAGS="-D 'COLLAR_ALLOWED_NODES={0xdeadbeef}'" firmware/build.sh aio-collar
```

With no allowed nodes nobody can control the collar, and the status LED never sees a base station.
Optional limits: `-D COLLAR_MAX_INTENSITY=60`, `-D COLLAR_SHOCK_BUDGET_MS=5000`, `-D COLLAR_WARN_BEFORE_SHOCK=1`.

### Commands

Send a direct message to the collar node from an allowed node:

| Message | Meaning |
|---|---|
| `!shock 30 1000` | static stimulation, intensity 30 of 100, 1000 ms |
| `!vibrate 60 2000` | vibration motor, 60 %, 2 s |
| `!sound 80 500` | beeper, 0.5 s |
| `!stop` | stop everything (accepted from any node) |
| `!battery` | one-line battery report, for example `collar: 2 batteries 3980/3950 mV, 78%` |

The same text, or an OpenShock control object such as
`{"type":"Shock","intensity":30,"duration":1000}`, can be sent on the PRIVATE_APP port (256), for
example from a script that bridges OpenShock API controls into the mesh with the Meshtastic Python
library. Intensity uses the OpenShock 0-100 scale and duration is clamped to 300-30000 ms.

### Why not run the OpenShock firmware itself

OpenShock is a complete ESP32 firmware that drives commercial collars through a 433 MHz transmitter.
It cannot run at the same time as Meshtastic on one ESP32 (each is a whole firmware with its own
radio, Wi-Fi and storage stack), and this board has no 433 MHz radio. So the collar uses
OpenShock's control model (types, 0-100 intensity, duration limits, stop) inside Meshtastic, and
drives its own beeper, vibration motor and shock stage directly.

### Safety behaviour built into the module

* Shock only on a direct message from an allowed node; channel broadcasts are ignored.
* Optional warning tone before every shock (on by default).
* Per-command cap of 30 s and a rolling budget (default 10 s of shock per 60 s).
* Refuses to shock while USB power is present (the PCB also disarms in hardware).
* Arming is checked on the sense input before pulses start, and disarming is checked after stop;
  a fault latches until reboot.
* An independent esp_timer deadline stops all outputs even if the module thread is late.

The hardware limits stay in force whatever the firmware does: the stage only arms while GPIO38
toggles, each pulse is limited to about 28 us by a one-shot (v0.5 values), and a 110 ohm feed
resistor limits the average energy.

## 3. One or two batteries (v0.5 and later boards)

The board has two battery plugs: J2 (battery 1) and J7 (battery 2, optional). Each has its own
BQ24074 charger, and each charger feeds the shared supply rail through an ideal diode.

* **Charging:** on USB each battery charges on its own to 4.2 V, with its own current limit.
* **Balancing:** done by the hardware. Off USB the fuller battery carries the load until the two
  voltages meet, then they share. Neither battery can push current into the other.
* **One or two:** `CollarBattery` works out which plugs really have a battery. Off USB an empty
  plug reads 0 V. On USB a charger with nothing connected still shows about 4.2 V, so the code
  pauses that charger for 3 seconds and watches whether the voltage holds (battery) or sags (empty).
  The charger of an empty plug is left paused so it does not hunt, and is woken for 3 seconds once a
  minute so that a battery whose protection circuit has opened can recover.
* **Unified state:** Meshtastic gets one voltage, the capacity-weighted mean of the batteries that
  are present, and derives one percentage from it as usual. With one battery it is simply that
  battery. The `!battery` command and the log show the individual voltages.

**How Meshtastic gets the battery level.** Battery 1 (GPIO1), battery 2 (GPIO2) and the shock-stage sense
input (GPIO10) are all on the ESP32-S3's ADC1. Meshtastic 2.8 reads a board's battery pin through its own ESP-IDF
ADC handle, and an ADC unit can only have one handle, so if Meshtastic read battery 1 itself, the readings of
battery 2 and of the shock sense would fail (and with them battery detection and the arming check). So the variant
gives Meshtastic no `BATTERY_PIN`: `CollarBattery` reads the ADC, and `firmware/build.sh` adds this hook to the
start of `AnalogBatteryLevel::getBattVoltage()` in Meshtastic's `src/Power.cpp` (`add_power_hook.py` does it):

```cpp
#if defined(AIO_COLLAR) // AIO collar battery hook, added by firmware/build.sh (firmware/aio_collar/add_power_hook.py)
        extern uint16_t collarBatteryMv();
        return collarBatteryMv(); // one or two batteries as one value, read by CollarBattery
#endif
```

Meshtastic's percentage, low-battery shutdown and battery telemetry then work from the unified value as usual. If
Meshtastic changes that function, `add_power_hook.py` stops the build with a message instead of guessing. A build
made without the hook still runs, but Meshtastic sees no battery. Meshtastic's "ADC multiplier override" setting
does not apply here; to trim the reading, set the divider in the build flags, for example
`-D COLLAR_BAT_DIVIDER=2.02f`.

If the two batteries have different capacities, set the weights in the build flags, for example
`-D COLLAR_BAT1_MAH=1200 -D COLLAR_BAT2_MAH=600`. Equal batteries need nothing.

Things to check on the bench, because none of this has run on the board:

1. Battery 1 only, battery 2 only, both, and none, each off USB and on USB: `!battery` (or the
   serial log) should show the right count within about 5 seconds of a change.
2. Pull and re-plug battery 2 while on USB.
3. The 2.5 V "present" threshold and the 150 mV sag limit (`CollarBattery.h`) against real readings.
   The test relies on the BQ24074 letting its BAT pin fall when ~CE is high and nothing is
   connected; that comes from the datasheet, not from a measurement.
4. The percentage is voltage-based like every analog-sense Meshtastic board, so it reads high while
   charging.

The detection logic has been run on a PC against a simple model of the batteries and chargers
(present, absent, pulled and re-plugged, on and off USB); all cases gave the right count.

This module is an untested starting point. Build it, bench-test it with a resistor load in place of
the electrodes, measure the output, and check the law where you live before using it on an animal.

## 4. SLEEP/WAKE button (storing the collar)

SW2 (BOOT) is a side-push switch (Alps SKRTLAE010) on GPIO0. On the v0.11 base board it sits on the
same edge as the USB-C socket, about 24 mm along from the socket centre (30 mm on v0.10, before the
boards were shortened), with its plunger pointing out
through the side of the enclosure like the USB port. The RESET button (SW1, same switch type) is on the
opposite edge. It uses Meshtastic's own long-press shutdown,
so the firmware needs no extra button code:

| Action | Result |
|---|---|
| Hold about 5 s until it beeps, then let go | Shutdown tones, then deep sleep: LoRa radio asleep, GPS unpowered, Wi-Fi and Bluetooth off, motor, buzzer and shock stage off. Ignored in the first 30 s after a start. |
| Press while asleep | Wakes up: the collar restarts and rejoins the mesh. |
| Hold while the battery or USB is connected | ROM bootloader for flashing (GPIO0 is the BOOT strap). A press while asleep does not do this. |

`variant_shutdown()` at the end of `CollarModule.cpp` runs just before the chip sleeps. It stops the
collar module and releases the output pins; in sleep the board's resistors hold everything off
(100k pull-downs on the buzzer and motor MOSFET gates, 100k pull-up on the GPS power switch, and the
shock stage cannot arm without the GPIO38 square wave). If your Meshtastic version has no
`variant_shutdown()` hook, delete that function: the hardware still holds everything off.

Other presses, as Meshtastic handles them on a board without a screen (check against the version you
build; the button handling has changed between releases): two presses send the position, three presses
turn the GPS on or off. Because the dog can press the button too, turn the triple press off in the app:
Settings, Device, "Disable triple-click".

Mechanical advice: the switch stem ends at the board edge (0.25 mm proud of it), behind the front of
the USB-C socket (check the v0.11 3D model for the exact offset), so the side wall needs a short plunger or a moulded
silicone button that reaches it (travel 0.2 mm, 1.6 N). Seal it (silicone boot or O-ring) so the
waterproof USB socket still means something. Keep the outside of the button flush or slightly recessed,
with a raised lip around it, so a deliberate fingertip press works but a dog lying on the collar cannot
hold it for 5 s. It is far enough from the USB-C socket that a cable does not block it.

Sleep current (estimate from datasheet typical values, measure it on the first board): about 0.12 mA
with two batteries. The 3.3 V regulator is the largest part (about 55 uA), then the two battery dividers
(about 9 uA each), the ESP32-S3 module (about 10 to 20 uA), the two ideal diodes (7 uA each) and the two
chargers (4 uA each). That is about 3 mAh a day, so a full 900 mAh battery would last roughly 10 months
asleep. To look after the cells, store them at about half charge and top them up every 3 months, or
unplug the battery for longer storage.

## 5. Status LED

One RGBW LED (XL-5050RGBW, common anode) shows everything. The scheme agreed for v0.11, in
`src/modules/CollarLedPattern.h`; when two apply, the higher row wins:

| State | Colour | Pattern |
|---|---|---|
| Power on | White | one 1 s flash |
| Charging | Amber | steady |
| Full, USB still in | Green | steady |
| Low battery (under 15 %) | Red | short blink every 5 s |
| Linked to the base station | Blue | short blink every 10 s |
| No base station heard for 10 min | Purple | double blink every 10 s |
| Command received from the base | Cyan | one quick flash |
| Button press | Green, yellow or red | battery level for 2 s |

* Blinks are 50 ms, the command flash 150 ms, all at low brightness. On a button press the battery level is
  green from 50 %, yellow from 15 % and red below that.
* The base station is any node in `COLLAR_ALLOWED_NODES`; any packet heard from one of them counts. Until one
  is heard the LED stays dark between other signs, and after 10 minutes without one it shows purple.
* The command flash and the button's battery level show in the gaps of the blink patterns. On USB the steady
  charging colours stay on, so they do not show there.
* The power-on flash starts when the collar module starts, a few seconds after power is applied.
* Red has no pin of its own: it hangs on the chargers' ~CHG line (R7 1k), so it lights by itself while a
  battery charges, even before the firmware runs. GPIO12 is on the same line. The firmware lights red (for low
  battery, purple and the button's yellow and red) by pulling GPIO12 low as an open-drain output, only when not
  on USB, and reads the charge state from GPIO12 while it lets go of it. Because of that, GPIO12 is not given to
  Meshtastic as its charge pin (`EXT_CHRG_DETECT`): Meshtastic would read a red blink as charging, and so as USB
  power. Meshtastic counts "USB and a battery" as charging; the LED and the `!battery` reply use the real state.
* Green, blue and white are dimmed with PWM at 10 kHz. The levels are `COLLAR_LED_LEVEL_*` in
  `CollarLedPattern.h`: check amber, yellow and purple on the first board and adjust, because the green die is
  much brighter than the red one at the same current.
* With Meshtastic's power saving on, the LED goes dark during light sleep, so blinks can be missed then.
* `host_test/led_test.cpp` checks every row and how they combine on a PC (`make -C host_test`).
