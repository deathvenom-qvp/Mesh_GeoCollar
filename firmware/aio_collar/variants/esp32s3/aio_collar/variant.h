// AIO GPS pet collar - Meshtastic variant
// Board revision v0.12: RAKwireless RAK3112 (ESP32-S3 + SX1262 in one module, 16 MB flash, 8 MB PSRAM)
// on the BASE board with USB-C and two BQ24074 chargers (battery 2 is optional).
// The HAT board carries the Quectel L76K GNSS (moved there in v0.11), the shock stage, the vibration motor and
// the buzzer, reached through two single-row hat connectors on opposite long edges (J8 1x8 female and J9 1x9
// male on the base, J10 male and J11 female on the hat). The rows differ in length and each board has one male
// and one female row, so a hat turned around does not fit. Both boards are 30.0 x 50.0 mm.
// One RGBW status LED (XL-5050RGBW, common anode on 3V3) replaces the v0.10 CHG and STAT LEDs.
//
// RAK3112 module pin -> ESP32-S3 GPIO (see the schematic, sheet "2 MCU and radios"):
//   pin 24 IO0   BOOT button SW2 (J5 edge, opposite USB-C; Meshtastic user button, also the BOOT strap)
//   pin 17 EN    RESET button SW1 (battery-plug end, next to J7)
//   pin 19 IO42  status LED green  (LED_STAT, active LOW, 100R R15)
//   pin 41 IO21  status LED blue   (LED_B,    active LOW, 100R R21)
//   pin 33 IO13  status LED white  (LED_W,    active LOW, 100R R50)
//                status LED red: ~CHG of both chargers through R7 1k, so it lights by itself while charging.
//                IO12 is on the same line, so the firmware can light red too (see IO12 below)
//   pin 26 IO1   battery 1 divider (ADC1_CH0)            pin 27 IO2   battery 2 divider (ADC1_CH1)
//   pin 23 IO45  charger 1 pause (HIGH = BQ24074 ~CE high = charging paused; R42 100k pull-down keeps the
//                IO45 strap low at reset, so charging is on by default)
//   pin 25 IO46  charger 2 pause (same; R45 100k pull-down)
//   pin 31 IO11  USB present (VBUS divider, HIGH = external power)
//   pin 32 IO12  ~CHG of both chargers, wired together (LOW = charging; R8 100k pull-up). Also the red LED:
//                the firmware pulls it low (open drain) to light red when not on USB, and reads it otherwise
//   GPS (on the hat since v0.11, through the hat connector):
//   pin  6 IO44  GPS TXD -> ESP RX (J8.2)                pin  7 IO43  ESP TX -> GPS RXD (J8.1, 1k series R20 on the hat)
//   pin 34 IO14  GPS power P-FET gate on the hat (J8.3, LOW = GPS on)
//   Since v0.11: no GPS WAKEUP and no 1PPS line any more (IO21 and IO13 now drive the status LED)
//   pin 40 IO17  I2C SDA / pin 39 IO18 I2C SCL (screen header J5 and the hat connector)
//   pin 2/3      native USB D-/D+ (console on USB CDC)
//   Hat connector J8 (1x8 female on the base, USB-C edge; J10 on the hat): 1 GPS RXD (IO43), 2 GPS TXD (IO44),
//   3 GPS power enable (IO14), 4 3V3, 5 GND, 6 SDA, 7 SCL, 8 HAT_IO5 (IO9, spare, not connected on this hat).
//   Hat connector J9 (1x9 male on the base, J5 edge; J11 on the hat): 1 HAT_IO4, 2 HAT_IO1, 3 HAT_IO2,
//   4 HAT_IO3, 5 HAT_IO6, 6 GND, 7-8 VSYS, 9 USB present (IO11). The v0.12 correction hat uses the I/O lines:
//   pin 13 IO40  HAT_IO1 = buzzer                        pin 12 IO39  HAT_IO2 = vibration motor
//   pin 11 IO38  HAT_IO3 = shock ARM (charge pump, must toggle)
//   pin 18 IO41  HAT_IO4 = shock PULSE                   pin 30 IO10  HAT_IO6 = shock sense (ADC1_CH9)
//   pin 28 IO9   HAT_IO5 = spare (J8.8, ADC1_CH8; not connected on this hat)
//
// Inside the RAK3112 (RAK datasheet), not on module pins:
//   SX1262 NSS IO7, SCK IO5, MOSI IO6, MISO IO3, NRESET IO8, BUSY IO48, DIO1 IO47,
//   IO4 = RF switch power (module pin 29, left unconnected on the board), RF switch driven by DIO2.
//   IO33-37 are used by the octal PSRAM; module pins 4, 5, 8, 9, 10 are not connected.

#pragma once

// ---------------------------------------------------------------- user interface
#define BUTTON_PIN 0 // SW2 BOOT: hold ~5 s (beep, then let go) = deep sleep with radios off, press = wake.
                     // Held while power is applied (or while RESET is tapped) it selects the ROM bootloader.
