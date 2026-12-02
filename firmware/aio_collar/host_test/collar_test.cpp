// PC test for CollarModule (the hat's buzzer, motor and shock stage): the order of steps before a shock, the
// refusals, the limits, the disarm check after a shock and the independent deadline. The pins, the LEDC
// peripheral, the esp_timer and the stage's sense voltage are simulated here.
// Run with: make -C firmware/aio_collar/host_test
#include "configuration.h"
#include "CollarLed.h"
#include "CollarModule.h"
#include <Arduino.h>
#include <cstring>
#include <driver/gpio.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include <map>
#include <set>

// ---------------------------------------------------------------- simulated hardware
static uint32_t t = 4294960000u; // millis(), starts near the 32-bit wrap on purpose
static bool usb = false;
static bool stageWorks = true; // the rail comes up when the charge pump runs
static bool stageStuck = false; // the rail stays up after the charge pump stops (the fault the disarm check finds)
static std::map<uint8_t, uint32_t> pwm; // pins the LEDC drives, and their duty
static const uint32_t VIBE_FULL = 900; // level 100 = 88 % of 1023: the motor's 3.7 V on a 4.2 V battery
static std::map<uint8_t, uint32_t> pwmHz;
static std::set<uint8_t> toGpio; // pins the GPIO matrix has taken off LEDC (LEDC still holds them)
static uint32_t armOffAt = t - 100000;

static esp_timer_cb_t timerCb;
static void *timerArg;
static bool timerOn = false;
static uint32_t timerAt;

uint32_t millis() { return t; }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
void analogSetPinAttenuation(uint8_t, int) {}
int digitalRead(uint8_t pin) { return pin == EXT_PWR_DETECT && usb ? HIGH : LOW; }
static bool on(uint8_t pin) { return pwm.count(pin) != 0 && toGpio.count(pin) == 0; }
uint32_t analogReadMilliVolts(uint8_t pin)
{
    if (pin != COLLAR_PIN_SHOCK_SENSE)
        return 0;
    // the arm-hold capacitor keeps the rail up for up to ~200 ms after the square wave stops
    bool rail = (stageWorks && (on(COLLAR_PIN_SHOCK_ARM) || t - armOffAt < 200)) || stageStuck;
    return rail ? 4000 / 2 : 0;
}
static bool buzzerOnLedc = false; // the driver must leave the buzzer to the tone task
bool ledcAttach(uint8_t pin, uint32_t freq, uint8_t)
{
    if (pwm.count(pin))
        return false; // "already attached", like the real one
    if (pin == PIN_BUZZER)
        buzzerOnLedc = true;
    pwmHz[pin] = freq;
    pwm[pin] = 0;
    return true;
}
bool ledcWrite(uint8_t pin, uint32_t duty)
{
    pwm[pin] = duty;
    return true;
}
bool ledcDetach(uint8_t pin)
{
    if (pin == COLLAR_PIN_SHOCK_ARM && on(pin))
        armOffAt = t;
    pwm.erase(pin);
    toGpio.erase(pin);
    return true;
}
// Arduino's tone task, run at once here (the real one runs on its own task, a moment later)
void tone(uint8_t pin, unsigned int frequency, unsigned long)
{
    pwmHz[pin] = frequency;
    pwm[pin] = 512;
}
void noTone(uint8_t pin) { pwm.erase(pin); }
// the deadline's way out: the pin leaves LEDC in the GPIO matrix and is driven low
int gpio_set_level(gpio_num_t, uint32_t) { return 0; }
void esp_rom_gpio_connect_out_signal(uint32_t pin, uint32_t signal, bool, bool)
{
    if (signal != SIG_GPIO_OUT_IDX)
        return;
    if (pin == COLLAR_PIN_SHOCK_ARM && on(pin))
        armOffAt = t;
    toGpio.insert((uint8_t)pin);
}
int esp_timer_create(const esp_timer_create_args_t *args, esp_timer_handle_t *out)
{
    timerCb = args->callback;
    timerArg = args->arg;
    *out = reinterpret_cast<esp_timer_handle_t>(1);
    return 0;
}
int esp_timer_start_once(esp_timer_handle_t, uint64_t us)
{
    if (timerOn)
        return 1; // ESP_ERR_INVALID_STATE, like the real one
    timerOn = true;
    timerAt = t + (uint32_t)(us / 1000);
    return 0;
}
int esp_timer_stop(esp_timer_handle_t)
{
    if (!timerOn)
        return 1; // ESP_ERR_INVALID_STATE: not running (or already firing), like the real one
    timerOn = false;
    return ESP_OK;
}

