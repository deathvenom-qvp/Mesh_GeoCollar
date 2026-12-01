#pragma once
// AIO collar v0.11: the RGBW status LED (XL-5050RGBW, common anode on 3V3).
//
//   green  IO42, blue IO21, white IO13: active LOW through 100R, dimmed with PWM (LEDC).
//   red    the chargers' ~CHG line through R7 1k. The chargers pull it low while charging, so red lights by
//          itself whenever a battery charges. IO12 sits on the same line (R8 100k pull-up): the firmware lights
//          red by pulling IO12 low (open drain, never driven high, so it cannot fight a charger) and reads the
//          charge state from IO12 while it lets go of it.
//
// The colours and patterns are in CollarLedPattern.h. This class reads the inputs (USB, charging, battery level,
// base station heard, commands, button presses) and drives the pins.

#include "configuration.h"

#if defined(AIO_COLLAR)

#include "CollarLedPattern.h"
#include "Observer.h"
#include "concurrency/OSThread.h"
#include <esp_sleep.h>

#if !MESHTASTIC_EXCLUDE_INPUTBROKER
#include "input/InputBroker.h"
#endif

#ifndef COLLAR_LED_POLL_MS
#define COLLAR_LED_POLL_MS 500 // USB, charging and battery level are read at least this often
#endif
#ifndef COLLAR_LED_PWM_HZ
#define COLLAR_LED_PWM_HZ 10000 // same as the shock stage's ARM square wave, so the two can share an LEDC timer
#endif

class CollarLed : private concurrency::OSThread
{
  public:
    CollarLed();

    /// The base station is in reach (GeoCollar calls this while it is).
    void baseHeard();
    /// A command from the base station or the phone app was carried out: one quick cyan flash.
    void commandReceived();
    /// True while a charger is charging (read from the ~CHG line, not Meshtastic's guess from USB).
    bool charging() const { return in.charging; }
    /// All four channels off and let go, for deep sleep.
    void off();

  protected:
    int32_t runOnce() override;

  private:
    LedInputs in;
    bool redDriven = false; // IO12 is held low by us, so it cannot be read as the charge state just now
    bool stopped = false;

    void show(LedColour colour, bool mayDriveRed);
    void setRed(bool on);

    // Light sleep (power saving) stops the PWM clock, so go dark first and pick up again afterwards.
    int beforeLightSleep(void *);
    int afterLightSleep(esp_sleep_wakeup_cause_t cause);
    CallbackObserver<CollarLed, void *> lightSleepObserver =
        CallbackObserver<CollarLed, void *>(this, &CollarLed::beforeLightSleep);
    CallbackObserver<CollarLed, esp_sleep_wakeup_cause_t> lightSleepEndObserver =
        CallbackObserver<CollarLed, esp_sleep_wakeup_cause_t>(this, &CollarLed::afterLightSleep);

#if !MESHTASTIC_EXCLUDE_INPUTBROKER
    int handleInputEvent(const InputEvent *event);
    CallbackObserver<CollarLed, const InputEvent *> inputObserver =
        CallbackObserver<CollarLed, const InputEvent *>(this, &CollarLed::handleInputEvent);
#endif
};

extern CollarLed *collarLed;

#endif
