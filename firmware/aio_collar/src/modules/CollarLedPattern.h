#pragma once
// AIO collar v0.11 status LED: which colour to show, and when. Plain C++ with no Arduino or Meshtastic code in
// it, so the host test can run it; CollarLed.cpp reads the inputs and drives the LED.
//
// The scheme agreed for v0.11 (when two apply, the higher row wins):
//
//   State                               Colour                Pattern
//   Power on                            white                 one 1 s flash
//   Charging                            amber                 steady
//   Full, USB still in                  green                 steady
//   USB in, no battery found            red                   short blink every 5 s
//   Low battery (under 15 %)            red                   short blink every 5 s
//   Linked to the base station          blue                  short blink every 10 s
//   Base station out of reach 10 min    purple                double blink every 10 s
//   Command received from the base      cyan                  one quick flash
//   Button press                        green, yellow or red  battery level for 2 s
//
// How the rows combine: of the first seven, only the highest one that applies is shown. The last two are events:
// they light the LED when they happen, unless the pattern above is lit at that moment (on USB the steady
// charging colours always are, so events do not show there, nor on USB without a battery). Blinks are 50 ms.

#include <stdint.h>

#ifndef COLLAR_LED_POWER_ON_MS
#define COLLAR_LED_POWER_ON_MS 1000 // white flash when the collar starts
#endif
#ifndef COLLAR_LED_BLINK_MS
#define COLLAR_LED_BLINK_MS 50 // one short blink
#endif
#ifndef COLLAR_LED_DOUBLE_GAP_MS
#define COLLAR_LED_DOUBLE_GAP_MS 150 // dark time between the two blinks of a double blink
#endif
#ifndef COLLAR_LED_LOW_PERIOD_MS
#define COLLAR_LED_LOW_PERIOD_MS 5000 // low battery: one blink every 5 s
#endif
#ifndef COLLAR_LED_LINK_PERIOD_MS
#define COLLAR_LED_LINK_PERIOD_MS 10000 // base station linked / lost: every 10 s
#endif
#ifndef COLLAR_LED_BASE_TIMEOUT_MS
#define COLLAR_LED_BASE_TIMEOUT_MS 600000UL // base station counts as lost 10 min after GeoCollar last had it in reach
#endif
#ifndef COLLAR_LED_LOW_PERCENT
#define COLLAR_LED_LOW_PERCENT 15 // below this the battery is low
#endif
#ifndef COLLAR_LED_GOOD_PERCENT
#define COLLAR_LED_GOOD_PERCENT 50 // button press: green from here up, yellow down to the low level, red below it
#endif
#ifndef COLLAR_LED_COMMAND_MS
#define COLLAR_LED_COMMAND_MS 150 // command received: one quick flash
#endif
#ifndef COLLAR_LED_BUTTON_MS
#define COLLAR_LED_BUTTON_MS 2000 // button press: battery level shown this long
#endif

// Brightness of the PWM channels, 0-255 (red has a fixed 1k resistor and is either on or off).
// Low on purpose: the blinks only need to be seen up close. Tune on the bench; amber and yellow are red plus a
// little green, and green looks far brighter than red at the same current.
#ifndef COLLAR_LED_LEVEL_WHITE
#define COLLAR_LED_LEVEL_WHITE 96
#endif
#ifndef COLLAR_LED_LEVEL_GREEN
#define COLLAR_LED_LEVEL_GREEN 48
#endif
#ifndef COLLAR_LED_LEVEL_BLUE
#define COLLAR_LED_LEVEL_BLUE 64
#endif
#ifndef COLLAR_LED_LEVEL_AMBER_G
#define COLLAR_LED_LEVEL_AMBER_G 10 // green added to red for amber
#endif
#ifndef COLLAR_LED_LEVEL_YELLOW_G
#define COLLAR_LED_LEVEL_YELLOW_G 32 // green added to red for yellow
#endif
#ifndef COLLAR_LED_LEVEL_PURPLE_B
#define COLLAR_LED_LEVEL_PURPLE_B 48 // blue added to red for purple
#endif

enum class LedColour : uint8_t { Off, White, Amber, Green, Yellow, Red, Blue, Purple, Cyan };

/// What the LED pattern depends on. Times are milliseconds from the same clock as nowMs (millis()).
struct LedInputs {
    uint32_t nowMs = 0;
    uint32_t startMs = 0;        // when the LED started (power-on flash, and the 10 min with no base station)
    bool usb = false;            // USB power is in
    bool charging = false;       // a charger is charging
    int16_t batteryPercent = -1; // 0-100, or -1 while there is no battery reading
    bool baseHeard = false;      // a packet has come in from the base station since the start
    uint32_t baseHeardMs = 0;    // ...and the last one came in at this time
    bool command = false;        // a command from the base station has been carried out since the start
    uint32_t commandMs = 0;      // ...the last one at this time
    bool button = false;         // the button has been pressed since the start
    uint32_t buttonMs = 0;       // ...the last press at this time
};

/// The colour to show now, and how long it stays the same if the inputs do not change.
struct LedFrame {
    LedColour colour;
    uint32_t holdMs;
};

/// How a colour is made: red on or off, and the PWM level (0-255) of green, blue and white.
struct LedMix {
    bool red;
    uint8_t green, blue, white;
};

LedFrame collarLedFrame(const LedInputs &in);
LedMix collarLedMix(LedColour colour);
const char *collarLedName(LedColour colour);