// CollarModule.cpp's deep-sleep hook calls the LED; the LED itself is tested in led_test.
CollarLed *collarLed = nullptr;
void CollarLed::off() {}
void variant_shutdown();

// ---------------------------------------------------------------- scheduler: runs runOnce() like Meshtastic does
struct Probe : CollarModule {
    using CollarModule::runOnce;
};
static Probe *m;
static uint32_t nextRun;
static bool hung = false; // the module thread stops running (the esp_timer still does)

static void takeRequest()
{
    if (concurrency::lastIntervalRequest >= 0) {
        nextRun = t + (uint32_t)concurrency::lastIntervalRequest;
        concurrency::lastIntervalRequest = -1;
    }
}
static void advance(uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i++) {
        t++;
        if (timerOn && t == timerAt) {
            timerOn = false;
            timerCb(timerArg);
        }
        takeRequest();
        if (!hung && (int32_t)(t - nextRun) >= 0) {
            int32_t r = m->runOnce();
            concurrency::lastIntervalRequest = -1; // the return value wins over anything set inside runOnce
            nextRun = t + (uint32_t)r;
        }
    }
}
static Probe *fresh()
{
    delete m;
    usb = false;
    stageWorks = true;
    stageStuck = false;
    hung = false;
    pwm.clear();
    toGpio.clear();
    m = new Probe();
    takeRequest();
    return m;
}
static bool start(CollarModule::Action a, uint8_t level, uint16_t ms)
{
    bool ok = m->start(a, level, ms);
    takeRequest();
    return ok;
}

static int failures = 0, checks = 0;
static void check(bool ok, const char *what)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL: %s\n", what);
    }
}
static bool allOff()
{
    return !on(COLLAR_PIN_SHOCK_ARM) && !on(COLLAR_PIN_SHOCK_PULSE) && !on(COLLAR_PIN_VIBE) && !on(PIN_BUZZER);
}
using A = CollarModule::Action;

