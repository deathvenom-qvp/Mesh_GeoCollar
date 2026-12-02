# PC tests of the collar logic

`make` (or `make -C firmware/aio_collar/host_test` from the repository root) builds and runs all three. CI runs them
on every pull request and every push to main.

* `sim.cpp` runs `src/modules/CollarBattery.cpp` against a simple model of two battery channels
  (battery, BQ24074 charger, 22 uF capacitor, 400k divider: the v0.9 values). v0.13 has 10 uF 0402 there; the
  checks also pass with the model's capacitor set anywhere from 2 to 10 uF (what DC bias leaves of either). It is a check of the logic only. The charger
  model is an assumption taken from the datasheet, not a measurement.
* `led_test.cpp` runs `src/modules/CollarLedPattern.cpp`, the status LED scheme: every row of the table in the
  README (section 5), how the rows combine, and that the LED driver's wake-up times never skip a change.
* `collar_test.cpp` runs `src/modules/CollarModule.cpp`, the buzzer, motor and shock stage, against simulated
  pins and a simulated stage (the arm-hold capacitor keeps the rail up for 200 ms): the warning tone before a
  shock, no pulses until the rail is proven up, the refusals (level 0, USB, a latched fault, the shock time
  budget), a vibration at 100 when an accepted shock cannot go on (no arming, USB during the tone, a late
  thread), the check 500 ms after a shock that the stage let go, the esp_timer deadline if the thread hangs, and
  that the buzzer is left to Arduino's tone task.
  The real stage's timings and voltages are assumptions until measured on the bench.
