// Host test of the v0.11 status LED scheme (CollarLedPattern): every row of the agreed table, how the rows
// combine, and that each frame's hold time is honest (the colour really stays the same that long).
#include "CollarLedPattern.h"
#include <cstdio>
#include <cstring>

static int failures = 0;

static void expect(const char *what, LedColour got, LedColour want)
{
    bool ok = got == want;
    printf("%-58s -> %-7s %s\n", what, collarLedName(got), ok ? "ok" : "FAIL");
    if (!ok) {
        printf("    expected %s\n", collarLedName(want));
        failures++;
    }
}

static void check(const char *what, bool ok)
{
    printf("%-58s    %s\n", what, ok ? "ok" : "FAIL");
    if (!ok)
        failures++;
}

static LedColour at(LedInputs in, uint32_t now)
{
    in.nowMs = now;
    return collarLedFrame(in).colour;
}

// Walk every millisecond of [from, to): the colour must not change before a frame's hold time is up.
// Returns how many ms the LED showed `colour`.
static uint32_t walk(LedInputs in, uint32_t from, uint32_t to, LedColour colour, bool &honest)
{
    uint32_t lit = 0, until = from;
    LedColour held = LedColour::Off;
    honest = true;
    for (uint32_t t = from; t != to; t++) {
        in.nowMs = t;
        LedFrame f = collarLedFrame(in);
        if (f.holdMs == 0)
            honest = false;
        if ((int32_t)(t - until) < 0 && f.colour != held)
            honest = false; // changed while the previous frame said it would hold
        if ((int32_t)(t - until) >= 0 || f.colour == held) {
            held = f.colour;
            until = t + f.holdMs;
        }
        if (f.colour == colour)
            lit++;
    }
    return lit;
}

