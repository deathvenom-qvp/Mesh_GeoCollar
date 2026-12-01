#!/usr/bin/env python3
"""Adds the AIO collar's battery hook to Meshtastic's src/Power.cpp. firmware/build.sh runs this for the
aio-collar builds, after it has put Power.cpp back to Meshtastic's own version.

Why: Meshtastic 2.8 reads an ESP32 battery pin through its own ESP-IDF ADC handle, and each ADC unit can have only
one handle. On the AIO collar, battery 1 (IO1), battery 2 (IO2) and the shock-stage sense input (IO10) are all on
ADC1, so if Meshtastic read battery 1 itself, every other reading on ADC1 would fail. The AIO variant therefore
gives Meshtastic no BATTERY_PIN. CollarBattery reads the ADC, and this hook hands its one voltage for one or two
batteries to Meshtastic's battery code, which works out the percentage, the low-battery shutdown and the battery
telemetry from it as usual. Without the hook the collar still runs, but Meshtastic sees no battery.

Usage: add_power_hook.py <Meshtastic checkout>
"""

import pathlib
import re
import sys

MARK = "AIO collar battery hook"
HOOK = f"""
#if defined(AIO_COLLAR) // {MARK}, added by firmware/build.sh (firmware/aio_collar/add_power_hook.py)
        extern uint16_t collarBatteryMv();
        return collarBatteryMv(); // one or two batteries as one value, read by CollarBattery
#endif
"""


def main():
    path = pathlib.Path(sys.argv[1]) / "src" / "Power.cpp"
    src = path.read_text(encoding="utf-8")
    if MARK in src:
        print("AIO collar: the battery hook is already in src/Power.cpp")
        return
    start = src.find("class AnalogBatteryLevel")
    match = re.compile(r"virtual uint16_t getBattVoltage\(\) override\s*\{").search(src, start) if start >= 0 else None
    if not match:
        sys.exit("add_power_hook.py: AnalogBatteryLevel::getBattVoltage() is not in src/Power.cpp any more. "
                 "Meshtastic has changed: update the hook.")
    path.write_text(src[: match.end()] + HOOK + src[match.end():], encoding="utf-8")
    print("AIO collar: battery hook added to src/Power.cpp")


if __name__ == "__main__":
    main()
