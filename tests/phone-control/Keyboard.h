#pragma once

#include <cstdint>
#include <vector>

constexpr uint8_t KEY_LEFT_ARROW = 0xd8;
constexpr uint8_t KEY_RIGHT_ARROW = 0xd7;
constexpr uint8_t KEY_UP_ARROW = 0xda;
constexpr uint8_t KEY_DOWN_ARROW = 0xd9;
constexpr int LED_BUILTIN = 13;
constexpr int HIGH = 1, LOW = 0, OUTPUT = 1;
constexpr int A0 = 0, A2 = 2;

extern uint32_t clockMs;
inline uint32_t millis() { return clockMs; }
inline uint32_t micros() { return 0; }
inline void digitalWrite(int, int) {}
inline void pinMode(int, int) {}
inline int analogRead(int) { return 0; }

struct KeyboardStub {
  // Zero represents releaseAll. The sketch never presses key zero.
  std::vector<uint8_t> events;
  void begin() {}
  void press(uint8_t key) { events.push_back(key); }
  void releaseAll() { events.push_back(0); }
};

extern KeyboardStub Keyboard;
