// AIO GPS collar: the hat's buzzer, vibration motor and shock stage, driven for GeoCollar (see CollarModule.h).
//
// Hardware (see schematic sheet "3 Alerts and shock", on the hat board since v0.10):
//   IO38 (HAT_IO3) must toggle (10 kHz) to keep the gate-drive charge pump alive -> P-FET powers the primary side.
//        The square wave comes from the LEDC peripheral, which keeps running if the firmware hangs without
//        resetting: then the esp_timer deadline below stops it. On a reset the pin stops toggling and the stage
//        disarms in ~100 ms.
//   IO41 (HAT_IO4) each rising edge fires one primary pulse; width is limited in hardware to ~28 us (v0.5: R35 33k, C23 1 nF).
//   IO10 (HAT_IO6) reads the switched primary rail / 2: proves the stage armed and disarmed.
//   USB present (IO11, USB_PRESENT on the hat connector) disarms the stage in hardware too.
//   IO0  side-push BOOT button (SW2) on the base edge opposite USB-C: see variant_shutdown() at the end of this file.
//
// Untested on hardware - build, bench-test with a dummy load and measure the output before any use.

#include "configuration.h"

#if defined(AIO_COLLAR)
#include "CollarBattery.h"
#include "CollarLed.h"
#include "CollarModule.h"
#include <Arduino.h>
#include <atomic>
#include <driver/gpio.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>

CollarModule *collarModule;

// LEDC helpers (Arduino-ESP32 3.x, which Meshtastic 2.8 uses) for the motor and the shock stage. Only the module
// thread calls these: the LEDC and pin bookkeeping behind them has no lock.
static void pwmStart(uint8_t pin, uint32_t freq, uint8_t bits, uint32_t duty)
{
    ledcAttach(pin, freq, bits);
    ledcWrite(pin, duty);
}
static void pwmStop(uint8_t pin)
{
    ledcDetach(pin);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
}

// The buzzer goes through Arduino's tone task, as Meshtastic's own beeps do: that task keeps the pin on its LEDC
// channel (Meshtastic never calls noTone), so attaching the pin here as well would fail, and the beep would come
// out at the last note's pitch. tone() and noTone() only queue a message, so the deadline may call them too.
static std::atomic<bool> buzzing{false};
static void buzzerOn()
{
    buzzing = true;
    tone(PIN_BUZZER, 2700); // the buzzer's resonance, 50 % duty: full volume
}
static void buzzerOff()
{
    if (buzzing.exchange(false))
        noTone(PIN_BUZZER); // also hands the pin back, so Meshtastic's next beep can take it
}

static const uint32_t WARN_MS = 500;   // warning tone before a shock
static const uint32_t ARM_MS = 40;     // charge pump running before the sense input is checked
static const uint32_t DISARM_MS = 500; // the arm-hold capacitor (C21/R32, 100 ms) needs up to about 200 ms to let go
static const uint32_t SLACK_MS = 100;  // the module thread can run a little late

CollarModule::CollarModule() : concurrency::OSThread("Collar")
{
    for (uint8_t pin : {COLLAR_PIN_SHOCK_ARM, COLLAR_PIN_SHOCK_PULSE, COLLAR_PIN_VIBE, PIN_BUZZER}) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
    }
    pinMode(COLLAR_PIN_USB_PRESENT, INPUT);
    CollarBattery::instance(); // one-or-two-battery monitor (Meshtastic's battery hook may have started it already)
    esp_timer_create_args_t args = {};
    args.callback = &CollarModule::deadlineCb;
    args.arg = this;
    args.name = "collar_deadline";
    esp_timer_create(&args, &deadline);
    budgetStamp = millis();
    setIntervalFromNow(1000);
}

bool CollarModule::usbPresent() const
{
    return digitalRead(COLLAR_PIN_USB_PRESENT) == HIGH;
}

uint32_t CollarModule::senseMv() const
{
    return analogReadMilliVolts(COLLAR_PIN_SHOCK_SENSE) * 2; // 47k/47k divider -> switched primary rail voltage
}

// Stops every output after ms, from the esp_timer task, even if the module thread never runs again.
static void restartDeadline(esp_timer_handle_t t, uint32_t ms)
{
    esp_timer_stop(t); // starting a running timer fails
    esp_timer_start_once(t, (uint64_t)ms * 1000ULL);
}

