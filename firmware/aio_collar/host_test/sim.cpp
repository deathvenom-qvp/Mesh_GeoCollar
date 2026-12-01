// Host simulation of the collar's two battery channels: BQ24074 charger + 22 uF + 400k divider + optional battery (v0.9 values).
#include "configuration.h"
#include <Arduino.h>
#include "CollarBattery.h"
#include <cmath>
#include <cstdlib>
#include <cstring>

struct Chan {
    bool battery = false;   // battery plugged
    double ocv = 3.9;       // battery open-circuit voltage
    double rint = 0.15;     // battery + protection resistance
    double soc_v_per_c = 0; // crude: volts gained per coulomb charged
    double node = 0;        // BAT pin voltage when no battery (capacitor)
    bool ce_high = false;   // charger paused
    double hunt_t = 0;      // phase of the charger's battery-detect cycle
    double cap = 10e-6;     // 22 uF 6.3 V 0402, derated for DC bias
};
static Chan ch[2];
static bool usb = false;
static double tnow = 0; // seconds
static const double RDIV = 400e3; // 200k + 200k

static double vbat(int i) // present voltage at the BAT pin
{
    Chan &c = ch[i];
    if (c.battery) {
        bool charging = usb && !c.ce_high && c.ocv < 4.2;
        double ichg = charging ? fmin(0.89, (4.2 - c.ocv) / c.rint) : 0;
        return c.ocv + ichg * c.rint;
    }
    return c.node;
}
static void advance(double dt)
{
    for (double t = 0; t < dt; t += 0.001) {
        for (int i = 0; i < 2; i++) {
            Chan &c = ch[i];
            if (c.battery) {
                bool charging = usb && !c.ce_high && c.ocv < 4.2;
                double ichg = charging ? fmin(0.89, (4.2 - c.ocv) / c.rint) : 0;
                c.ocv += ichg * 0.001 * c.soc_v_per_c;
                c.node = c.ocv;
                continue;
            }
            if (usb && !c.ce_high) {
                // charger hunting on an empty connector: 250 ms detect sink (7.5 mA), 250 ms charge, repeat
                c.hunt_t += 0.001;
                double ph = fmod(c.hunt_t, 0.5);
                if (ph < 0.25) c.node = fmin(4.2, c.node + 0.1 * 0.001 / c.cap);          // 100 mA precharge into the cap
                else c.node = fmax(0.0, c.node - 7.5e-3 * 0.001 / c.cap);                  // detect sink
            } else if (usb && c.ce_high) {
                c.node -= c.node / (RDIV * c.cap) * 0.001;                                // only the divider
                if (c.node < 1.8) c.node += 7.5e-3 * 0.001 / c.cap * 0.02;               // weak short-circuit source keeps it near 1.8 V
            } else {
                c.node -= c.node / (RDIV * c.cap) * 0.001;                                // no input: decays to 0
            }
        }
        tnow += 0.001;
    }
}
// ---- Arduino mocks
void pinMode(uint8_t, uint8_t) {}
void analogSetPinAttenuation(uint8_t, int) {}
void digitalWrite(uint8_t pin, uint8_t v)
{
    if (pin == COLLAR_PIN_CHG1_DIS) ch[0].ce_high = v;
    if (pin == COLLAR_PIN_CHG2_DIS) ch[1].ce_high = v;
}
int digitalRead(uint8_t pin) { return pin == EXT_PWR_DETECT ? usb : 0; }
uint32_t analogReadMilliVolts(uint8_t pin)
{
    int i = pin == COLLAR_PIN_BAT2_ADC ? 1 : 0;
    double noise = (rand() % 21 - 10) / 1000.0; // +-10 mV at the pin
    double v = vbat(i) / 2 + noise;
    return v < 0 ? 0 : (uint32_t)(v * 1000);
}
uint32_t millis() { return (uint32_t)(tnow * 1000) + 4294900000u; } // start near the 32-bit wrap on purpose

static int fails = 0;
static void run(double seconds)
{
    CollarBattery &b = CollarBattery::instance();
    double end = tnow + seconds;
    while (tnow < end) {
        uint32_t wait = b.step(millis());
        advance(wait / 1000.0);
    }
}
static void expect(const char *what, int count, int p1, int p2, int lo = -1, int hi = -1)
{
    CollarBattery &b = CollarBattery::instance();
    char txt[64];
    b.describe(txt, sizeof(txt));
    bool ok = b.count() == count && b.present(0) == (bool)p1 && b.present(1) == (bool)p2;
    if (lo >= 0) ok = ok && b.unifiedMv() >= lo && b.unifiedMv() <= hi;
    printf("%-58s -> %-28s unified %4u mV  paused %d%d  %s\n", what, txt, b.unifiedMv(), ch[0].ce_high, ch[1].ce_high, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}
int main()
{
    // 1. one battery, no USB
    ch[0].battery = true; ch[0].ocv = 3.90;
    run(5);  expect("battery power, battery 1 only", 1, 1, 0, 3880, 3920);
    // 2. second battery plugged in, no USB
    ch[1].battery = true; ch[1].ocv = 3.70;
    run(5);  expect("battery power, both (3.90 / 3.70)", 2, 1, 1, 3780, 3820);
    // 3. USB plugged with both
    usb = true;
    run(10); expect("USB, both charging", 2, 1, 1, 3750, 4210);
    if (ch[0].ce_high || ch[1].ce_high) { printf("FAIL: a present battery's charger is paused\n"); fails++; }
    // 4. pull battery 2 while on USB
    ch[1].battery = false; ch[1].node = 4.1;
    run(12); expect("USB, battery 2 pulled (charger hunts, then test)", 1, 1, 0, 3880, 4210);
    if (!ch[1].ce_high) { printf("FAIL: empty connector's charger should be paused\n"); fails++; }
    run(200); expect("USB, battery 2 still out after 200 s of re-tests", 1, 1, 0);
    // 5. plug battery 2 back in on USB
    ch[1].battery = true; ch[1].ocv = 3.60;
    run(8);  expect("USB, battery 2 plugged back in", 2, 1, 1);
    if (ch[1].ce_high) { printf("FAIL: charger 2 should be running again\n"); fails++; }
    // 6. unplug USB
    usb = false;
    run(5);  expect("USB removed, both", 2, 1, 1);
    // 7. remove battery 1 off USB (collar keeps running from battery 2)
    ch[0].battery = false; ch[0].node = 0;
    run(5);  expect("battery power, battery 2 only", 1, 0, 1);
    // 8. USB with no battery at all
    ch[1].battery = false; ch[1].node = 0; usb = true;
    run(10); expect("USB, no battery at all", 0, 0, 0, 0, 0);
    if (!ch[0].ce_high || !ch[1].ce_high) { printf("FAIL: both chargers should be paused\n"); fails++; }
    // 9. boot on USB with only battery 2 (fresh decision after a power-source change)
    usb = false; run(3); ch[1].battery = true; ch[1].ocv = 4.05; usb = true;
    run(10); expect("USB, battery 2 only", 1, 0, 1);
    // 10. long run on USB with a full battery: count routine re-tests in one hour
    ch[1].ocv = 4.2;
    run(3700); expect("USB, an hour later", 1, 0, 1, 4150, 4250);
    printf("%s\n", fails ? "SOME CHECKS FAILED" : "all checks passed");
    return fails;
}
