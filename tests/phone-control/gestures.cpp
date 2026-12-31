// Run with: c++ -std=c++17 -I tests/phone-control tests/phone-control/gestures.cpp -o /tmp/phone-gestures
#include <cstdlib>
#include <iostream>
#include <string>

#ifndef PHONE_SKETCH
#define PHONE_SKETCH "../../15_EMG_Phone_Control/15_EMG_Phone_Control.ino"
#endif
#include PHONE_SKETCH

KeyboardStub Keyboard;
uint32_t clockMs;
uint32_t boundary;
const char *scenario;

void reset(const char *name, int lastPressed = -300) {
  scenario = name;
  ch1 = Channel{THRESHOLD1, CH1_SHORT_KEY, CH1_LONG_KEY};
  ch2 = Channel{THRESHOLD2, CH2_SHORT_KEY, CH2_LONG_KEY};
  clockMs = boundary + lastPressed;
  sendKey(0xff);
  keyDown = false;
  Keyboard.events.clear();
}

void tick(int offset, bool left, bool right) {
  clockMs = boundary + offset;
  updateChannel(ch1, left ? THRESHOLD1 + 1 : 0, clockMs);
  updateChannel(ch2, right ? THRESHOLD2 + 1 : 0, clockMs);
  chooseAction(clockMs);
  loop();  // The frozen micros() stub skips ADC sampling and runs key release.
}

void expect(std::initializer_list<uint8_t> events) {
  if (Keyboard.events == std::vector<uint8_t>(events)) return;

  std::cerr << scenario << " at clock " << clockMs << ": expected";
  for (uint8_t event : events) std::cerr << ' ' << static_cast<int>(event);
  std::cerr << ", got";
  for (uint8_t event : Keyboard.events) std::cerr << ' ' << static_cast<int>(event);
  std::cerr << '\n';
  std::exit(1);
}

void chord() {
  reset("staggered chord with an already released arm");
  tick(-60, true, false);
  tick(-10, true, true);
  tick(0, false, true);
  expect({});
  tick(39, false, true);
  expect({});
  tick(40, false, true);
  expect({' '});
  tick(79, false, false);
  expect({' '});
  tick(80, false, false);
  tick(240, false, false);
  expect({' ', 0});
}

void pendingOrder() {
  reset("earlier pending single first", -100);
  tick(-70, true, false);
  tick(-20, false, false);
  tick(0, false, true);
  tick(50, false, false);
  tick(99, false, false);
  expect({});
  tick(100, false, false);
  expect({KEY_LEFT_ARROW});
  tick(139, false, false);
  expect({KEY_LEFT_ARROW});
  tick(140, false, false);
  tick(299, false, false);
  expect({KEY_LEFT_ARROW, 0});
  tick(300, false, false);
  tick(340, false, false);
  expect({KEY_LEFT_ARROW, 0, KEY_RIGHT_ARROW, 0});
}

void noise() {
  reset("short noise");
  tick(-1, true, true);
  tick(1, false, false);
  expect({});
}

void touching() {
  reset("touching intervals are separate singles");
  tick(-70, false, true);
  tick(-10, true, false);
  expect({KEY_RIGHT_ARROW});
  tick(30, true, false);
  tick(40, false, false);
  tick(190, false, false);
  expect({KEY_RIGHT_ARROW, 0, KEY_LEFT_ARROW});
}

void onset150() {
  reset("onset gap of 150 ms is accepted");
  tick(-130, true, false);
  tick(20, true, true);
  tick(70, true, true);
  expect({' '});
}

void onset151() {
  reset("onset gap of 151 ms is rejected");
  tick(-130, true, false);
  tick(21, true, true);
  tick(71, true, true);
  expect({});
  tick(72, false, false);
  expect({KEY_LEFT_ARROW});
  tick(112, false, false);
  tick(272, false, false);
  expect({KEY_LEFT_ARROW, 0, KEY_RIGHT_ARROW});
}

void longClench() {
  reset("held long key fires once", -700);
  tick(-450, true, false);
  tick(49, true, false);
  expect({});
  tick(50, true, false);
  tick(90, true, false);
  tick(250, false, false);
  expect({KEY_UP_ARROW, 0});
}

void release() {
  reset("release deadline");
  tick(-80, false, true);
  tick(-20, false, false);
  expect({KEY_RIGHT_ARROW});
  tick(19, false, false);
  expect({KEY_RIGHT_ARROW});
  tick(20, false, false);
  expect({KEY_RIGHT_ARROW, 0});
}

void idleAcrossWrap() {
  reset("expired cooldown stays expired one timer period later", 0);
  tick(200, false, false);
  tick(-60, true, false);
  tick(0, false, false);
  expect({KEY_LEFT_ARROW});
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;

  boundary = static_cast<uint32_t>(std::stoul(argv[1]));
  const std::string mode = argv[2];
  if (mode == "chord") chord();
  else if (mode == "order") pendingOrder();
  else if (mode == "noise") noise();
  else if (mode == "touch") touching();
  else if (mode == "onset150") onset150();
  else if (mode == "onset151") onset151();
  else if (mode == "long") longClench();
  else if (mode == "release") release();
  else if (mode == "idle-wrap" && boundary == 0) idleAcrossWrap();
  else return 2;

  std::cout << mode << " passed at boundary " << boundary << '\n';
}