bool CollarModule::start(Action a, uint8_t inten, uint16_t dur)
{
    if (state != State::Idle)
        stop("superseded");
    if (inten > COLLAR_MAX_INTENSITY)
        inten = COLLAR_MAX_INTENSITY;
    if (dur < COLLAR_MIN_DURATION_MS)
        dur = COLLAR_MIN_DURATION_MS;
    if (dur > COLLAR_MAX_DURATION_MS)
        dur = COLLAR_MAX_DURATION_MS;
    if (a == Action::Shock) {
        if (inten == 0) { // the pulse rate never reaches zero, so 0 would still shock at 5 Hz
            lastError = "intensity 0";
            return false;
        }
        // leaky bucket: COLLAR_SHOCK_BUDGET_MS of shock per 60 s
        uint32_t now = millis();
        budgetMs -= (now - budgetStamp) * (COLLAR_SHOCK_BUDGET_MS / 60000.0f);
        if (budgetMs < 0)
            budgetMs = 0;
        budgetStamp = now;
        if (faultLatched) {
            lastError = "shock stage fault latched, reboot after inspection";
            return false;
        }
        if (usbPresent()) {
            lastError = "USB connected";
            return false;
        }
        if (budgetMs + dur > COLLAR_SHOCK_BUDGET_MS) {
            lastError = "shock time budget used up";
            return false;
        }
        budgetMs += dur;
        disarmPending = false; // this shock checks the arming again, and its own stop schedules the next check
    }
    action = a;
    intensity = inten;
    durationMs = dur;
    phaseStart = millis();
    if (a == Action::Shock && COLLAR_WARN_BEFORE_SHOCK) {
        buzzerOn();
        restartDeadline(deadline, WARN_MS + ARM_MS + dur + SLACK_MS);
        state = State::Warn;
    } else if (a == Action::Shock) {
        armOn();
        restartDeadline(deadline, ARM_MS + dur + SLACK_MS);
        state = State::Arming;
    } else {
        if (a == Action::Vibrate)
            pwmStart(COLLAR_PIN_VIBE, 1000, 10, (uint32_t)inten * 1023 * COLLAR_VIBE_MAX_DUTY / 10000);
        else
            buzzerOn(); // always full volume: the level is not used
        endAt = millis() + dur;
        restartDeadline(deadline, dur + 20);
        state = State::Active;
    }
    setIntervalFromNow(5);
    return true;
}

void CollarModule::armOn()
{
    pwmStart(COLLAR_PIN_SHOCK_ARM, 10000, 8, 128); // 10 kHz square wave feeds the charge pump
}

void CollarModule::armOff()
{
    pwmStop(COLLAR_PIN_SHOCK_ARM);
}

void CollarModule::pulsesOn(uint8_t inten)
{
    // intensity -> pulse rate 5..80 Hz; the hardware one-shot fixes the pulse width (~28 us on v0.5).
    // The pin has to stay high for longer than that one-shot: the pulse is made by C23/R35 from the rising
    // edge, and a falling edge that comes earlier ends it early (a fixed 0.1 % duty did that above 35 Hz,
    // so the output got weaker at high intensity). Keep the pin high for about 200 us at every rate.
    uint32_t hz = 5 + (uint32_t)inten * 75 / 100;
    uint32_t duty = (hz * 16384UL + 4999UL) / 5000UL; // 14-bit counts for 200 us at this rate
    if (duty < 16)
        duty = 16;
    pwmStart(COLLAR_PIN_SHOCK_PULSE, hz, 14, duty);
}

void CollarModule::outputsOff()
{
    pwmStop(COLLAR_PIN_SHOCK_PULSE);
    armOff();
    pwmStop(COLLAR_PIN_VIBE);
    buzzerOff();
}

void CollarModule::deadlineCb(void *)
{
    // Independent hard deadline: runs from the esp_timer task (the other core) even if the module thread is late
    // or hung. It must not touch the LEDC bookkeeping the module thread may be using at this moment, so it only
    // takes the pins off LEDC in the GPIO matrix and drives them low; the module's own stop() tidies up later
    // (the state stays busy until then), and its next pwmStart() routes the pin back to LEDC.
    for (uint8_t pin : {COLLAR_PIN_SHOCK_PULSE, COLLAR_PIN_SHOCK_ARM, COLLAR_PIN_VIBE}) {
        gpio_set_level((gpio_num_t)pin, 0);
        esp_rom_gpio_connect_out_signal(pin, SIG_GPIO_OUT_IDX, false, false);
    }
    buzzerOff();
}

void CollarModule::stop(const char *why)
{
    esp_timer_stop(deadline);
    outputsOff();
    if (state == State::Idle)
        return;
    LOG_INFO("Collar: stop (%s)", why);
    if (action == Action::Shock) {
        disarmPending = true;
        disarmCheckAt = millis() + DISARM_MS;
    }
    state = State::Idle;
}

// A shock that was accepted but cannot go on: stop, and vibrate at full strength instead, as start() does for a
// shock it refuses at once (see GeoCollar's CollarTransmitter), so the dog still gets a correction.
void CollarModule::insteadOfShock(const char *why)
{
    const uint16_t dur = durationMs;
    stop(why);
    start(Action::Vibrate, 100, dur);
}

