#pragma once
#include <cstdint>
#define OUTPUT 1
#define INPUT 0
#define HIGH 1
#define LOW 0
#define ADC_11db 3
#define RADIOLIB_NC 255
#define ADC1_GPIO1_CHANNEL 0
void pinMode(uint8_t, uint8_t);
void digitalWrite(uint8_t, uint8_t);
int digitalRead(uint8_t);
uint32_t analogReadMilliVolts(uint8_t);
void analogSetPinAttenuation(uint8_t, int);
uint32_t millis();
