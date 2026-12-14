// Tome logging macros.
//
// FreeInk's libraries call LOG_ERR / LOG_INF / LOG_DBG but leave the definition
// to the firmware using them. Each takes a tag and a printf-style message:
//   LOG_INF("FrontlightMgr", "brightness=%u", level);
// prints:
//   [I][FrontlightMgr] brightness=12
//
// LOG_DBG only prints when the build defines TOME_LOG_DEBUG=1.

#pragma once

#include <Arduino.h>

#define TOME_LOG(level, tag, fmt, ...) \
  Serial.printf("[" level "][%s] " fmt "\n", tag, ##__VA_ARGS__)

#define LOG_ERR(tag, fmt, ...) TOME_LOG("E", tag, fmt, ##__VA_ARGS__)
#define LOG_INF(tag, fmt, ...) TOME_LOG("I", tag, fmt, ##__VA_ARGS__)

#if defined(TOME_LOG_DEBUG) && TOME_LOG_DEBUG
#define LOG_DBG(tag, fmt, ...) TOME_LOG("D", tag, fmt, ##__VA_ARGS__)
#else
#define LOG_DBG(tag, fmt, ...) ((void)0)
#endif
