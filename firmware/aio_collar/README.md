# Meshtastic firmware for the AIO GPS collar

Board revision v0.13: two boards, both 30.0 x 50.0 mm. The BASE carries the RAK3112 module (ESP32-S3 with
the SX1262 LoRa radio inside), USB-C, both chargers and battery plugs, the BOOT and RESET buttons, the RGBW
status LED and the screen header. The HAT carries the L76K GPS (moved there in v0.11), the shock stage, the
vibration motor and the buzzer, and plugs onto the base through two single-row connectors on opposite long
edges: J8 (1x8 female) along the USB-C edge and J9 (1x9 male) along the J5 edge of the base, J10 (male) and
J11 (female) on the hat. The rows differ in length and each board has one male and one female row, so the hat
only fits one way. One or two batteries (battery 2 is optional).

**v0.13 and this firmware.** v0.13 (2 Dec 2026) changed part values only, to cut JLCPCB Extended parts: no net
and no ESP32-S3 pin moved, so the v0.12 firmware runs on it unchanged. Checked net by net against PCB_v13 in
EasyEDA: every module pin in the pin map below, both hat connectors (J8 to J10 and J9 to J11 meet pin for pin when
the hat is turned over onto the base), the chargers, the USB-C detector and the shock stage. The changes that matter
on the bench, from `CHANGES_v0.13.md` in the project files:

* R26 is now 0 ohm, so the motor gets the full supply (up to 4.2 V on battery, 4.4 V on USB) against its 3.7 V
  rating. The firmware therefore runs the motor at most at 88 % PWM (level 100), about 3.7 V on average from a
  full battery (`COLLAR_VIBE_MAX_DUTY`). Check the motor's strength on the bench.
* R11/R12 are now 33k/47k (same 0.59 ratio): GPIO11 (USB present) reads about 2.8 to 3.2 V on USB.
* Q8 is now an AO3400A: shock pulses may come out about 5 % stronger. The HV reservoir is now 5 x 22 uF 0603 plus
  3 x 10 uF 0402 (was 8 x 22 uF 0402). Measure the output again before tuning the level table in section 2.
* C2 and C26 (on the battery pins) are now 10 uF 0402. The battery detection in section 3 relies on that
  capacitor sagging through the divider when a charger is paused; a smaller one only sags faster, and the PC
  simulation passes with 2 to 10 uF.
* R5 is now 2.2k: charger 1's input limit is about 0.73 A, charger 2's (R41 2.4k) about 0.67 A.

Section 3 covers the battery handling, section 4 the button, section 5 the status LED. Nothing here has run on
hardware yet.

