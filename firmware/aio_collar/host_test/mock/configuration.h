#pragma once
// host-test stand-in for the Meshtastic headers
#include <cstdint>
#include <cstdio>
#include <cstddef>
#define AIO_COLLAR 1
#include "variant.h"
#define LOG_INFO(...) do { printf("    [info] "); printf(__VA_ARGS__); printf("\n"); } while (0)
#define LOG_WARN(...) do { printf("    [warn] "); printf(__VA_ARGS__); printf("\n"); } while (0)
#define LOG_ERROR(...) do { printf("    [error] "); printf(__VA_ARGS__); printf("\n"); } while (0)
#define MESHTASTIC_EXCLUDE_INPUTBROKER 1
