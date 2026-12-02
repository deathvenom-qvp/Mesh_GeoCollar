#pragma once
// AIO GPS collar: drives the hat's buzzer, vibration motor and shock stage. GeoCollar (firmware/GeoCollar) decides
// when, through start() and stop(): the collar takes no commands of its own from the mesh, so the base station's
// authenticated GeoCollar link is the only way in.
// Untested on hardware - review, build and bench-test with a resistor load before use on an animal.

#include "concurrency/OSThread.h"

#if defined(AIO_COLLAR)

#include <esp_timer.h>

// ---------------------------------------------------------------- safety configuration
#ifndef COLLAR_MAX_INTENSITY
#define COLLAR_MAX_INTENSITY 100 // OpenShock scale 0..100, clamp lower for a small animal
#endif
#define COLLAR_MIN_DURATION_MS 300   // OpenShock minimum
#define COLLAR_MAX_DURATION_MS 30000 // hard cap per action
#ifndef COLLAR_SHOCK_BUDGET_MS
#define COLLAR_SHOCK_BUDGET_MS 10000 // shock time: up to 10 s at once, refilling at 10 s a minute (at most ~20 s in 60 s)
#endif
#ifndef COLLAR_VIBE_MAX_DUTY
#define COLLAR_VIBE_MAX_DUTY 88 // % PWM at level 100: the motor runs straight from VSYS (v0.13: R26 0R), 88 % of 4.2 V = its 3.7 V rating
#endif
#ifndef COLLAR_WARN_BEFORE_SHOCK
#define COLLAR_WARN_BEFORE_SHOCK 1 // short tone before every shock (recommended)
#endif

class CollarModule : private concurrency::OSThread
{
  public:
    enum class Action : uint8_t { Shock = 1, Vibrate = 2, Sound = 3 };

    CollarModule();

    /// Start an action, replacing any that is running. Intensity is clamped to 0..COLLAR_MAX_INTENSITY and the
    /// duration to COLLAR_MIN_DURATION_MS..COLLAR_MAX_DURATION_MS; Sound is always at full volume. Returns false
    /// (and the reason in lastError) if it is refused. A shock that fails later (the stage does not arm, or USB
    /// comes in during the warning tone) turns into a vibration at 100 by itself.
    bool start(Action action, uint8_t intensity, uint16_t durationMs);
    /// Immediately stop everything and disarm the shock stage.
    void stop(const char *why);
    /// An action is playing (including the warning tone and arming before a shock).
    bool busy() const { return state != State::Idle; }

    const char *lastError = "";

  protected:
    int32_t runOnce() override;

  private:
    enum class State : uint8_t { Idle, Warn, Arming, Active };
    State state = State::Idle;
    Action action = Action::Sound;
    uint8_t intensity = 0;
    uint32_t phaseStart = 0;
    uint32_t endAt = 0;
    uint16_t durationMs = 0;
    bool faultLatched = false;
    bool disarmPending = false; // a shock stopped: check at disarmCheckAt that the stage let go
    uint32_t disarmCheckAt = 0;
    float budgetMs = 0; // leaky bucket of recent shock time
    uint32_t budgetStamp = 0;
    esp_timer_handle_t deadline = nullptr;

    void armOn();
    void armOff();
    void pulsesOn(uint8_t inten);
    void outputsOff();
    void insteadOfShock(const char *why);
    uint32_t senseMv() const;
    bool usbPresent() const;
    static void deadlineCb(void *arg);
};

extern CollarModule *collarModule;

#endif