These files add the collar board to the Meshtastic firmware (https://github.com/meshtastic/firmware), together
with the same GeoCollar module the Heltec collar runs (fences, lost mode, the base station and the phone app).
A small driver here plays GeoCollar's beeps, vibrations and shocks on the hat's own buzzer, motor and shock
stage, so the board needs only one microcontroller.

## 1. Build and flash

From the root of this repository (needs git, python3 and PlatformIO 6.2.0: `pip install platformio==6.2.0`):

```
firmware/build.sh aio-collar          # production (no display)
firmware/build.sh aio-collar-oled     # debug build with the SSD1306 on header J5
```

The script checks out Meshtastic (the newest release of the series in `firmware/MESHTASTIC_VERSION`), copies
`variants/esp32s3/aio_collar/` into its `variants/esp32s3/`, `src/modules/` into
`src/modules/optional/AioCollar/` and `firmware/GeoCollar/` into `src/modules/optional/GeoCollar/`, adds one battery hook to Meshtastic's `src/Power.cpp` (section 3), and builds.
Meshtastic 2.8 and later pick up a module in `src/modules/optional/` by themselves (it calls `setupAioCollar()`
from `AioCollar.h`); the battery hook is the only change to a Meshtastic file, and the script puts `Power.cpp` back
before every build. The images end up in `firmware/.meshtastic/.pio/build/aio-collar/`: `firmware-*.factory.bin` is
the whole flash for a new board (write it at 0x0), `firmware-*.bin` the app alone, for updates.

GitHub builds the same firmware on every pull request and every push to main (CI job "Firmware build (AIO
collar)"); the two images are attached to each run as the artifact `aio-collar-firmware`. The base station's
Flash button is for Heltec Wireless Trackers only (it refuses a 16 MB board like this one), so flash an AIO
collar by hand from these images, then add it on the base and use **Set up only** there like any collar: that gives it
the base's admin key, the channels and a Bluetooth PIN.

To flash from the checkout: `cd firmware/.meshtastic && pio run -e aio-collar -t upload`.
The board uses the ESP32-S3 native USB port. If the port does not appear, hold the BOOT button
(SW2, on the edge opposite the USB-C socket; it is also the BOOT strap), tap RESET (SW1, on the battery-plug
end), release SW2 to enter the ROM bootloader, then upload again.
After boot, SW2 is the Meshtastic user button (`BUTTON_PIN 0`); section 4 covers its sleep use.

Pin map: see the comment block at the top of `variant.h`.
LoRa: SX1262 inside the RAK3112 (NSS 7, SCK 5, MOSI 6, MISO 3, RESET 8, BUSY 48, DIO1 47, RF switch power
GPIO4, RF switch direction from DIO2, TCXO from DIO3 at 1.8 V). The SPI, reset, BUSY, DIO1 and GPIO4 pins match
RAK's RAK3112 datasheet ("Internal Connections" table: GPIO4 is the SX1262 RF switch power). DIO2 and DIO3 are not in
RAK's datasheet; they match Meshtastic's stock rak3312/rak3112 variant.
Antennas: the board uses the RAK3112-9-SM-I, the version with MHF4 (IPEX) sockets on the module. Its RF_LoRa and
RF_WiFi pads (module pins 37 and 15) are only live on the version without sockets, so the PCB leaves them
unconnected, which is correct. Both antennas plug into the module itself: **fit a 915 MHz antenna to the LoRa
socket before the first power-up** (a LoRa transmission with no antenna can damage the SX1262, and Meshtastic
transmits soon after starting), and a 2.4 GHz antenna to the other one (see section 2). The GPS antenna plugs into
J4 (U.FL) on the hat; it is passive only, because the L76K's VDD_RF (antenna bias) is not connected.
GPS (on the hat): Quectel L76K on GPIO44 (ESP RX) / GPIO43 (ESP TX) at 9600 baud through the hat connector,
power switch GPIO14 (active low). No GPS WAKEUP, PPS or reset line (none since v0.11).
Status LED (RGBW, common anode): green GPIO42, blue GPIO21, white GPIO13, all active low; red through the
chargers' ~CHG line, which GPIO12 can also pull low (section 5).
Battery 1: GPIO1 through a 1:2 divider (200k/200k). Battery 2: GPIO2, same divider. Battery plugs J2 and J7
(JST PH 2.0): pin 1 is battery +, pin 2 is ground. JST PH leads are not wired the same way by every seller, so
check the lead against the board before plugging in. Charger pause lines:
GPIO45 (charger 1) and GPIO46 (charger 2), high = paused. USB present: GPIO11.
Charging: GPIO12 (low = either charger is charging; the same line as the red LED).
Hat lines: buzzer GPIO40, vibration motor GPIO39, shock ARM GPIO38, shock PULSE GPIO41, shock sense GPIO10.
Debug screen header J5 (not fitted in production): 1 GND, 2 3V3, 3 SCL (GPIO18), 4 SDA (GPIO17), with 4.7k
pull-ups on the base. Many SSD1306 modules have VCC and GND the other way round, so check yours first.
Spare hat line: GPIO9 (HAT_IO5, J8 pin 8, analog-capable). This hat leaves it unconnected and the firmware does
not drive it.

## 2. Corrections: GeoCollar on the hat's outputs

GeoCollar decides everything as on the Heltec collar: the fences and their bands, the two GPS readings at
least 1 s apart before any correction, fixes from fewer than 12 satellites ignored, no corrections once the dog
is past the line, lost mode, the base station's commands (only from the base's admin key, over PKI) and the
phone app (beep and vibrate only). docs/protocol.md has the details. The driver in `src/modules/CollarModule.*`
only plays what GeoCollar asks for; the collar takes no commands of its own from the mesh.