int32_t CollarModule::runOnce()
{
    uint32_t now = millis();
    if (disarmPending && (int32_t)(now - disarmCheckAt) >= 0) {
        disarmPending = false;
        uint32_t mv = senseMv();
        if (mv > 1000) {
            LOG_ERROR("Collar: stage still armed after stop (%u mV) - fault latched", mv);
            faultLatched = true;
        }
    }
    switch (state) {
    case State::Idle:
        return disarmPending ? (int32_t)(disarmCheckAt - now) : 1000;
    case State::Warn:
        if (now - phaseStart < WARN_MS)
            return 10;
        buzzerOff();
        // Take the deadline over before arming. If it cannot be stopped, it has fired or is firing on the
        // other core: this is so late that the shock is off, so do not arm now.
        if (esp_timer_stop(deadline) != ESP_OK) {
            insteadOfShock("late");
            return 10;
        }
        if (usbPresent()) {
            insteadOfShock("USB connected");
            return 10;
        }
        armOn();
        esp_timer_start_once(deadline, (uint64_t)(ARM_MS + durationMs + SLACK_MS) * 1000ULL);
        phaseStart = now;
        state = State::Arming;
        return ARM_MS;
    case State::Arming: {
        if (now - phaseStart < ARM_MS)
            return 10;
        if (esp_timer_stop(deadline) != ESP_OK) { // so late that the deadline cut the charge pump: no fault
            insteadOfShock("late");
            return 10;
        }
        if (usbPresent()) { // USB disarms the stage in hardware: no fault either
            insteadOfShock("USB connected");
            return 10;
        }
        uint32_t mv = senseMv();
        if (mv < 2800) { // switched rail should be close to VSYS (3.4-4.4 V)
            LOG_ERROR("Collar: arming failed, rail %u mV", mv);
            faultLatched = true;
            insteadOfShock("arming fault");
            return 10;
        }
        pulsesOn(intensity);
        endAt = now + durationMs;
        restartDeadline(deadline, durationMs + 20);
        state = State::Active;
        return 10;
    }
    case State::Active:
        if ((int32_t)(now - endAt) >= 0 || (action == Action::Shock && usbPresent()))
            stop("done");
        return 10;
    }
    return 1000;
}

// ---------------------------------------------------------------- storage sleep (SLEEP/WAKE button SW2)
// Holding SW2 (GPIO0 = BUTTON_PIN) for about 5 s is Meshtastic's normal long press: the node beeps, and when
// the button is let go it plays the shutdown tones and goes into deep sleep. Before that, Meshtastic puts the
// SX1262 to sleep, switches the L76K off, holds LoRa NSS high and sets GPIO0 (any low level) as the wake-up
// source; Wi-Fi and Bluetooth are off in deep sleep. A press on SW2 wakes the collar: the ESP32-S3 restarts
// and rejoins the mesh (the strapping pins are not sampled again on a deep-sleep wake, so a press here does
// not start the bootloader). Meshtastic ignores the long press during the first 30 s after a start.
//
// Meshtastic calls variant_shutdown() just before esp_deep_sleep_start(). Here we make sure that no collar
// output is left on: stop the module (this also disarms the shock stage) and let go of every output pin.
// In deep sleep the pins float and the board's resistors hold everything off: the buzzer and motor MOSFET
// gates have 100k pull-downs, the shock stage cannot arm without the GPIO38 square wave, and the GPS P-FET
// gate (on the hat since v0.11) has a 100k pull-up (R19), so the L76K stays unpowered. No gpio_hold is used, so nothing stays latched
// after the next start.
void variant_shutdown()
{
    if (collarModule)
        collarModule->stop("deep sleep");
    if (collarLed)
        collarLed->off();
    for (uint8_t pin : {COLLAR_PIN_SHOCK_PULSE, COLLAR_PIN_SHOCK_ARM, COLLAR_PIN_VIBE, PIN_BUZZER}) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
        pinMode(pin, INPUT);
    }
    // v0.11 RGBW status LED: green/blue/white cathodes are active LOW, so drive them HIGH (off) before letting
    // go; a floating cathode draws no current, so the LED stays dark in deep sleep. IO12 lets go of the ~CHG
    // line, so red only lights if a charger is charging (on USB the collar stays awake anyway).
    for (uint8_t pin : {COLLAR_PIN_LED_G, COLLAR_PIN_LED_B, COLLAR_PIN_LED_W}) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, COLLAR_LED_OFF);
        pinMode(pin, INPUT);
    }
    pinMode(COLLAR_PIN_CHG_N, INPUT);
    pinMode(PIN_GPS_EN, INPUT); // R19 pulls the P-FET gate up: GPS power stays off
    pinMode(GPS_TX_PIN, INPUT); // an idle-high UART TX would feed the unpowered L76K through R20
}

#endif
