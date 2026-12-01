// AIO GPS collar v0.5: one or two batteries reported as one. See CollarBattery.h for the hardware and the method.
// Untested skeleton - the logic has been run against a simulated battery and charger model on a PC,
// never on the board. Bench-test with one and with two batteries, on and off USB, before relying on it.

#include "configuration.h"

#if defined(AIO_COLLAR)
#include "CollarBattery.h"
#include <Arduino.h>

static const uint8_t ADC_PIN[2] = {COLLAR_PIN_BAT1_ADC, COLLAR_PIN_BAT2_ADC};
static const uint8_t DIS_PIN[2] = {COLLAR_PIN_CHG1_DIS, COLLAR_PIN_CHG2_DIS};
static const uint16_t CAP_MAH[2] = {COLLAR_BAT1_MAH, COLLAR_BAT2_MAH};

CollarBattery &CollarBattery::instance()
{
    // Created on first use: Power.cpp asks for the voltage before the modules are set up.
    static CollarBattery *self = new CollarBattery();
    return *self;
}

uint16_t collarBatteryMv()
{
    return CollarBattery::instance().unifiedMv();
}

CollarBattery::CollarBattery() : concurrency::OSThread("CollarBattery")
{
    for (uint8_t i = 0; i < 2; i++) {
        pinMode(DIS_PIN[i], OUTPUT);
        digitalWrite(DIS_PIN[i], LOW); // charging allowed
        analogSetPinAttenuation(ADC_PIN[i], ADC_11db); // full scale about 3.1 V at the pin, 6.2 V at the battery
    }
    pinMode(EXT_PWR_DETECT, INPUT);
    step(millis()); // first readings, so the very first report is already sensible
    setIntervalFromNow(200);
}

bool CollarBattery::usbPresent() const
{
    return digitalRead(EXT_PWR_DETECT) == HIGH;
}

uint16_t CollarBattery::readMv(uint8_t i) const
{
    uint32_t sum = 0;
    for (uint8_t n = 0; n < 8; n++)
        sum += analogReadMilliVolts(ADC_PIN[i]);
    return (uint16_t)(sum / 8.0f * COLLAR_BAT_DIVIDER + 0.5f);
}

void CollarBattery::setPaused(uint8_t i, bool paused)
{
    pack[i].paused = paused;
    digitalWrite(DIS_PIN[i], paused ? HIGH : LOW);
}

void CollarBattery::decide(uint8_t i, bool here, uint16_t raw)
{
    Pack &p = pack[i];
    if (!p.known || p.present != here)
        LOG_INFO("CollarBattery: battery %u %s (%u mV)", i + 1, here ? "present" : "not fitted", raw);
    p.present = here;
    p.known = true;
    p.phase = Phase::Idle;
    p.steady = 0;
}

uint16_t CollarBattery::unifiedMv() const
{
    uint32_t sum = 0, weight = 0;
    for (uint8_t i = 0; i < 2; i++)
        if (pack[i].present) {
            sum += (uint32_t)(pack[i].mv + 0.5f) * CAP_MAH[i];
            weight += CAP_MAH[i];
        }
    return weight ? (uint16_t)(sum / weight) : 0;
}

size_t CollarBattery::describe(char *buf, size_t len) const
{
    int n;
    if (count() == 2)
        n = snprintf(buf, len, "2 batteries %u/%u mV", packMv(0), packMv(1));
    else if (count() == 1)
        n = snprintf(buf, len, "1 battery (J%c) %u mV", present(0) ? '2' : '7', present(0) ? packMv(0) : packMv(1));
    else
        n = snprintf(buf, len, "no battery");
    return n < 0 ? 0 : ((size_t)n < len ? (size_t)n : len - 1);
}