int main()
{
    // A shock: warning tone, then the charge pump, then pulses only once the rail is proven up, then off.
    fresh();
    check(start(A::Shock, 50, 1000), "shock starts");
    check(on(PIN_BUZZER) && !on(COLLAR_PIN_SHOCK_ARM), "warning tone first, stage not armed");
    advance(490);
    check(on(PIN_BUZZER) && !on(COLLAR_PIN_SHOCK_ARM), "still warning at 490 ms");
    advance(30);
    check(!on(PIN_BUZZER) && on(COLLAR_PIN_SHOCK_ARM) && !on(COLLAR_PIN_SHOCK_PULSE), "armed after the tone, no pulses yet");
    advance(60);
    check(on(COLLAR_PIN_SHOCK_PULSE) && pwmHz[COLLAR_PIN_SHOCK_PULSE] == 5 + 50 * 75 / 100, "pulses at the rate for level 50");
    check(m->busy(), "busy while shocking");
    advance(1000);
    check(allOff() && !m->busy(), "everything off after the duration");
    advance(600); // the disarm check has run
    check(start(A::Shock, 50, 300), "a second shock still works (the disarm check passed)");
    advance(500 + 60 + 300 + 20);
    check(allOff() && !m->busy(), "second shock ran and ended");

    // Refusals.
    fresh();
    check(!start(A::Shock, 0, 1000) && !strcmp(m->lastError, "intensity 0") && allOff(), "level 0 is refused");
    usb = true;
    check(!start(A::Shock, 50, 1000) && allOff(), "no shock on USB");
    check(start(A::Vibrate, 50, 300), "vibrate still works on USB");
    advance(400);
    usb = false;

    // USB plugged in during a shock stops it.
    fresh();
    start(A::Shock, 50, 2000);
    advance(600);
    check(on(COLLAR_PIN_SHOCK_PULSE), "shocking");
    usb = true;
    advance(20);
    check(allOff() && !m->busy(), "USB stops a running shock");

    // The rail does not come up: no pulses but a full vibration instead, and no more shocks until a restart.
    fresh();
    stageWorks = false;
    start(A::Shock, 50, 1000);
    advance(600);
    check(!on(COLLAR_PIN_SHOCK_ARM) && !on(COLLAR_PIN_SHOCK_PULSE), "arming fault: stopped before any pulse");
    check(on(COLLAR_PIN_VIBE) && pwm[COLLAR_PIN_VIBE] == VIBE_FULL, "arming fault: vibrates at 100 instead");
    advance(1000);
    check(allOff() && !m->busy(), "the vibration ends after the shock's duration");
    check(!start(A::Shock, 50, 1000) && strstr(m->lastError, "fault"), "arming fault latches");

    // USB comes in during the warning tone: no arming, a full vibration instead.
    fresh();
    start(A::Shock, 50, 1000);
    advance(300);
    usb = true;
    advance(300);
    check(!on(COLLAR_PIN_SHOCK_ARM) && on(COLLAR_PIN_VIBE) && pwm[COLLAR_PIN_VIBE] == VIBE_FULL, "USB during the warning: vibrate instead");
    usb = false;
    advance(1000);

    // The rail stays up after a shock: found by the check 500 ms later, then shocks are refused.
    fresh();
    start(A::Shock, 50, 300);
    advance(600);
    stageStuck = true;
    advance(320); // the shock ends
    check(!m->busy(), "shock ended");
    advance(400);
    check(start(A::Vibrate, 10, 300), "vibrate allowed while the check is pending");
    advance(400);
    check(!start(A::Shock, 50, 300) && strstr(m->lastError, "fault"), "stage still armed after stop: fault latched");

    // The shock time budget: up to 10 s at once, refilling at 10 s a minute.
    fresh();
    check(start(A::Shock, 10, 10000), "10 s shock allowed");
    advance(500 + 60 + 10000 + 600);
    // 11.16 s later 1.86 s of it has leaked away: 8.14 s used, so 2 s more is too much
    check(!start(A::Shock, 10, 2000) && strstr(m->lastError, "budget"), "then the budget is nearly used up");
    advance(2000);
    check(start(A::Shock, 10, 2000), "budget refills over time");

    // Limits: level and duration are clamped.
    fresh();
    start(A::Vibrate, 200, 100);
    check(pwm[COLLAR_PIN_VIBE] == VIBE_FULL, "level clamped to 100");
    advance(290);
    check(on(COLLAR_PIN_VIBE), "duration raised to 300 ms");
    advance(30);
    check(allOff(), "vibrate ends at 300 ms");

    // A new shock replaces a running one and goes through the warning and arming check again.
    fresh();
    start(A::Shock, 50, 2000);
    advance(700);
    check(on(COLLAR_PIN_SHOCK_PULSE), "first shock running");
    start(A::Shock, 20, 300);
    check(on(PIN_BUZZER) && !on(COLLAR_PIN_SHOCK_ARM) && !on(COLLAR_PIN_SHOCK_PULSE), "replacement starts with the tone, stage off");
    advance(600);
    check(on(COLLAR_PIN_SHOCK_PULSE) && pwmHz[COLLAR_PIN_SHOCK_PULSE] == 5 + 20 * 75 / 100, "replacement shocks at its own level");
    advance(400);
    check(allOff(), "replacement ended");

    // The thread is so late that the deadline passed during the warning: no arming then, a vibration instead,
    // and no fault (the stage is fine).
    fresh();
    start(A::Shock, 50, 300);
    hung = true;
    advance(500 + 40 + 300 + 100 + 50);
    check(allOff(), "deadline ended the warning tone");
    hung = false;
    advance(20);
    check(!on(COLLAR_PIN_SHOCK_ARM) && on(COLLAR_PIN_VIBE), "late after the warning: vibrate, do not arm");
    advance(1000);
    check(start(A::Shock, 50, 300), "no fault latched by a late thread");
    advance(1000);

    // Late inside the 40 ms arming window: the deadline cut the charge pump, so no fault either.
    fresh();
    start(A::Shock, 50, 300);
    advance(505); // the tone is over, the stage is arming
    check(on(COLLAR_PIN_SHOCK_ARM), "arming");
    hung = true;
    advance(40 + 300 + 100 + 50);
    check(allOff(), "deadline cut the charge pump");
    hung = false;
    advance(20);
    check(!on(COLLAR_PIN_SHOCK_PULSE) && on(COLLAR_PIN_VIBE), "late while arming: vibrate, no pulses");
    advance(1000);
    check(start(A::Shock, 50, 300), "no fault latched by a late arming check");
    advance(1000);

    // The thread first looks again just before the first deadline (start + 500 + 40 + 300 + 100): the stage arms,
    // and a new deadline from there gives the shock its full time (the first one would cut it at once).
    fresh();
    start(A::Shock, 50, 300);
    hung = true;
    advance(500 + 40 + 300 + 100 - 30);
    hung = false;
    advance(1);
    check(on(COLLAR_PIN_SHOCK_ARM), "late but within the deadline: arms");
    advance(45);
    check(on(COLLAR_PIN_SHOCK_PULSE), "and shocks");
    advance(280);
    check(on(COLLAR_PIN_SHOCK_PULSE), "for its full 300 ms");
    hung = true; // and if the thread now hangs, the new deadline still ends it
    advance(300);
    check(allOff(), "the new deadline ends it");
    hung = false;
    advance(1000);

    // USB comes in during the 40 ms arming window: a vibration, and no fault (the stage is fine).
    fresh();
    start(A::Shock, 50, 300);
    advance(510);
    check(on(COLLAR_PIN_SHOCK_ARM), "arming");
    usb = true;
    advance(40);
    check(!on(COLLAR_PIN_SHOCK_PULSE) && on(COLLAR_PIN_VIBE), "USB while arming: vibrate");
    usb = false;
    advance(1000);
    check(start(A::Shock, 50, 300), "no fault latched by USB while arming");
    advance(1000);

    // The module thread hangs: the esp_timer deadline still turns everything off.
    fresh();
    start(A::Shock, 50, 1000);
    hung = true;
    advance(500 + 40 + 1000 + 100 + 5);
    check(allOff(), "hung during the warning: deadline stops the tone");
    fresh();
    start(A::Shock, 50, 1000);
    advance(600);
    check(on(COLLAR_PIN_SHOCK_PULSE), "shocking before the hang");
    hung = true;
    advance(1000 + 20 + 5);
    check(allOff(), "hung while shocking: deadline stops the pulses and the charge pump");

    // Deep sleep lets go of everything.
    fresh();
    collarModule = m;
    start(A::Vibrate, 50, 5000);
    variant_shutdown();
    check(allOff() && !m->busy(), "deep sleep stops every output");
    collarModule = nullptr;

    check(!buzzerOnLedc, "the buzzer is left to the tone task, never put on LEDC here");

    printf("%d checks, %d failures\n", checks, failures);
    if (failures)
        return 1;
    printf("all collar checks passed\n");
    return 0;
}