// RGBW status LED (common anode): CollarLed drives it with the agreed colours and patterns
// (CollarLedPattern.h). LED_POWER is left undefined on purpose, so Meshtastic's own status LED code keeps off it.
#define COLLAR_PIN_LED_G 42 // green, active LOW
#define COLLAR_PIN_LED_B 21 // blue, active LOW
#define COLLAR_PIN_LED_W 13 // white, active LOW
#define COLLAR_PIN_CHG_N 12 // red, through the chargers' ~CHG line (open drain only, see below)
#define COLLAR_LED_ON LOW
#define COLLAR_LED_OFF HIGH
#define PIN_BUZZER 40 // HAT_IO1: magnetic buzzer through a low-side MOSFET on the hat, ~2.7 kHz resonance
// Meshtastic plays its start, shutdown and button beeps on PIN_BUZZER. Its message alerts would use it too, so
// GeoCollar keeps the External Notification module off: the buzzer and motor are for corrections.
#define COLLAR_PIN_VIBE 39 // HAT_IO2

// ---------------------------------------------------------------- I2C / display (debug only)
#define I2C_SDA 17
#define I2C_SCL 18
#define HAS_SCREEN 0 // production build has no display
// For a debug build with the SSD1306 plugged into J5, build with -D AIO_COLLAR_OLED (see platformio.ini)
#ifdef AIO_COLLAR_OLED
#undef HAS_SCREEN
#define HAS_SCREEN 1
#define USE_SSD1306
#endif

// ---------------------------------------------------------------- serial
// UART0's default pins carry the GPS on this board (console is on USB CDC).
#define UART_TX 43
#define UART_RX 44

// ---------------------------------------------------------------- LoRa: SX1262 inside the RAK3112
#define USE_SX1262
#define LORA_SCK 5
#define LORA_MOSI 6
#define LORA_MISO 3
#define LORA_CS 7
#define LORA_RESET 8
#define LORA_DIO1 47

#define SX126X_CS LORA_CS
#define SX126X_RESET LORA_RESET
#define SX126X_BUSY 48
#define SX126X_DIO1 LORA_DIO1
#define SX126X_POWER_EN 4        // powers the module's RF switch; Meshtastic drives it high at radio init
#define SX126X_DIO2_AS_RF_SWITCH // RF switch direction from SX1262 DIO2 (RAK)
#define SX126X_TXEN RADIOLIB_NC
#define SX126X_RXEN RADIOLIB_NC
// TCXO powered from DIO3. 1.8 V as on the other RAK SX1262 modules; compare with Meshtastic's stock
// rak3312 variant (same RAK3112 module) before the first build.
#define SX126X_DIO3_TCXO_VOLTAGE 1.8
#define SX126X_MAX_POWER 22

// ---------------------------------------------------------------- GNSS: Quectel L76K (on the hat)
#define HAS_GPS 1
#define GPS_RX_PIN 44 // ESP receives L76K TXD
#define GPS_TX_PIN 43 // ESP transmits to L76K RXD
#define GPS_BAUDRATE 9600
#define PIN_GPS_EN 14 // P-channel FET in the GPS VCC line on the hat (R19 100k pull-up = off)
#define GPS_EN_ACTIVE LOW
// Since v0.11: no PIN_GPS_STANDBY and no PIN_GPS_PPS (those GPIOs now drive the status LED)
#define GPS_THREAD_INTERVAL 50

// ---------------------------------------------------------------- power
// No BATTERY_PIN, on purpose. Meshtastic 2.8 reads a battery pin through its own ESP-IDF ADC handle, and an ADC
// unit can only have one handle, so the readings of battery 2 (IO2) and the shock-stage sense (IO10), which are on
// the same ADC1, would then fail. CollarBattery reads both batteries instead, and firmware/build.sh adds a hook to
// Meshtastic's Power.cpp (aio_collar/add_power_hook.py) that hands Meshtastic its one voltage for one or two
// batteries. Meshtastic's percentage, low-battery shutdown and battery telemetry then work from that as usual.
#define EXT_PWR_DETECT 11 // HIGH when USB 5 V is present (VBUS divider)
// IO12 (~CHG of both chargers) is not given to Meshtastic as EXT_CHRG_DETECT: the firmware pulls that line low to
// light the LED red, and Meshtastic would read that as charging, and so as USB power. Meshtastic therefore counts
// "USB and a battery" as charging; the LED reads the real charge state from IO12.

// two batteries (CollarBattery)
#define COLLAR_PIN_BAT1_ADC 1           // VBAT1 / 2 (ADC1 channel 0)
#define COLLAR_PIN_BAT2_ADC 2           // VBAT2 / 2 (ADC1 channel 1)
#define COLLAR_PIN_CHG1_DIS 45          // HIGH pauses charger 1
#define COLLAR_PIN_CHG2_DIS 46          // HIGH pauses charger 2

// ---------------------------------------------------------------- shock stage on the hat (CollarModule)
#define COLLAR_PIN_SHOCK_ARM 38   // HAT_IO3: 10 kHz square wave keeps the gate-drive charge pump alive
#define COLLAR_PIN_SHOCK_PULSE 41 // HAT_IO4: each rising edge fires one hardware-limited (~28 us) primary pulse
#define COLLAR_PIN_SHOCK_SENSE 10 // HAT_IO6: switched primary rail (HV_SW) through a 47k/47k divider (ADC1_CH9)
#define COLLAR_PIN_USB_PRESENT EXT_PWR_DETECT
#define COLLAR_PIN_HAT_IO5 9 // spare on J8 pin 8 (ADC1_CH8); not used by this firmware or this hat
