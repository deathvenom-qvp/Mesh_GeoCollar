#pragma once
#include <cstdint>
#include <initializer_list>
#define OUTPUT 1
#define INPUT 0
#define HIGH 1
#define LOW 0
#define ADC_11db 3
#define RADIOLIB_NC 255
void pinMode(uint8_t, uint8_t);
void digitalWrite(uint8_t, uint8_t);
int digitalRead(uint8_t);
uint32_t analogReadMilliVolts(uint8_t);
void analogSetPinAttenuation(uint8_t, int);
uint32_t millis();
bool ledcAttach(uint8_t pin, uint32_t freq, uint8_t bits);
bool ledcWrite(uint8_t pin, uint32_t duty);
bool ledcDetach(uint8_t pin);
void tone(uint8_t pin, unsigned int frequency, unsigned long duration = 0);
void noTone(uint8_t pin);
