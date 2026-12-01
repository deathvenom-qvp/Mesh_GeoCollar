// AIO collar v0.11 status LED pattern. See CollarLedPattern.h for the scheme.

#include "CollarLedPattern.h"

static const uint32_t FOREVER = 3600000UL; // "until an input changes"

// Has less than len ms passed since at? Works across the millis() wrap.
static bool within(uint32_t now, uint32_t at, uint32_t len)
{
    return (uint32_t)(now - at) < len;
}

static uint32_t left(uint32_t now, uint32_t at, uint32_t len)
{
    return len - (uint32_t)(now - at);
}

// count short blinks at the start of every period. Sets lit, and how long until that changes.
static void blinks(uint32_t now, uint32_t period, uint8_t count, bool &lit, uint32_t &holdMs)
{
    uint32_t phase = now % period;
    for (uint8_t i = 0; i < count; i++) {
        uint32_t onAt = i * (COLLAR_LED_BLINK_MS + COLLAR_LED_DOUBLE_GAP_MS);
        if (phase < onAt) {
            lit = false;
            holdMs = onAt - phase;
            return;
        }
        if (phase < onAt + COLLAR_LED_BLINK_MS) {
            lit = true;
            holdMs = onAt + COLLAR_LED_BLINK_MS - phase;
            return;
        }
    }
    lit = false;
    holdMs = period - phase;
}

static uint32_t shorter(uint32_t a, uint32_t b)
{
    return a < b ? a : b;
}

LedFrame collarLedFrame(const LedInputs &in)
{
    const uint32_t now = in.nowMs;

    // Power on: one 1 s white flash.
    if (within(now, in.startMs, COLLAR_LED_POWER_ON_MS))
        return {LedColour::White, left(now, in.startMs, COLLAR_LED_POWER_ON_MS)};

    // On USB: amber while charging, green once full. Steady, and above everything below. With no battery found
    // the charger is idle too, and green would say "full": blink red as for a low battery instead.
    if (in.usb && (in.charging || in.batteryPercent >= 0))
        return {in.charging ? LedColour::Amber : LedColour::Green, FOREVER};
    if (in.usb) {
        bool lit = false;
        uint32_t holdMs = FOREVER;
        blinks(now, COLLAR_LED_LOW_PERIOD_MS, 1, lit, holdMs);
        return {lit ? LedColour::Red : LedColour::Off, holdMs};
    }

    // On battery: the highest of low battery, base station linked, base station lost.
    bool low = in.batteryPercent >= 0 && in.batteryPercent < COLLAR_LED_LOW_PERCENT;
    bool linked = in.baseHeard && within(now, in.baseHeardMs, COLLAR_LED_BASE_TIMEOUT_MS);
    uint32_t quietSince = in.baseHeard ? in.baseHeardMs : in.startMs;
    bool lost = !linked && !within(now, quietSince, COLLAR_LED_BASE_TIMEOUT_MS);

    LedColour pattern = LedColour::Off;
    bool lit = false;
    uint32_t holdMs = FOREVER;
    if (low) {
        pattern = LedColour::Red;
        blinks(now, COLLAR_LED_LOW_PERIOD_MS, 1, lit, holdMs);
    } else if (linked) {
        pattern = LedColour::Blue;
        blinks(now, COLLAR_LED_LINK_PERIOD_MS, 1, lit, holdMs);
        holdMs = shorter(holdMs, left(now, in.baseHeardMs, COLLAR_LED_BASE_TIMEOUT_MS)); // linked runs out
    } else if (lost) {
        pattern = LedColour::Purple;
        blinks(now, COLLAR_LED_LINK_PERIOD_MS, 2, lit, holdMs);
    } else {
        holdMs = left(now, quietSince, COLLAR_LED_BASE_TIMEOUT_MS); // nothing yet; "lost" starts then
    }
    if (lit)
        return {pattern, holdMs};

    // Events, in the gaps of the pattern: a command from the base, then the button's battery level.
    if (in.command && within(now, in.commandMs, COLLAR_LED_COMMAND_MS))
        return {LedColour::Cyan, shorter(holdMs, left(now, in.commandMs, COLLAR_LED_COMMAND_MS))};
    if (in.button && within(now, in.buttonMs, COLLAR_LED_BUTTON_MS) && in.batteryPercent >= 0) {
        LedColour level = in.batteryPercent >= COLLAR_LED_GOOD_PERCENT  ? LedColour::Green
                          : in.batteryPercent >= COLLAR_LED_LOW_PERCENT ? LedColour::Yellow
                                                                        : LedColour::Red;
        return {level, shorter(holdMs, left(now, in.buttonMs, COLLAR_LED_BUTTON_MS))};
    }
    return {LedColour::Off, holdMs}; // dark until the pattern lights again
}

LedMix collarLedMix(LedColour colour)
{
    switch (colour) {
    case LedColour::White:
        return {false, 0, 0, COLLAR_LED_LEVEL_WHITE};
    case LedColour::Amber:
        return {true, COLLAR_LED_LEVEL_AMBER_G, 0, 0};
    case LedColour::Green:
        return {false, COLLAR_LED_LEVEL_GREEN, 0, 0};
    case LedColour::Yellow:
        return {true, COLLAR_LED_LEVEL_YELLOW_G, 0, 0};
    case LedColour::Red:
        return {true, 0, 0, 0};
    case LedColour::Blue:
        return {false, 0, COLLAR_LED_LEVEL_BLUE, 0};
    case LedColour::Purple:
        return {true, 0, COLLAR_LED_LEVEL_PURPLE_B, 0};
    case LedColour::Cyan:
        return {false, COLLAR_LED_LEVEL_GREEN, COLLAR_LED_LEVEL_BLUE, 0};
    case LedColour::Off:
    default:
        return {false, 0, 0, 0};
    }
}

const char *collarLedName(LedColour colour)
{
    switch (colour) {
    case LedColour::White:
        return "white";
    case LedColour::Amber:
        return "amber";
    case LedColour::Green:
        return "green";
    case LedColour::Yellow:
        return "yellow";
    case LedColour::Red:
        return "red";
    case LedColour::Blue:
        return "blue";
    case LedColour::Purple:
        return "purple";
    case LedColour::Cyan:
        return "cyan";
    case LedColour::Off:
    default:
        return "off";
    }
}
