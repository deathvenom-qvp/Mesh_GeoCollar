// AIO GPS collar: OpenShock-style Shock / Vibrate / Sound / Stop control inside Meshtastic.
//
// Commands (direct message to the collar node, from a node listed in COLLAR_ALLOWED_NODES):
//   text message  "!shock 30 1000"   "!vibrate 60 2000"   "!sound 80 500"   "!stop"   "!battery"
//   PRIVATE_APP   the same text, or OpenShock control JSON: {"type":"Shock","intensity":30,"duration":1000}
// intensity 0..100 (OpenShock scale), duration 300..30000 ms. "!stop" always works, from any node.
//
// Hardware (see schematic sheet "3 Alerts and shock", on the hat board since v0.10):
//   IO38 (HAT_IO3) must toggle (10 kHz) to keep the gate-drive charge pump alive -> P-FET powers the primary side.
//        If the CPU stops, the pump stops and the stage disarms in ~100 ms.
//   IO41 (HAT_IO4) each rising edge fires one primary pulse; width is limited in hardware to ~28 us (v0.5: R35 33k, C23 1 nF).
//   IO10 (HAT_IO6) reads the switched primary rail / 2: proves the stage armed and disarmed.
//   USB present (IO11, USB_PRESENT on the hat connector) disarms the stage in hardware too.
//   IO0  side-push BOOT button (SW2) on the USB edge of the base: see variant_shutdown() at the end of this file.
//
// Untested skeleton - build, bench-test with a dummy load and measure the output before any use.

#include "configuration.h"

#if defined(AIO_COLLAR)
#include "CollarBattery.h"
#include "CollarLed.h"
#include "CollarModule.h"
#include "MeshService.h"
#include "NodeDB.h"
#include "PowerStatus.h"
#include "main.h"
#include <Arduino.h>
#include <cstring>

CollarModule *collarModule;

static const uint32_t ALLOWED[] = COLLAR_ALLOWED_NODES;

// The nodes allowed to control the collar. For the status LED these are also "the base station".
static bool allowedNode(uint32_t node)
{
    for (uint32_t n : ALLOWED)
        if (n == node)
            return true;
    return false;
}

static bool hasWord(const char *hay, const char *word)
{
    size_t n = strlen(word);
    for (; *hay; hay++)
        if (!strncasecmp(hay, word, n))
            return true;
    return false;
}

// LEDC helpers that work with Arduino-ESP32 2.x and 3.x
#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void pwmStart(uint8_t pin, uint8_t, uint32_t freq, uint8_t bits, uint32_t duty)
{
    ledcAttach(pin, freq, bits);
    ledcWrite(pin, duty);
}
static void pwmStop(uint8_t pin, uint8_t)
{
    ledcDetach(pin);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
}
#else
static void pwmStart(uint8_t pin, uint8_t ch, uint32_t freq, uint8_t bits, uint32_t duty)
{
    ledcSetup(ch, freq, bits);
    ledcAttachPin(pin, ch);
    ledcWrite(ch, duty);
}
static void pwmStop(uint8_t pin, uint8_t ch)
{
    ledcWrite(ch, 0);
    ledcDetachPin(pin);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
}
#endif

// LEDC channels (2.x API) - kept away from the ones the buzzer/tone code uses
static const uint8_t CH_ARM = 4, CH_PULSE = 5, CH_VIBE = 6, CH_BUZZ = 7;

CollarModule::CollarModule() : SinglePortModule("collar", meshtastic_PortNum_PRIVATE_APP), concurrency::OSThread("Collar")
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

bool CollarModule::wantPacket(const meshtastic_MeshPacket *p)
{
    // Meshtastic asks every module about each packet addressed to this node or broadcast, so this is where the
    // status LED learns that the base station is in range (any packet from it counts, not just commands).
    if (collarLed && allowedNode(p->from))
        collarLed->baseHeard();
    return p->decoded.portnum == meshtastic_PortNum_PRIVATE_APP || p->decoded.portnum == meshtastic_PortNum_TEXT_MESSAGE_APP;
}

bool CollarModule::authorised(const meshtastic_MeshPacket &mp) const
{
    if (mp.to != nodeDB->getNodeNum())
        return false; // direct messages only, never channel broadcasts
    return allowedNode(mp.from);
}

