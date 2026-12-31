// EMG Phone Control - Muscle BioAmp Shield + BioAmp EXG Pill
// https://github.com/upsidedownlabs/BioAmp-EXG-Pill
// https://github.com/upsidedownlabs/Muscle-BioAmp-Arduino-Firmware

// Upside Down Labs invests time and resources providing this open source code,
// please support Upside Down Labs and open-source hardware by purchasing
// products from Upside Down Labs!

// Copyright (c) 2026 Krishnanshu Mittal - krishnanshu@upsidedownlabs.tech
// Copyright (c) 2026 Upside Down Labs - contact@upsidedownlabs.tech

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

// At Upside Down Labs, we create open-source DIY neuroscience hardware and software.
// Our mission is to make neuroscience affordable and accessible for everyone.
// By supporting us with your purchase, you help spread innovation and open science.
// Thank you for being part of this journey with us!

#include <Keyboard.h>

// Comment out to stop serial printing
// #define DEBUG

// Samples per second
#define SAMPLE_RATE 500

// Make sure to set the same baud rate on your Serial Monitor/Plotter
#define BAUD_RATE 115200

// Change if your sensors are connected to different analog pins
#define INPUT_PIN1 A0  // Left forearm
#define INPUT_PIN2 A2  // Right forearm

// Envelope buffer size
// High value -> smooth but less responsive
// Low value -> not smooth but responsive
#define BUFFER_SIZE 64

// Envelope level that counts as a clench (tune using Serial Plotter)
#define THRESHOLD1 50
#define THRESHOLD2 50

// Timing in ms
#define LONG_MS 500        // clench longer than this = long clench
#define BOTH_MS 150        // both clenches starting within this = both together
#define MIN_MS 50          // ignore clenches shorter than this
#define REFRACTORY_MS 200  // cooldown after each key is sent
#define KEY_MS 40          // how long a key stays pressed

// Keys
#define CH1_SHORT_KEY KEY_LEFT_ARROW
#define CH2_SHORT_KEY KEY_RIGHT_ARROW
#define CH1_LONG_KEY KEY_UP_ARROW
#define CH2_LONG_KEY KEY_DOWN_ARROW
#define BOTH_KEY ' '

class Envelope {
  int circular_buffer[BUFFER_SIZE] = {0};
  int data_index = 0, sum = 0;

public:
  // Envelope detection algorithm
  int getEnvelope(int abs_emg) {
    sum -= circular_buffer[data_index];
    sum += abs_emg;
    circular_buffer[data_index] = abs_emg;
    data_index = (data_index + 1) % BUFFER_SIZE;
    return (sum / BUFFER_SIZE) * 2;
  }
};

class EMGFilter {
  float state[4][2] = {{0}};

public:
  // Band-Pass Butterworth IIR digital filter, generated using filter_gen.py.
  // Sampling rate: 500.0 Hz, frequency: [74.5, 149.5] Hz.
  // Filter is order 4, implemented as second-order sections (biquads).
  // Reference:
  // https://docs.scipy.org/doc/scipy/reference/generated/scipy.signal.butter.html
  // https://courses.ideate.cmu.edu/16-223/f2020/Arduino/FilterDemos/filter_gen.py
  float process(float input) {
    float output = input;
    {
      float &z1 = state[0][0], &z2 = state[0][1];  // filter section state
      float x = output - 0.05159732 * z1 - 0.36347401 * z2;
      output = 0.01856301 * x + 0.03712602 * z1 + 0.01856301 * z2;
      z2 = z1;
      z1 = x;
    }
    {
      float &z1 = state[1][0], &z2 = state[1][1];  // filter section state
      float x = output - -0.53945795 * z1 - 0.39764934 * z2;
      output = 1.00000000 * x + -2.00000000 * z1 + 1.00000000 * z2;
      z2 = z1;
      z1 = x;
    }
    {
      float &z1 = state[2][0], &z2 = state[2][1];  // filter section state
      float x = output - 0.47319594 * z1 - 0.70744137 * z2;
      output = 1.00000000 * x + 2.00000000 * z1 + 1.00000000 * z2;
      z2 = z1;
      z1 = x;
    }
    {
      float &z1 = state[3][0], &z2 = state[3][1];  // filter section state
      float x = output - -1.00211112 * z1 - 0.74520226 * z2;
      output = 1.00000000 * x + -2.00000000 * z1 + 1.00000000 * z2;
      z2 = z1;
      z1 = x;
    }
    return output;
  }
};

// Clench state of one channel
struct Channel {
  int threshold;
  uint8_t shortKey;
  uint8_t longKey;
  bool active = false;
  bool used = false;          // true once this clench has given its key (or ended)
  uint32_t start = 0;
  uint8_t pendingKey = 0;     // Key of a finished clench, waiting to be sent
  uint32_t pendingStart = 0, pendingEnd = 0;
};

EMGFilter filter1, filter2;
Envelope env1, env2;
Channel ch1 = { THRESHOLD1, CH1_SHORT_KEY, CH1_LONG_KEY };
Channel ch2 = { THRESHOLD2, CH2_SHORT_KEY, CH2_LONG_KEY };

uint32_t lastKeyTime = 0;
bool coolingDown = true;  // Keep the initial cooldown after boot.
bool keyDown = false;

void sendKey(uint8_t key) {
  if (keyDown) Keyboard.releaseAll();
  Keyboard.press(key);
  digitalWrite(LED_BUILTIN, HIGH);
  keyDown = true;
  lastKeyTime = millis();
  coolingDown = true;
}

