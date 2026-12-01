#pragma once
// AIO GPS collar: OpenShock-style Shock / Vibrate / Sound / Stop control inside Meshtastic.
// Untested skeleton for the AIO collar PCB - review, build and bench-test before use on an animal.

#include "SinglePortModule.h"
#include "concurrency/OSThread.h"

#if defined(AIO_COLLAR)

#include <esp_timer.h>

// ---------------------------------------------------------------- safety configuration
#ifndef COLLAR_MAX_INTENSITY
#define COLLAR_MAX_INTENSITY 100 // OpenShock scale 0..100, clamp lower for a small animal
#endif
#define COLLAR_MIN_DURATION_MS 300   // OpenShock minimum
#define COLLAR_MAX_DURATION_MS 30000 // hard cap per command
#ifndef COLLAR_SHOCK_BUDGET_MS
#define COLLAR_SHOCK_BUDGET_MS 10000 // at most 10 s of shock in any rolling 60 s
#endif
#ifndef COLLAR_WARN_BEFORE_SHOCK
#define COLLAR_WARN_BEFORE_SHOCK 1 // short tone before every shock (recommended)
#endif
// Node numbers allowed to control this collar (direct messages only). Empty = nobody.
#ifndef COLLAR_ALLOWED_NODES
#define COLLAR_ALLOWED_NODES {}
#endif

class CollarModule : public SinglePortModule, private concurrency::OSThread
{
  public:
    enum class Action : uint8_t { Stop = 0, Shock = 1, Vibrate = 2, Sound = 3 };

    CollarModule();

    /// Start an action. Returns false (and the reason in lastError) if it is refused.
    bool start(Action action, uint8_t intensity, uint16_t durationMs);
    /// Immediately stop everything and disarm the shock stage.
    void stop(const char *why);

    const char *lastError = "";

  protected:
    bool wantPacket(const meshtastic_MeshPacket *p) override;
    ProcessMessage handleReceived(const meshtastic_MeshPacket &mp) override;
    int32_t runOnce() override;

  private:
    enum class State : uint8_t { Idle, Warn, Arming, Active, DisarmCheck };
    State state = State::Idle;
    Action action = Action::Stop;
    uint8_t intensity = 0;
    uint32_t phaseStart = 0;
    uint32_t endAt = 0;
    uint16_t durationMs = 0;
    bool faultLatched = false;
    float budgetMs = 0; // leaky bucket of recent shock time
    uint32_t budgetStamp = 0;
    esp_timer_handle_t deadline = nullptr;

    bool authorised(const meshtastic_MeshPacket &mp) const;
    void commandSeen();
    bool parse(const char *txt, Action &a, int &inten, int &dur) const;
    void reply(const meshtastic_MeshPacket &req, const char *txt);
    void armOn();
    void armOff();
    void pulsesOn(uint8_t inten);
    void outputsOff();
    uint32_t senseMv() const;
    bool usbPresent() const;
    static void deadlineCb(void *arg);
};

extern CollarModule *collarModule;

#endif