How GeoCollar's levels (0 to 99, shock capped at 30 by the base) come out on this board. Not yet tuned on
hardware:

| GeoCollar | AIO hat |
|---|---|
| Beep | buzzer at full volume (2.7 kHz, 50 % duty); a CaiXianLin beep has no level |
| Vibrate, level N | motor PWM at 0.88 x N % (88 % at level 100, the motor's 3.7 V on a full battery) |
| Shock, level N | warning tone 0.5 s, arm, then pulses at 5 + 0.75 x N per second (level 30: about 27 per second) |

Duration: 300 ms to 3 s (GeoCollar's own cap). If the stage refuses a shock (USB power present, its own time
budget used up, or a latched fault) or cannot give it (the stage does not arm, or USB comes in during the warning
tone), the collar vibrates at full strength instead, so the dog still gets a correction.

The buzzer is shared with Meshtastic's own start, shutdown and button beeps: both go through Arduino's tone()
(Meshtastic keeps the pin between its beeps, and a beep here hands it back afterwards).

There is no hardware "corrections off" switch on this board (the Heltec collar's GPIO7 is this board's LoRa chip
select, and this hat has no switch on the spare line, GPIO9). To take the shock stage out of play, unplug the hat.

Optional limits in the build flags: `-D COLLAR_MAX_INTENSITY=60` (caps every level), `-D COLLAR_SHOCK_BUDGET_MS=5000`,
`-D COLLAR_WARN_BEFORE_SHOCK=0` (no tone before a shock), `-D COLLAR_VIBE_MAX_DUTY=88` (motor PWM at level 100, in %).

GeoCollar's phone link, lost beacon and home anchor use Bluetooth: the RAK3112's Wi-Fi/BLE MHF4 socket needs its
2.4 GHz antenna fitted, or the phone only connects from very close and the lost beacon is barely heard.

### Safety behaviour built into the driver

* Warning tone before every shock (on by default).
* Every action is clamped to the intensity cap and to 300 ms - 30 s, and a level-0 shock is refused (the pulse
  rate never reaches zero, so it would still shock). GeoCollar's own cap is 3 s.
* A budget of shock time: up to 10 s at once, refilling at 10 s a minute (so at most about 20 s in any minute).
  GeoCollar's own limits (shocks per breach and per hour) are far tighter; this is the backstop.
* Refuses to shock while USB power is present (the PCB also disarms in hardware).
* Arming is checked on the sense input before pulses start, and 500 ms after a shock stops the stage must
  have let go; a fault latches until reboot.
* An independent esp_timer deadline stops all outputs, from the start of the warning tone, even if the
  module thread is late or hangs. It runs on the other core, so it only takes the pins off LEDC in the GPIO
  matrix and drives them low; a thread that wakes up that late does not arm the stage, and vibrates instead.

The hardware limits stay in force whatever the firmware does: each pulse is limited to about 28 us by a one-shot
(v0.5 values), and a 117.5 ohm feed (4 x 470R, v0.9) limits the average energy. The stage only arms while GPIO38
toggles; the square wave comes from the LEDC peripheral, which keeps running if the firmware hangs without
resetting, so then the esp_timer deadline is what stops it. On a reset it stops at once.

### Check on the bench (none of this has run on the board)

* Beep and vibrate from the base page, and a shock through the base's API (`POST /api/collars/<id>/command` with
  action `shock`: it needs shock turned on and the dog located inside a fence), with a resistor load in place of
  the electrodes; measure the output at a few levels and tune the table above.
