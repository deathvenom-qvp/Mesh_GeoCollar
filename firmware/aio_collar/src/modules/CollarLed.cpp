// AIO collar v0.11 status LED driver. CollarLed.h has the wiring, CollarLedPattern.h the colours.

#include "configuration.h"

#if defined(AIO_COLLAR)
#include "CollarBattery.h"
#include "CollarLed.h"
#include "PowerStatus.h"
#include "sleep.h"
#include <Arduino.h>
#include <driver/gpio.h>

#if ESP_ARDUINO_VERSION_MAJOR < 3
#error "CollarLed needs Arduino-ESP32 3.x, which Meshtastic 2.6 and later use"
#endif

CollarLed *collarLed;

static const uint8_t PWM_PINS[3] = {COLLAR_PIN_LED_G, COLLAR_PIN_LED_B, COLLAR_PIN_LED_W};

// PWM level from 0 (off) to 255. The cathodes are active LOW, so the pin is high for the dark part of each
// cycle. A duty of 255 at 8 bits is taken by the core as fully high, so level 0 really is off.
static void setLevel(uint8_t pin, uint8_t level)
{
    ledcWrite(pin, 255 - level);
}

CollarLed::CollarLed() : concurrency::OSThread("CollarLed")
{
    for (uint8_t pin : PWM_PINS) {
        ledcAttach(pin, COLLAR_LED_PWM_HZ, 8);
        setLevel(pin, 0);
    }
    // Red: let go of the ~CHG line before IO12 becomes an output, so it never pulls the line low by accident.
    // Open drain with the input still on, so the charge state can be read whenever we are not pulling it low.
    gpio_set_level((gpio_num_t)COLLAR_PIN_CHG_N, 1);
    pinMode(COLLAR_PIN_CHG_N, OUTPUT_OPEN_DRAIN);
    digitalWrite(COLLAR_PIN_CHG_N, HIGH);
    pinMode(COLLAR_PIN_USB_PRESENT, INPUT);

    in.startMs = millis();
#if !MESHTASTIC_EXCLUDE_INPUTBROKER
    if (inputBroker)
        inputObserver.observe(inputBroker);
#endif
    lightSleepObserver.observe(&notifyLightSleep);
    lightSleepEndObserver.observe(&notifyLightSleepEnd);
    setIntervalFromNow(0);
}

void CollarLed::baseHeard()
{
    in.baseHeard = true;
    in.baseHeardMs = millis();
}

void CollarLed::commandReceived()
{
    in.command = true;
    in.commandMs = millis();
    setIntervalFromNow(0);
}

#if !MESHTASTIC_EXCLUDE_INPUTBROKER
int CollarLed::handleInputEvent(const InputEvent *event)
{
    if (event->inputEvent == INPUT_BROKER_USER_PRESS) { // one press of SW2: show the battery level
        in.button = true;
        in.buttonMs = millis();
        setIntervalFromNow(0);
    }
    return 0;
}
#endif

int CollarLed::beforeLightSleep(void *)
{
    show(LedColour::Off, false); // otherwise a lit blink, or red held low, would stay on through the sleep
    return 0;
}

int CollarLed::afterLightSleep(esp_sleep_wakeup_cause_t)
{
    setIntervalFromNow(0);
    return 0;
}

int32_t CollarLed::runOnce()
{
    if (stopped)
        return disable();

    in.nowMs = millis();
    in.usb = digitalRead(COLLAR_PIN_USB_PRESENT) == HIGH;
    // While CollarBattery tests a battery it pauses that charger, so ~CHG says nothing useful: keep the last
    // reading. And while we pull IO12 low ourselves it reads low whatever the chargers do.
    bool testing = CollarBattery::instance().probing();
    bool readable = !redDriven && !testing;
    if (!in.usb)
        in.charging = false;
    else if (readable)
        in.charging = digitalRead(COLLAR_PIN_CHG_N) == LOW;
    in.batteryPercent = (powerStatus && powerStatus->getHasBattery()) ? powerStatus->getBatteryChargePercent() : -1;

    LedFrame frame = collarLedFrame(in);
    // Off USB the chargers are idle and red is ours to switch. On USB they own it (amber's red is the charger's
    // own light), except during a battery test, when we hold red on so amber does not flick to green, and for the
    // red blink with no battery (only then: holding red would stop the ~CHG line being read, so amber would stick).
    show(frame.colour, !in.usb || (testing && in.charging) || (in.batteryPercent < 0 && frame.colour == LedColour::Red));

    uint32_t wait = frame.holdMs < COLLAR_LED_POLL_MS ? frame.holdMs : COLLAR_LED_POLL_MS;
    if (in.usb && !readable && wait > 50)
        wait = 50; // read ~CHG again soon after letting go of it
    return wait > 0 ? (int32_t)wait : 1;
}

void CollarLed::show(LedColour colour, bool mayDriveRed)
{
    LedMix mix = collarLedMix(colour);
    setLevel(COLLAR_PIN_LED_G, mix.green);
    setLevel(COLLAR_PIN_LED_B, mix.blue);
    setLevel(COLLAR_PIN_LED_W, mix.white);
    setRed(mix.red && mayDriveRed);
}

void CollarLed::setRed(bool on)
{
    if (on == redDriven)
        return;
    digitalWrite(COLLAR_PIN_CHG_N, on ? LOW : HIGH); // open drain: HIGH only lets go of the line
    redDriven = on;
}

void CollarLed::off()
{
    stopped = true;
    show(LedColour::Off, false);
    for (uint8_t pin : PWM_PINS) {
        ledcDetach(pin);
        pinMode(pin, OUTPUT);
        digitalWrite(pin, HIGH); // cathode high: dark
        pinMode(pin, INPUT);     // then let go; a floating cathode draws no current
    }
    pinMode(COLLAR_PIN_CHG_N, INPUT); // the ~CHG line is the chargers' alone again
}

#endif