int main()
{
    const uint32_t START = 5000; // the LED module starts a few seconds after boot
    const uint32_t MIN = 60000;
    LedInputs base;
    base.startMs = START;
    base.batteryPercent = 80;

    // ---------------------------------------------------------------- power on
    expect("power on: white at the start", at(base, START), LedColour::White);
    expect("power on: still white after 999 ms", at(base, START + 999), LedColour::White);
    expect("power on: over after 1 s", at(base, START + 1000), LedColour::Off);
    {
        LedInputs in = base;
        in.usb = in.charging = true;
        expect("power on beats charging", at(in, START + 500), LedColour::White);
    }

    // ---------------------------------------------------------------- USB
    LedInputs usb = base;
    usb.usb = true;
    usb.charging = true;
    expect("USB, charging: amber", at(usb, START + 2000), LedColour::Amber);
    usb.charging = false;
    expect("USB, full: green", at(usb, START + 2000), LedColour::Green);
    usb.batteryPercent = 5;
    usb.command = true;
    usb.commandMs = START + 2000;
    usb.button = true;
    usb.buttonMs = START + 2000;
    expect("USB, full, low battery + command + button: still green", at(usb, START + 2010), LedColour::Green);
    {
        LedInputs none = base;
        none.usb = true;
        none.batteryPercent = -1; // no battery found: the charger idles, which must not read as "full"
        const uint32_t period = START + 4 * COLLAR_LED_LOW_PERIOD_MS;
        expect("USB, no battery: red blink", at(none, period), LedColour::Red);
        expect("USB, no battery: dark between blinks", at(none, period + COLLAR_LED_BLINK_MS), LedColour::Off);
        bool honest;
        uint32_t lit = walk(none, period, period + COLLAR_LED_LOW_PERIOD_MS, LedColour::Red, honest);
        check("USB, no battery: one 50 ms blink per 5 s, hold times honest", lit == COLLAR_LED_BLINK_MS && honest);
        none.charging = true;
        expect("USB, no battery but charging (just plugged in): amber", at(none, period), LedColour::Amber);
    }

    // ---------------------------------------------------------------- base station linked: blue every 10 s
    LedInputs linked = base;
    linked.baseHeard = true;
    linked.baseHeardMs = 9 * MIN;
    expect("linked: blue at the start of the 10 s period", at(linked, 10 * MIN), LedColour::Blue);
    expect("linked: blue for 50 ms", at(linked, 10 * MIN + 49), LedColour::Blue);
    expect("linked: dark after 50 ms", at(linked, 10 * MIN + 50), LedColour::Off);
    expect("linked: dark until the next period", at(linked, 10 * MIN + 9999), LedColour::Off);
    bool honest;
    uint32_t lit = walk(linked, 10 * MIN, 10 * MIN + 60000, LedColour::Blue, honest);
    check("linked: 6 blinks of 50 ms in a minute, holds honest", lit == 300 && honest);
    expect("linked runs out 10 min after the last packet: purple", at(linked, 19 * MIN), LedColour::Purple);

    // ---------------------------------------------------------------- no base station for 10 min: purple x2
    LedInputs lost = base; // never heard
    expect("no base yet, first 10 min: dark", at(lost, START + 5 * MIN), LedColour::Off);
    uint32_t t0 = 20 * MIN; // a multiple of 10 s
    expect("no base for 10 min: purple, first blink", at(lost, t0), LedColour::Purple);
    expect("no base: dark between the two blinks", at(lost, t0 + 100), LedColour::Off);
    expect("no base: purple, second blink", at(lost, t0 + 220), LedColour::Purple);
    expect("no base: dark after the double blink", at(lost, t0 + 260), LedColour::Off);
    lit = walk(lost, t0, t0 + 60000, LedColour::Purple, honest);
    check("no base: 6 double blinks (100 ms each) a minute, holds honest", lit == 600 && honest);
    lit = walk(lost, START, START + 11 * MIN, LedColour::Purple, honest);
    check("no base: purple starts 10 min after the start, holds honest", lit > 0 && lit <= 600 && honest);

    // ---------------------------------------------------------------- low battery: red every 5 s
    LedInputs low = linked;
    low.batteryPercent = 14;
    expect("low battery (14 %) beats linked: red", at(low, 10 * MIN), LedColour::Red);
    expect("low battery: red again 5 s later", at(low, 10 * MIN + 5000), LedColour::Red);
    lit = walk(low, 10 * MIN, 10 * MIN + 60000, LedColour::Blue, honest);
    check("low battery: blue never shows while it applies", lit == 0 && honest);
    lit = walk(low, 10 * MIN, 10 * MIN + 60000, LedColour::Red, honest);
    check("low battery: 12 blinks of 50 ms a minute, holds honest", lit == 600 && honest);
    low.batteryPercent = 15;
    expect("15 % is not low: blue", at(low, 10 * MIN), LedColour::Blue);

    // ---------------------------------------------------------------- command from the base: cyan flash
    LedInputs cmd = linked;
    cmd.command = true;
    cmd.commandMs = 10 * MIN + 3000;
    expect("command: cyan", at(cmd, 10 * MIN + 3000), LedColour::Cyan);
    expect("command: cyan for 150 ms", at(cmd, 10 * MIN + 3149), LedColour::Cyan);
    expect("command: over after 150 ms", at(cmd, 10 * MIN + 3150), LedColour::Off);
    cmd.commandMs = 10 * MIN - 20; // flash runs to 10 * MIN + 130, across the blue blink at 10 * MIN
    expect("command before the blue blink: cyan", at(cmd, 10 * MIN - 10), LedColour::Cyan);
    expect("...the blue blink wins while it is lit", at(cmd, 10 * MIN + 10), LedColour::Blue);
    expect("...and the flash carries on after it", at(cmd, 10 * MIN + 60), LedColour::Cyan);
    expect("...until its 150 ms are up", at(cmd, 10 * MIN + 130), LedColour::Off);

    // ---------------------------------------------------------------- button: battery level for 2 s
    LedInputs btn = linked;
    btn.button = true;
    btn.buttonMs = 10 * MIN + 1000;
    btn.batteryPercent = 80;
    expect("button, 80 %: green", at(btn, 10 * MIN + 1000), LedColour::Green);
    btn.batteryPercent = 50;
    expect("button, 50 %: green", at(btn, 10 * MIN + 1000), LedColour::Green);
    btn.batteryPercent = 49;
    expect("button, 49 %: yellow", at(btn, 10 * MIN + 1000), LedColour::Yellow);
    btn.batteryPercent = 15;
    expect("button, 15 %: yellow", at(btn, 10 * MIN + 1000), LedColour::Yellow);
    btn.batteryPercent = 14;
    expect("button, 14 %: red", at(btn, 10 * MIN + 1000), LedColour::Red);
    btn.batteryPercent = 80;
    expect("button: still showing after 1999 ms", at(btn, 10 * MIN + 2999), LedColour::Green);
    expect("button: over after 2 s", at(btn, 10 * MIN + 3000), LedColour::Off);
    btn.command = true;
    btn.commandMs = 10 * MIN + 1500;
    expect("command during the button display: cyan first", at(btn, 10 * MIN + 1550), LedColour::Cyan);
    expect("...then back to the battery level", at(btn, 10 * MIN + 1700), LedColour::Green);
    btn.batteryPercent = -1;
    btn.command = false;
    expect("button with no battery reading: dark", at(btn, 10 * MIN + 1000), LedColour::Off);

    // ---------------------------------------------------------------- millis() wrap after 49.7 days
    LedInputs wrap = base;
    wrap.startMs = 0xFFFFFF00u;
    expect("power on across the millis() wrap", at(wrap, 0x00000100u), LedColour::White);
    wrap.baseHeard = true;
    wrap.baseHeardMs = 0xFFFFF000u;
    uint32_t w = 0x00002710u * 10; // a multiple of 10 s after the wrap
    expect("linked across the millis() wrap", at(wrap, w - (w % 10000)), LedColour::Blue);

    // ---------------------------------------------------------------- colour mixes
    LedMix amber = collarLedMix(LedColour::Amber), yellow = collarLedMix(LedColour::Yellow);
    LedMix purple = collarLedMix(LedColour::Purple), cyan = collarLedMix(LedColour::Cyan);
    check("amber = red + a little green", amber.red && amber.green > 0 && !amber.blue && !amber.white);
    check("yellow = red + more green than amber", yellow.red && yellow.green > amber.green);
    check("purple = red + blue", purple.red && purple.blue > 0 && !purple.green);
    check("cyan = green + blue, no red", !cyan.red && cyan.green > 0 && cyan.blue > 0);
    LedMix off = collarLedMix(LedColour::Off);
    check("off = everything off", !off.red && !off.green && !off.blue && !off.white);

    if (failures) {
        printf("%d check(s) FAILED\n", failures);
        return 1;
    }
    printf("all LED checks passed\n");
    return 0;
}