* The first correction beep after a start should be at the buzzer's 2.7 kHz pitch and loud (not at the low
  pitch of Meshtastic's start tune), and Meshtastic's shutdown tones should still play after a correction (at
  their own low notes).
* Satellites per fix: the L76K uses GPS, GLONASS and BeiDou on one band, so it may fall below GeoCollar's 12 more
  often than the Heltec's UC6580. The base's log shows ignored fixes and their satellite count.
* With Meshtastic's GPS powered off (GeoCollar does that between fixes and at home), GPIO43 (UART TX) idles high
  into the unpowered L76K's RXD through R20 (1k): up to about 2.5 mA. Measure it; a 10k R20 would end it in
  hardware. In deep sleep the firmware lets go of GPIO43.
* A board first started with `aio-collar-oled` gets Meshtastic's random Bluetooth PIN (it has a screen), and the
  production build has no screen to show it. Use **Set up only** on the base, which sets a fixed PIN, or write
  `firmware-*.factory.bin` again.

## 3. One or two batteries (v0.5 and later boards)

The board has two battery plugs: J2 (battery 1) and J7 (battery 2, optional). Each has its own
BQ24074 charger, and each charger feeds the shared supply rail through an ideal diode.

* **Charging:** on USB each battery charges on its own to 4.2 V, with its own current limit. Each charger is set
  to 0.89 A (R6 and R39, 1k), but its input limit caps that: 0.5 A on a plain USB port or a USB-C charger that
  offers only default current, about 0.73 A (charger 1) and 0.67 A (charger 2) on a 1.5 A or 3 A USB-C charger
  (the TUSB320 detector picks the mode). Use cells of at least 750 mAh so no battery charges faster than 1C, or
  raise R6/R39 for smaller cells. On a plain USB port the two chargers together can ask for 1 A; the BQ24074 backs
  off if the port's voltage sags, but a computer port may still cut out.
* **Balancing:** done by the hardware. Off USB the fuller battery carries the load until the two
  voltages meet, then they share. Neither battery can push current into the other.
* **One or two:** `CollarBattery` works out which plugs really have a battery. Off USB an empty
  plug reads 0 V. On USB a charger with nothing connected still shows about 4.2 V, so the code
  pauses that charger for 3 seconds and watches whether the voltage holds (battery) or sags (empty).
  The charger of an empty plug is left paused so it does not hunt, and is woken for 3 seconds once a
  minute so that a battery whose protection circuit has opened can recover.
* **Unified state:** Meshtastic gets one voltage, the capacity-weighted mean of the batteries that
  are present, and derives one percentage from it as usual. With one battery it is simply that
  battery. The serial log shows the individual voltages.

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

1. Battery 1 only, battery 2 only, both, and none, each off USB and on USB: the serial log should show the
   right count within about 5 seconds of a change.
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