bool CollarModule::parse(const char *txt, Action &a, int &inten, int &dur) const
{
    inten = 0;
    dur = 1000;
    if (txt[0] == '{') { // OpenShock control JSON (only the three fields we need)
        const char *t = strstr(txt, "\"type\"");
        const char *i = strstr(txt, "\"intensity\"");
        const char *d = strstr(txt, "\"duration\"");
        if (!t)
            return false;
        if (hasWord(t, "Shock"))
            a = Action::Shock;
        else if (hasWord(t, "Vibrate"))
            a = Action::Vibrate;
        else if (hasWord(t, "Sound"))
            a = Action::Sound;
        else if (hasWord(t, "Stop"))
            a = Action::Stop;
        else
            return false;
        // malformed JSON must not crash the node: this runs before the sender is checked
        const char *ic = i ? strchr(i, ':') : nullptr;
        const char *dc = d ? strchr(d, ':') : nullptr;
        if (ic)
            inten = atoi(ic + 1);
        if (dc)
            dur = atoi(dc + 1);
        return true;
    }
    if (txt[0] == '!')
        txt++;
    char word[12] = {0};
    int n = sscanf(txt, "%11s %d %d", word, &inten, &dur);
    if (n < 1)
        return false;
    if (!strcasecmp(word, "shock"))
        a = Action::Shock;
    else if (!strcasecmp(word, "vibrate") || !strcasecmp(word, "vibe"))
        a = Action::Vibrate;
    else if (!strcasecmp(word, "sound") || !strcasecmp(word, "beep"))
        a = Action::Sound;
    else if (!strcasecmp(word, "stop"))
        a = Action::Stop;
    else
        return false;
    return true;
}

ProcessMessage CollarModule::handleReceived(const meshtastic_MeshPacket &mp)
{
    char txt[96];
    size_t len = mp.decoded.payload.size < sizeof(txt) - 1 ? mp.decoded.payload.size : sizeof(txt) - 1;
    memcpy(txt, mp.decoded.payload.bytes, len);
    txt[len] = 0;

    bool isText = mp.decoded.portnum == meshtastic_PortNum_TEXT_MESSAGE_APP;
    if (isText && txt[0] != '!')
        return ProcessMessage::CONTINUE; // ordinary chat, not for us

    if (!strncasecmp(txt[0] == '!' ? txt + 1 : txt, "batt", 4)) { // "!battery": one line of battery status
        if (!authorised(mp))
            return ProcessMessage::CONTINUE;
        commandSeen();
        char packs[40], msg[96];
        CollarBattery::instance().describe(packs, sizeof(packs));
        // The charge state comes from the chargers' ~CHG line (read by CollarLed); Meshtastic itself only
        // knows "USB and a battery", because the firmware also uses that line to light the LED red.
        bool charging = collarLed ? collarLed->charging() : powerStatus->getIsCharging();
        // With no battery Meshtastic reports 101% (its code for "external power"), so give a percentage only
        // when there is a battery.
        char pct[16] = "";
        if (powerStatus->getHasBattery())
            snprintf(pct, sizeof(pct), ", %u%%", (unsigned)powerStatus->getBatteryChargePercent());
        snprintf(msg, sizeof(msg), "collar: %s%s%s", packs, pct,
                 charging ? ", charging" : (powerStatus->getHasUSB() ? ", on USB" : ""));
        reply(mp, msg);
        return isText ? ProcessMessage::CONTINUE : ProcessMessage::STOP;
    }

    Action a;
    int inten, dur;
    if (!parse(txt, a, inten, dur))
        return ProcessMessage::CONTINUE;

    if (a == Action::Stop) { // stop is always honoured, from anyone
        stop("remote stop");
        if (authorised(mp))
            commandSeen();
        reply(mp, "collar: stopped");
        return isText ? ProcessMessage::CONTINUE : ProcessMessage::STOP;
    }
    if (!authorised(mp)) {
        LOG_WARN("Collar: command from %08x refused (not authorised)", mp.from);
        return ProcessMessage::CONTINUE;
    }
    commandSeen();
    if (inten < 0)
        inten = 0;
    if (inten > COLLAR_MAX_INTENSITY)
        inten = COLLAR_MAX_INTENSITY;
    if (dur < COLLAR_MIN_DURATION_MS)
        dur = COLLAR_MIN_DURATION_MS;
    if (dur > COLLAR_MAX_DURATION_MS)
        dur = COLLAR_MAX_DURATION_MS;
    if (start(a, (uint8_t)inten, (uint16_t)dur))
        reply(mp, "collar: ok");
    else {
        char msg[64];
        snprintf(msg, sizeof(msg), "collar: refused (%s)", lastError);
        reply(mp, msg);
    }
    return isText ? ProcessMessage::CONTINUE : ProcessMessage::STOP;
}

void CollarModule::commandSeen()
{
    if (collarLed)
        collarLed->commandReceived(); // status LED: one quick cyan flash
}

void CollarModule::reply(const meshtastic_MeshPacket &req, const char *txt)
{
    meshtastic_MeshPacket *p = allocDataPacket();
    p->to = req.from;
    p->channel = req.channel;
    p->decoded.portnum = meshtastic_PortNum_TEXT_MESSAGE_APP;
    p->decoded.payload.size = strlen(txt);
    memcpy(p->decoded.payload.bytes, txt, p->decoded.payload.size);
    service->sendToMesh(p);
}