uint32_t CollarBattery::step(uint32_t now)
{
    bool usb = usbPresent();
    bool changed = !usbKnown || usb != lastUsb;
    usbKnown = true;
    lastUsb = usb;

    for (uint8_t i = 0; i < 2; i++) {
        Pack &p = pack[i];
        uint16_t raw = readMv(i);

        if (changed) { // power source changed (or first run): decide again
            p.known = false;
            p.phase = Phase::Idle;
            p.steady = 0;
            p.nextProbe = now;
            setPaused(i, false);
        }

        if (!usb) {
            // On battery power an empty connector reads 0 V: its charger has no input and the ideal diode
            // blocks the other battery. The pause pins stay low so the pull-downs draw nothing.
            bool here = raw > (p.known && p.present ? COLLAR_BAT_GONE_MV : COLLAR_BAT_PRESENT_MV);
            if (!p.known || p.present != here)
                decide(i, here, raw);
        } else {
            switch (p.phase) {
            case Phase::Idle:
                if (!p.known)
                    p.present = raw > COLLAR_BAT_PRESENT_MV; // provisional until the first probe has run
                if (p.known && !p.present && p.paused) {
                    // Charger paused on an empty connector: a battery plugged in now shows up as a steady
                    // voltage. "Steady" matters, the capacitor of an empty connector is still falling.
                    int32_t diff = (int32_t)raw - (int32_t)p.lastRaw;
                    if (raw > COLLAR_BAT_PRESENT_MV && diff > -30 && diff < 30) {
                        if (++p.steady >= 3) {
                            decide(i, true, raw);
                            setPaused(i, false);
                            p.nextProbe = now + COLLAR_BAT_PROBE_PRESENT_MS;
                        }
                    } else {
                        p.steady = 0;
                    }
                }
                if (p.known && p.present) {
                    // A real battery moves by millivolts per second. A big jump means its charger may be
                    // hunting on an empty connector (battery pulled while on USB): test again now.
                    int32_t diff = (int32_t)raw - (int32_t)p.lastRaw;
                    if (diff > COLLAR_BAT_JUMP_MV || diff < -COLLAR_BAT_JUMP_MV)
                        p.nextProbe = now;
                }
                if ((int32_t)(now - p.nextProbe) >= 0 && p.phase == Phase::Idle) {
                    if (p.known && !p.present) {
                        setPaused(i, false); // let the charger try first: wakes a battery in protection
                        p.phase = Phase::Kick;
                    } else {
                        setPaused(i, true);
                        p.phase = Phase::Settle;
                        p.early = 0;
                    }
                    p.phaseStart = now;
                }
                break;
            case Phase::Kick:
                if (now - p.phaseStart >= COLLAR_BAT_KICK_MS) {
                    setPaused(i, true);
                    p.phase = Phase::Settle;
                    p.phaseStart = now;
                    p.early = 0;
                }
                break;
            case Phase::Settle: {
                uint32_t dt = now - p.phaseStart;
                if (!p.early && dt >= COLLAR_BAT_SETTLE_EARLY_MS)
                    p.early = raw ? raw : 1;
                if (dt >= COLLAR_BAT_SETTLE_LATE_MS) {
                    bool here = raw > COLLAR_BAT_PRESENT_MV && (int32_t)p.early - (int32_t)raw < COLLAR_BAT_SAG_MV;
                    decide(i, here, raw);
                    setPaused(i, !here); // an empty connector's charger stays paused
                    p.nextProbe = now + (here ? COLLAR_BAT_PROBE_PRESENT_MS : COLLAR_BAT_PROBE_ABSENT_MS);
                }
                break;
            }
            }
        }

        if (!p.present)
            p.mv = 0;
        else if (p.mv < 1.0f)
            p.mv = raw; // start the filter from a real value
        else
            p.mv += (raw - p.mv) * 0.5f; // same light low-pass filter the stock battery code uses
        p.lastRaw = raw;
    }

    // Two batteries that stay far apart off USB mean one is weak, much smaller, or has a bad connection.
    if (!usb && count() == 2) {
        float d = pack[0].mv - pack[1].mv;
        if (d < 0)
            d = -d;
        if (d > COLLAR_BAT_IMBALANCE_MV && !imbalanceLogged) {
            LOG_WARN("CollarBattery: batteries differ by %d mV (%u / %u)", (int)d, packMv(0), packMv(1));
            imbalanceLogged = true;
        } else if (d < COLLAR_BAT_IMBALANCE_MV - 100) {
            imbalanceLogged = false; // warn again only after they have come back together
        }
    }

    return probing() ? 200 : 1000;
}

int32_t CollarBattery::runOnce()
{
    return (int32_t)step(millis());
}

#endif
