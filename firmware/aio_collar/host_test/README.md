# PC tests of the collar logic

`make` (or `make -C firmware/aio_collar/host_test` from the repository root) builds and runs both. CI runs them
on every push.

* `sim.cpp` runs `src/modules/CollarBattery.cpp` against a simple model of two battery channels
  (battery, BQ24074 charger, 10 uF capacitor, 440k divider). It is a check of the logic only. The charger
  model is an assumption taken from the datasheet, not a measurement.
* `led_test.cpp` runs `src/modules/CollarLedPattern.cpp`, the status LED scheme: every row of the table in the
  README (section 5), how the rows combine, and that the LED driver's wake-up times never skip a change.