bool CollarModule::usbPresent() const
{
    return digitalRead(COLLAR_PIN_USB_PRESENT) == HIGH;
}

uint32_t CollarModule::senseMv() const
{
    return analogReadMilliVolts(COLLAR_PIN_SHOCK_SENSE) * 2; // 47k/47k divider -> primary rail voltage
}

bool CollarModule::start(Action a, uint8_t inten, uint16_t dur)
{
    if (state != State::Idle)
        stop("superseded");
    if (a == Action::Shock) {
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
    }
    action = a;
    intensity = inten;
    durationMs = dur;
    phaseStart = millis();
    if (a == Action::Shock && COLLAR_WARN_BEFORE_SHOCK) {
        pwmStart(PIN_BUZZER, CH_BUZZ, 2700, 10, 512);
        state = State::Warn;
    } else if (a == Action::Shock) {
        armOn();
        state = State::Arming;
    } else {
        if (a == Action::Vibrate)
            pwmStart(COLLAR_PIN_VIBE, CH_VIBE, 1000, 10, (uint32_t)inten * 1023 / 100);
        else
            pwmStart(PIN_BUZZER, CH_BUZZ, 2700, 10, 64 + (uint32_t)inten * 448 / 100);
        endAt = millis() + dur;
        esp_timer_start_once(deadline, (uint64_t)dur * 1000ULL + 20000ULL);
        state = State::Active;
    }
    setIntervalFromNow(5);
    return true;
}

void CollarModule::armOn()
{
    pwmStart(COLLAR_PIN_SHOCK_ARM, CH_ARM, 10000, 8, 128); // 10 kHz square wave feeds the charge pump
}

void CollarModule::armOff()
{
    pwmStop(COLLAR_PIN_SHOCK_ARM, CH_ARM);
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
    pwmStart(COLLAR_PIN_SHOCK_PULSE, CH_PULSE, hz, 14, duty);
}

void CollarModule::outputsOff()
{
    pwmStop(COLLAR_PIN_SHOCK_PULSE, CH_PULSE);
    armOff();
    pwmStop(COLLAR_PIN_VIBE, CH_VIBE);
    pwmStop(PIN_BUZZER, CH_BUZZ);
}

void CollarModule::deadlineCb(void *arg)
{
    // independent hard deadline: runs from the esp_timer task even if the module thread is late
    CollarModule *self = static_cast<CollarModule *>(arg);
    self->outputsOff();
}

void CollarModule::stop(const char *why)
{
    esp_timer_stop(deadline);
    outputsOff();
    if (state != State::Idle)
        LOG_INFO("Collar: stop (%s)", why);
    if (action == Action::Shock && state != State::Idle) {
        state = State::DisarmCheck;
        phaseStart = millis();
        setIntervalFromNow(500); // the arm-hold capacitor (C21/R32, 100 ms) needs up to about 200 ms to let go
    } else {
        state = State::Idle;
    }
}

int32_t CollarModule::runOnce()
{
    uint32_t now = millis();
    switch (state) {
    case State::Idle:
        return 1000;
    case State::Warn:
        if (now - phaseStart < 500)
            return 10;
        pwmStop(PIN_BUZZER, CH_BUZZ);
        if (usbPresent()) {
            stop("USB connected");
            return 10;
        }
        armOn();
        phaseStart = now;
        state = State::Arming;
        return 40;
    case State::Arming: {
        if (now - phaseStart < 40)
            return 10;
        uint32_t mv = senseMv();
        if (mv < 2800) { // switched rail should be close to VSYS (3.4-4.4 V)
            LOG_ERROR("Collar: arming failed, rail %u mV", mv);
            faultLatched = true;
            stop("arming fault");
            return 10;
        }
        pulsesOn(intensity);
        endAt = now + durationMs;
        esp_timer_start_once(deadline, (uint64_t)durationMs * 1000ULL + 20000ULL);
        state = State::Active;
        return 10;
    }
    case State::Active:
        if ((int32_t)(now - endAt) >= 0 || (action == Action::Shock && usbPresent())) {
            stop("done");
            return 10;
        }
        return 10;
    case State::DisarmCheck: {
        uint32_t mv = senseMv();
        if (mv > 1000) {
            LOG_ERROR("Collar: stage still armed after stop (%u mV) - fault latched", mv);
            faultLatched = true;
        }
        state = State::Idle;
        return 1000;
    }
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
// gate (on the hat in v0.11) has a 100k pull-up (R19), so the L76K stays unpowered. No gpio_hold is used, so nothing stays latched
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
}

#endif