// Track when each clench starts and ends. Runs on every sample, also during the cooldown.
// A finished clench does not send its key here; it waits in pendingKey for chooseAction().
void updateChannel(Channel &ch, int envelope, uint32_t now) {
  if (!ch.active && envelope > ch.threshold) {
    ch.active = true;
    ch.used = false;
    ch.start = now;
  } else if (ch.active && envelope <= ch.threshold) {
    ch.active = false;
    uint32_t held = now - ch.start;
    // A second clench on the same arm while one is still waiting is dropped
    if (!ch.used && ch.pendingKey == 0 && held >= MIN_MS) {
      ch.pendingKey = (held >= LONG_MS) ? ch.longKey : ch.shortKey;
      ch.pendingStart = ch.start;
      ch.pendingEnd = now;
    }
    ch.used = true;
  }
}

// Can this arm be half of a both-arms clench? Gives the start and end of that clench
// (end = now while it is still held).
bool chordReady(Channel &ch, uint32_t now, uint32_t &start, uint32_t &end) {
  if (ch.pendingKey) {
    start = ch.pendingStart;
    end = ch.pendingEnd;
    return true;
  }
  if (ch.active && !ch.used && now - ch.start >= MIN_MS) {
    start = ch.start;
    end = now;
    return true;
  }
  return false;
}

// Both arms together = clenches start within BOTH_MS and overlap in time
bool isChord(uint32_t s1, uint32_t e1, uint32_t s2, uint32_t e2, uint32_t now) {
  // Older timestamps have larger ages, even when the clock has wrapped.
  uint32_t startAge1 = now - s1;
  uint32_t startAge2 = now - s2;
  uint32_t onsetGap = startAge1 > startAge2 ? startAge1 - startAge2 : startAge2 - startAge1;
  return onsetGap <= BOTH_MS && startAge1 > now - e2 && startAge2 > now - e1;
}

void useForChord(Channel &ch) {
  if (ch.pendingKey) ch.pendingKey = 0;
  else ch.used = true;
}

// Could the other arm, still held but not yet MIN_MS long, turn this finished clench
// into a both-arms clench?
bool chordPossible(Channel &other, Channel &ch, uint32_t now) {
  return other.active && !other.used &&
         isChord(ch.pendingStart, ch.pendingEnd, other.start, now, now);
}

// Look at both arms, then send at most one key.
// Priority: both arms, then a long clench, then a short clench (earliest first).
// Nothing is sent while a key is held or during the cooldown, so a key is never cut short.
// Gestures that finish in that time wait and are sent afterwards.
void chooseAction(uint32_t now) {
  // Retire the cooldown once so a very old press cannot restart it at rollover.
  if (coolingDown && now - lastKeyTime >= REFRACTORY_MS) coolingDown = false;
  if (keyDown || coolingDown) return;

  uint32_t s1, e1, s2, e2;
  if (chordReady(ch1, now, s1, e1) && chordReady(ch2, now, s2, e2) &&
      isChord(s1, e1, s2, e2, now)) {
    useForChord(ch1);
    useForChord(ch2);
    sendKey(BOTH_KEY);
    return;
  }

  Channel *chs[2] = { &ch1, &ch2 };
  for (int i = 0; i < 2; i++) {
    Channel &c = *chs[i];
    if (c.active && !c.used && now - c.start >= LONG_MS) {
      c.used = true;
      sendKey(c.longKey);
      return;
    }
  }

  int first = (ch2.pendingKey && (!ch1.pendingKey || now - ch2.pendingStart > now - ch1.pendingStart)) ? 1 : 0;
  for (int k = 0; k < 2; k++) {
    int i = (first + k) % 2;
    Channel &c = *chs[i];
    if (c.pendingKey && !chordPossible(*chs[1 - i], c, now)) {
      uint8_t key = c.pendingKey;
      c.pendingKey = 0;
      sendKey(key);
      return;
    }
  }
}

void setup() {
#ifdef DEBUG
  // Initialize serial communication
  Serial.begin(BAUD_RATE);
#endif
  Keyboard.begin();
  pinMode(LED_BUILTIN, OUTPUT);
}

void loop() {
  // Calculate elapsed time
  static unsigned long past = 0;
  unsigned long present = micros();
  unsigned long interval = present - past;
  past = present;

  // Run timer
  static long timer = 0;
  timer -= interval;

  // Sample and get envelope
  if (timer < 0) {
    timer += 1000000 / SAMPLE_RATE;
    // RAW EMG
    int sensor_value1 = analogRead(INPUT_PIN1);
    int sensor_value2 = analogRead(INPUT_PIN2);

    // Filtered EMG
    int signal1 = filter1.process(sensor_value1);
    int signal2 = filter2.process(sensor_value2);

    // EMG envelope
    int envelope1 = env1.getEnvelope(abs(signal1));
    int envelope2 = env2.getEnvelope(abs(signal2));

#ifdef DEBUG
    Serial.print(envelope1);
    Serial.print(", ");
    Serial.println(envelope2);
#endif

    uint32_t now = millis();
    updateChannel(ch1, envelope1, now);
    updateChannel(ch2, envelope2, now);
    chooseAction(now);
  }

  // Release key after KEY_MS
  if (keyDown && static_cast<uint32_t>(millis() - lastKeyTime) >= KEY_MS) {
    Keyboard.releaseAll();
    digitalWrite(LED_BUILTIN, LOW);
    keyDown = false;
  }
}
