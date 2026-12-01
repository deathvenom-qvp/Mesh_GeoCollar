#pragma once
// AIO GPS collar v0.5: one or two single-cell Li-ion batteries, reported as one battery.
// Untested skeleton for the AIO collar PCB - review, build and bench-test before relying on it.
//
// Hardware (schematic page "1 Power"):
//   Each battery has its own BQ24074 charger (U2 for battery 1 on J2, U8 for battery 2 on J7). Each charger's
//   system output goes through an ideal diode (U9, U10) to the shared VSYS rail. So:
//     * on USB both batteries charge independently to 4.2 V, each with its own current limit;
//     * on battery power the fuller battery carries the load until the two voltages meet, then they share.
//       That is the balancing: it is done by the hardware and needs no firmware.
//   Battery 2 is optional. With J7 empty its sense node sits at 0 V on battery power.
//
// What this class does:
//   * reads both battery voltages (IO1, IO2, 1:2 dividers);
//   * decides which batteries are really there. On battery power that is simply "voltage above 2.5 V".
//     On USB a charger with nothing connected still holds its BAT pin near 4.2 V, so the voltage alone proves
//     nothing. The class pauses that charger for 3 s (IO45 / IO46 drive ~CE high) and watches the pin:
//     a real battery holds its voltage, an empty connector's 10 uF capacitor sags through the divider;
//   * leaves the charger of an empty connector paused, so it does not hunt and the charge LED tells the truth,
//     and wakes it for 3 s once a minute so a battery whose protection circuit has opened can recover;
//   * re-tests a battery it believes is present once an hour, and at once if its voltage jumps (a charger
//     hunting on a connector whose battery was pulled swings by more than a volt);
//   * gives Meshtastic one voltage (capacity-weighted mean of the batteries that are present), from which the
//     stock code derives one percentage. firmware/build.sh adds the hook to src/Power.cpp that asks for it
//     (aio_collar/add_power_hook.py). This class owns ADC1: Meshtastic is given no BATTERY_PIN (see variant.h).

#include "configuration.h"

#if defined(AIO_COLLAR)

#include "concurrency/OSThread.h"

// Capacities are only used as weights for the unified value. Leave them equal for two identical batteries.
#ifndef COLLAR_BAT1_MAH
#define COLLAR_BAT1_MAH 1000
#endif
#ifndef COLLAR_BAT2_MAH
#define COLLAR_BAT2_MAH 1000
#endif
#ifndef COLLAR_BAT_DIVIDER
#define COLLAR_BAT_DIVIDER 2.0f // 220k / 220k
#endif

#define COLLAR_BAT_PRESENT_MV 2500    // below this a connector counts as empty
#define COLLAR_BAT_GONE_MV 2300       // off USB a present battery must fall below this to count as gone
#define COLLAR_BAT_SAG_MV 150         // a real battery sags less than this between the two probe samples
#define COLLAR_BAT_SETTLE_EARLY_MS 400 // first sample after the charger is paused
#define COLLAR_BAT_SETTLE_LATE_MS 3000 // second sample; an empty connector has lost about 45 % by now
#define COLLAR_BAT_KICK_MS 3000        // charger on this long before re-testing an empty connector
#define COLLAR_BAT_PROBE_PRESENT_MS 3600000UL // routine re-check of a present battery while on USB: hourly
#define COLLAR_BAT_JUMP_MV 400         // ...and at once if its voltage jumps this much between two readings
#define COLLAR_BAT_PROBE_ABSENT_MS 60000UL   // re-check an empty connector every minute while on USB
#define COLLAR_BAT_IMBALANCE_MV 300   // log a warning if two batteries differ by more than this off USB

class CollarBattery : private concurrency::OSThread
{
  public:
    static CollarBattery &instance();

    /// Number of batteries found: 0, 1 or 2.
    uint8_t count() const { return (pack[0].present ? 1 : 0) + (pack[1].present ? 1 : 0); }
    bool present(uint8_t i) const { return i < 2 && pack[i].present; }
    /// Terminal voltage of one battery in mV (0 if it is not there).
    uint16_t packMv(uint8_t i) const { return present(i) ? (uint16_t)(pack[i].mv + 0.5f) : 0; }
    /// One voltage for the whole collar: capacity-weighted mean of the batteries that are present, 0 if none.
    uint16_t unifiedMv() const;
    bool usbPresent() const;
    /// True while a presence test is running (the affected charger is paused for a few seconds).
    bool probing() const { return pack[0].phase != Phase::Idle || pack[1].phase != Phase::Idle; }
    /// "2 batteries 3980/3950 mV" style text for logs and the !battery reply. Returns the length written.
    size_t describe(char *buf, size_t len) const;

    /// One step of the state machine. Public so a host test can drive it; the firmware calls it from runOnce().
    uint32_t step(uint32_t nowMs);

  protected:
    int32_t runOnce() override;

  private:
    CollarBattery();

    enum class Phase : uint8_t { Idle, Kick, Settle };
    struct Pack {
        float mv = 0;          // filtered reading, valid while present
        uint16_t lastRaw = 0;  // previous unfiltered reading
        uint16_t early = 0;    // first probe sample
        bool present = false;
        bool known = false;    // a decision has been made since the power source last changed
        bool paused = false;   // charger paused by us
        uint8_t steady = 0;    // consecutive steady readings above the threshold while paused and "absent"
        Phase phase = Phase::Idle;
        uint32_t phaseStart = 0;
        uint32_t nextProbe = 0;
    };
    Pack pack[2];
    bool usbKnown = false;
    bool lastUsb = false;
    bool imbalanceLogged = false;

    uint16_t readMv(uint8_t i) const;
    void setPaused(uint8_t i, bool paused);
    void decide(uint8_t i, bool here, uint16_t raw);
};

/// Hook for src/Power.cpp (AnalogBatteryLevel::getBattVoltage): unified battery voltage in mV.
uint16_t collarBatteryMv();

#endif