SW2 (BOOT) is a side-push switch (Alps SKRTLAE010) on GPIO0. On the v0.13 base board (same place since v0.12) it sits on the
edge opposite the USB-C socket (the J5 edge), about 8 mm from the battery-plug end, with its plunger
pointing out through the side of the enclosure. The RESET button (SW1, same switch type) sits on the
battery-plug end, in the corner next to the battery 2 plug (J7), and pushes from that end. Check the
v0.13 3D model for the exact positions. SW2 uses Meshtastic's own long-press shutdown,
so the firmware needs no extra button code. Both buttons use terminals 2 (ground) and 3 (EN for SW1, GPIO0 for
SW2). Alps' terminal drawing could not be checked, so before the first power-up measure each button with a meter:
open when released, closed when pressed. If one reads closed all the time, the board would sit in reset (SW1) or
in the bootloader (SW2). What SW2 does:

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
turn the GPS off. Meshtastic 2.8 ignores its "Disable triple-click" setting, and the dog can press the
button too, so GeoCollar turns the GPS straight back on (within a second, with Meshtastic's GPS beep).

Mechanical advice: the switch stem ends at the board edge (check the v0.13 3D model for the exact
offset), so the side wall needs a short plunger or a moulded silicone button that reaches it (travel
0.2 mm, 1.6 N). Seal it (silicone boot or O-ring) so the waterproof USB socket still means something.
Keep the outside of the button flush or slightly recessed, with a raised lip around it, so a deliberate
fingertip press works but a dog lying on the collar cannot hold it for 5 s. It is on the other side
from the USB-C socket, so a cable cannot block it.

Sleep current (estimate from datasheet typical values, measure it on the first board): about 0.12 mA
with two batteries. The 3.3 V regulator is the largest part (about 55 uA), then the two battery dividers
(about 9 uA each), the ESP32-S3 module (about 10 to 20 uA), the two ideal diodes (7 uA each) and the two
chargers (4 uA each). Not counted: the L76K's backup supply (V_BCKP is on the hat's 3.3 V, so it stays powered
while the GPS is off and keeps its almanac for a fast restart). That is about 3 mAh a day, so a full 900 mAh battery
would last roughly 10 months asleep. To look after the cells, store them at about half charge and top them up every 3 months, or
unplug the battery for longer storage.

## 5. Status LED

One RGBW LED (XL-5050RGBW, common anode; pins 1 to 4 are the anodes on 3V3, cathodes: 5 red, 6 green (GPIO42),
7 blue (GPIO21), 8 white (GPIO13), as the EasyEDA symbol names them; the colour of each pin is not confirmed against
XINGLIGHT's drawing, so check it on the first board) shows everything. The scheme agreed for v0.11, in
`src/modules/CollarLedPattern.h`; when two apply, the higher row wins:

| State | Colour | Pattern |
|---|---|---|
| Power on | White | one 1 s flash |
| Charging | Amber | steady |
| Full, USB still in | Green | steady |
| USB in, no battery found | Red | short blink every 5 s |
| Low battery (under 15 %) | Red | short blink every 5 s |
| Linked to the base station | Blue | short blink every 10 s |
| Base station out of reach for 10 min | Purple | double blink every 10 s |
| Command received from the base or the phone app | Cyan | one quick flash |
| Button press | Green, yellow or red | battery level for 2 s |

* Blinks are 50 ms, the command flash 150 ms, all at low brightness. On a button press the battery level is
  green from 50 %, yellow from 15 % and red below that.
* Linked means GeoCollar has the base station that adopted it in reach: the base answers the collar's reports
  (see `BaseLink` in GeoCollar). A collar no base has adopted yet shows purple 10 minutes after it starts.
* The command flash and the button's battery level show in the gaps of the blink patterns. On USB the steady
  charging colours stay on, so they do not show there.
* The power-on flash starts when the collar module starts, a few seconds after power is applied.
* Red has no pin of its own: it hangs on the chargers' ~CHG line (R7 1k), so it lights by itself while a
  battery charges, even before the firmware runs. GPIO12 is on the same line. The firmware lights red (for low
  battery, purple and the button's yellow and red) by pulling GPIO12 low as an open-drain output, only when not
  on USB, and reads the charge state from GPIO12 while it lets go of it. Because of that, GPIO12 is not given to
  Meshtastic as its charge pin (`EXT_CHRG_DETECT`): Meshtastic would read a red blink as charging, and so as USB
  power. Meshtastic counts "USB and a battery" as charging; the LED uses the real state. With no battery on USB
  the firmware lights red for its blink too: nothing is charging then.
* Green, blue and white are dimmed with PWM at 10 kHz. The levels are `COLLAR_LED_LEVEL_*` in
  `CollarLedPattern.h`: check amber, yellow and purple on the first board and adjust, because the green die is
  much brighter than the red one at the same current.
* With Meshtastic's power saving on, the LED goes dark during light sleep, so blinks can be missed then.
* `host_test/led_test.cpp` checks every row and how they combine on a PC (`make -C host_test`).
