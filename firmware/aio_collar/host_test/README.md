# PC test of the one-or-two-battery logic

`sim.cpp` runs `src/modules/CollarBattery.cpp` against a simple model of two battery channels
(battery, BQ24074 charger, 10 uF capacitor, 440k divider). It is a check of the logic only. The charger
model is an assumption taken from the datasheet, not a measurement.

```
g++ -std=c++17 -I mock -I ../variants/esp32s3/aio_collar -I ../src/modules sim.cpp ../src/modules/CollarBattery.cpp -o sim && ./sim
```
