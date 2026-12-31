// EMG Gameboy - Muscle BioAmp Shield + BioAmp EXG Pill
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

#include <Adafruit_NeoPixel.h>

// Comment out to stop streaming envelopes for the Serial Plotter
// (game messages are printed instead)
#define DEBUG

// ================= EMG config =================
// Samples per second
#define SAMPLE_RATE   500

// Make sure to set the same baud rate on your Serial Monitor/Plotter
#define BAUD_RATE     115200

// Plotter output: send every 5th sample (100 rows/s), and skip a row instead of
// waiting when the USB buffer is full, so a slow Serial Plotter never stalls a game
#define PLOT_EVERY    5
#define PLOT_ROW_MAX  48       // Longest row in bytes

// Change if not using A0 / A2 analog pins
#define P1_PIN        A0
#define P2_PIN        A2

// Envelope buffer size
// High value -> smooth but less responsive
// Low value -> not smooth but responsive
#define BUFFER_SIZE   64

// EMG Threshold value, different for each user
// Check by plotting EMG envelope data on Serial plotter
#define P1_THRESHOLD  35
#define P2_THRESHOLD  47

#define RELEASE_RATIO 0.7      // Envelope must fall below threshold * this to count as relaxed

// ================= Button config =================
#define BUTTON_PIN        4
// 0 = shield-style button (pin pulled LOW by on-board resistor, goes HIGH when pressed), uses INPUT
// 1 = button wired from pin to GND with no external resistor, uses INPUT_PULLUP
// BUTTON_ACTIVE_LOW selects the press direction; the idle level is not inferred at boot.
#define BUTTON_ACTIVE_LOW 0
#define DEBOUNCE_MS       100
#define BUTTON_IGNORE_MS  500  // Ignore the button for this long after boot

// ================= Matrix config =================
#define MATRIX_PIN  6
constexpr int MATRIX_W = 8;  // Required by the sprites and game rules.
constexpr int MATRIX_H = 8;
constexpr int NUM_PIXELS = MATRIX_W * MATRIX_H;
#define BRIGHTNESS  20         // Reported bench setting; shield matrix power is unqualified (see README)
#define SERPENTINE  0          // 1 if odd rows run right-to-left (zigzag wiring)
#define FLIP_X      0          // 1 if left/right appears mirrored
#define FLIP_Y      0          // 1 if top/bottom appears mirrored
#define FRAME_MS    30         // Matrix refresh interval

// ================= Start / UI config =================
// All screens are static frames. Only colour and brightness animate.
#define START_HOLD_MS      100  // Both players must be above threshold together this long
#define COUNTDOWN_STEP_MS  700
#define FADE_MS            250  // Fade in time for icons
#define WIN_FLASH_MS       1600
#define WIN_TROPHY_MS      2600

// ================= Pong config =================
#define PADDLE_W         3
#define PADDLE_STEP_MS   120   // Paddle speed: one pixel per this many ms
#define BALL_START_MS    300   // Ball step interval at each serve
#define BALL_MIN_MS      60    // Fastest allowed (keeps it playable on 8x8)
#define PONG_SPEEDUP_EVERY_MS 5000  // Speed up every 5 s of play
#define PONG_SPEEDUP_PCT      30    // Speed +30% each time (interval / 1.3)
#define SERVE_DELAY_MS   1200
#define MISS_BLINK_MS    900
#define SCORE_SHOW_MS    1200
#define PONG_WIN_SCORE   5     // Max 8

// ================= Tug of war config =================
#define TUG_UNITS_PER_PX 4     // Net pulls needed to move the marker one column
#define TUG_WIN_UNITS    12    // Net pulls from centre to reach an edge (3 columns * 4)
#define TUG_FLASH_MS     120

// ================= Quick draw config =================
#define QD_MIN_WAIT_MS   1500  // Random red wait before green
#define QD_MAX_WAIT_MS   4500
#define QD_GO_TIMEOUT_MS 3000  // Nobody flexed on green -> no point
#define QD_RESULT_MS     1600
#define QD_WIN_SCORE     3     // Rounds needed to win (max 8)

// ================= Territory config =================
#define TERR_STEP_MS     400   // Heads move one cell per this many ms
#define TERR_TIME_MS     60000 // Match length; more land wins when time is up
#define TERR_WIN_CELLS   40    // Own this many of the 64 cells to win instantly
#define TERR_FLASH_MS    600   // Head blinks white after a respawn

// ================= Types (keep above all functions) =================
struct EMGChannel {
  float z[4][2];          // Biquad section states
  int buf[BUFFER_SIZE];   // Envelope circular buffer
  int idx;
  long sum;
  int envelope;
  int threshold;
  bool latched;           // Used for flex/relax edge detection
};

enum AppState  { ST_INTRO, ST_WAIT_START, ST_COUNTDOWN, ST_PLAYING, ST_GAME_OVER };
enum GameId    { GAME_PONG = 0, GAME_TUG, GAME_QUICKDRAW, GAME_TERRITORY, NUM_GAMES };
enum PongPhase { PONG_RALLY, PONG_MISS, PONG_SCORE };
enum QdPhase   { QD_ARMING, QD_WAITING, QD_GO, QD_RESULT };

// ================= Globals =================
Adafruit_NeoPixel strip(NUM_PIXELS, MATRIX_PIN, NEO_GRB + NEO_KHZ800);

const uint32_t COLOR_P1   = Adafruit_NeoPixel::Color(0, 80, 255);    // Blue
const uint32_t COLOR_P2   = Adafruit_NeoPixel::Color(255, 40, 0);    // Orange
const uint32_t COLOR_BALL = Adafruit_NeoPixel::Color(255, 255, 255);
const uint32_t COLOR_MISS = Adafruit_NeoPixel::Color(255, 0, 0);

const char *GAME_NAMES[NUM_GAMES] = { "PONG", "TUG OF WAR", "QUICK DRAW", "TERRITORY" };

EMGChannel ch1, ch2;
unsigned long lastMicros = 0;
long sampleTimer = 0;

AppState state = ST_INTRO;
int currentGame = GAME_PONG;
unsigned long stateStart = 0;
unsigned long lastFrameMs = 0;
bool startArmed = false;
bool bothActive = false;
unsigned long bothSince = 0;
int winner = 0;

int btnStable, btnLastRaw;
int btnIdleLevel;              // Released level, set by BUTTON_ACTIVE_LOW
unsigned long btnChangeMs = 0;

// Pong state
int p1X, p2X;
int ballX, ballY, ballDX, ballDY;
int score1, score2;
int pointWinner;
PongPhase pongPhase;
unsigned long ballInterval, lastPaddleMs, lastBallMs, serveAt, pongPhaseStart, lastSpeedupMs;

// Tug state
int tugPos;
unsigned long tugFlash1, tugFlash2;

// Quick draw state
QdPhase qdPhase;
int qdScore1, qdScore2, qdRoundWinner;
bool qdFoul;
unsigned long qdPhaseStart, qdGoAt;

// Territory state (player index 0 = P1, 1 = P2; cell values 0 = none, 1 = P1, 2 = P2)
int8_t terrOwner[MATRIX_H][MATRIX_W];   // Captured land
int8_t terrTrail[MATRIX_H][MATRIX_W];   // Trail drawn outside own land
int terrX[2], terrY[2], terrDir[2];     // Head position and direction
bool terrTurn[2];                       // Pending left turn (one per step)
bool terrAlive[2];                      // False while waiting to respawn
unsigned long terrStartMs, terrLastStepMs, terrFlash[2];

// Directions in anti-clockwise order: up, left, down, right. Left turn = +1.
const int8_t DIR_DX[4] = { 0, -1, 0, 1 };
const int8_t DIR_DY[4] = { -1, 0, 1, 0 };

// 8x8 icons
// c = accent colour (passed in), w = white, r = red, g = green
const char *ICON_CONTROLLER[8] = {   // Body, white d-pad, red + green buttons, two grips
  "........",
  ".cccccc.",
  "ccwccrcc",
  "cwwwccgc",
  "ccwccccc",
  "cccccccc",
  "cc....cc",
  "........"
};

const char *ICON_TROPHY[8] = {
  ".cccccc.",
  "cccccccc",
  "c.cccc.c",
  ".cccccc.",
  "..cccc..",
  "...cc...",
  "...cc...",
  ".cccccc."
};


// =====================================================
// EMG processing
// =====================================================

// One biquad section (Direct Form II), same math as the original filter sections
float biquad(float in, float *z, float a1, float a2, float b0, float b1, float b2) {
  float x = in - a1 * z[0] - a2 * z[1];
  float out = b0 * x + b1 * z[0] + b2 * z[1];
  z[1] = z[0];
  z[0] = x;
  return out;
}

// Band-Pass Butterworth IIR digital filter, generated using filter_gen.py.
// Sampling rate: 500.0 Hz, frequency: [74.5, 149.5] Hz.
// Filter is order 4, implemented as second-order sections (biquads).
// Reference:
// https://docs.scipy.org/doc/scipy/reference/generated/scipy.signal.butter.html
// https://courses.ideate.cmu.edu/16-223/f2020/Arduino/FilterDemos/filter_gen.py
// (Filter state is kept per channel so both players use independent filters.)
float EMGFilter(EMGChannel &c, float input) {
  float o = biquad(input, c.z[0],  0.05159732, 0.36347401, 0.01856301, 0.03712602, 0.01856301);
  o = biquad(o, c.z[1], -0.53945795, 0.39764934, 1.0, -2.0, 1.0);
  o = biquad(o, c.z[2],  0.47319594, 0.70744137, 1.0,  2.0, 1.0);
  o = biquad(o, c.z[3], -1.00211112, 0.74520226, 1.0, -2.0, 1.0);
  return o;
}

// envelope detection algorithm
int getEnvelope(EMGChannel &c, int absEmg) {
  c.sum -= c.buf[c.idx];
  c.sum += absEmg;
  c.buf[c.idx] = absEmg;
  c.idx = (c.idx + 1) % BUFFER_SIZE;
  return (c.sum / BUFFER_SIZE) * 2;
}

// Returns true when a sample was taken
bool sampleEMG() {
  // Calculate elapsed time
  unsigned long now = micros();
  unsigned long interval = now - lastMicros;
  lastMicros = now;

  // Run timer
  sampleTimer -= interval;

  // Sample and get envelope
  if (sampleTimer >= 0) return false;
  sampleTimer += 1000000 / SAMPLE_RATE;
  // More than one period late: take this sample and restart the schedule from here,
  // instead of running a burst of catch-up samples through the fixed-rate filter
  if (sampleTimer < 0) sampleTimer = 1000000 / SAMPLE_RATE;

  // Raw EMG Values -> Filtered EMG
  int s1 = (int)EMGFilter(ch1, analogRead(P1_PIN));
  int s2 = (int)EMGFilter(ch2, analogRead(P2_PIN));

  // EMG envelope
  ch1.envelope = getEnvelope(ch1, abs(s1));
  ch2.envelope = getEnvelope(ch2, abs(s2));

#ifdef DEBUG
  static uint8_t plotCount = 0;
  if (++plotCount >= PLOT_EVERY) {
    plotCount = 0;
    if (Serial.availableForWrite() >= PLOT_ROW_MAX) {
      Serial.print("P1:");  Serial.print(ch1.envelope);
      Serial.print(",P2:"); Serial.print(ch2.envelope);
      Serial.print(",T1:"); Serial.print(ch1.threshold);
      Serial.print(",T2:"); Serial.println(ch2.threshold);
    }
  }
#endif
  return true;
}

void resetSampleTimer() {
  lastMicros = micros();
  sampleTimer = 0;
}

bool isActive(EMGChannel &c) {
  return c.envelope > c.threshold;
}

// True once per flex: fires on rising edge, re-arms after relaxing below threshold * RELEASE_RATIO
bool detectPull(EMGChannel &c) {
  if (!c.latched && c.envelope > c.threshold) {
    c.latched = true;
    return true;
  }
  if (c.latched && c.envelope < c.threshold * RELEASE_RATIO) c.latched = false;
  return false;
}

// =====================================================
// Button (100 ms debounce, returns true once per press)
// =====================================================

// Arm SW1 after its first debounced release.
void initButton() {
  pinMode(BUTTON_PIN, BUTTON_ACTIVE_LOW ? INPUT_PULLUP : INPUT);
  btnIdleLevel = BUTTON_ACTIVE_LOW ? HIGH : LOW;
  btnStable = BUTTON_ACTIVE_LOW ? LOW : HIGH;
  btnLastRaw = digitalRead(BUTTON_PIN);
  btnChangeMs = millis();
}

bool buttonPressed(unsigned long now) {
  if (now < BUTTON_IGNORE_MS) return false;
  int pressedLevel = (btnIdleLevel == HIGH) ? LOW : HIGH;
  int raw = digitalRead(BUTTON_PIN);
  if (raw != btnLastRaw) {
    btnLastRaw = raw;
    btnChangeMs = now;
  }
  if (now - btnChangeMs >= DEBOUNCE_MS && raw != btnStable) {
    btnStable = raw;
    if (btnStable == pressedLevel) return true;
  }
  return false;
}

// =====================================================
// Matrix + drawing helpers
// =====================================================

uint16_t xy(int x, int y) {
  if (FLIP_X) x = MATRIX_W - 1 - x;
  if (FLIP_Y) y = MATRIX_H - 1 - y;
  if (SERPENTINE && (y & 1)) return y * MATRIX_W + (MATRIX_W - 1 - x);
  return y * MATRIX_W + x;
}

void setPixel(int x, int y, uint32_t color) {
  if (x < 0 || x >= MATRIX_W || y < 0 || y >= MATRIX_H) return;
  strip.setPixelColor(xy(x, y), color);
}

void fillAll(uint32_t color) {
  for (int i = 0; i < NUM_PIXELS; i++) strip.setPixelColor(i, color);
}

uint32_t scaleColor(uint32_t c, uint8_t s) {
  uint8_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
  return strip.Color(r * s / 255, g * s / 255, b * s / 255);
}

// Brightness envelope for a frame of length dur: fade in, hold, fade out
uint8_t fadeLevel(unsigned long t, unsigned long dur, unsigned long fadeMs) {
  if (t >= dur) return 0;
  if (t < fadeMs) return t * 255 / fadeMs;
  if (t > dur - fadeMs) return (dur - t) * 255 / fadeMs;
  return 255;
}

// Fade in only, then stay at full
uint8_t fadeIn(unsigned long t) {
  return (t < FADE_MS) ? t * 255 / FADE_MS : 255;
}

// Smooth breathing between minLevel and 255 (starts at 255)
uint8_t pulse(unsigned long t, unsigned long periodMs, uint8_t minLevel) {
  float k = 0.5 + 0.5 * cos(2.0 * PI * (t % periodMs) / periodMs);
  return minLevel + (uint8_t)((255 - minLevel) * k);
}

// Draw an 8x8 icon in place. accent = colour for 'c', level = overall brightness 0..255
void drawIcon(const char **icon, uint32_t accent, uint8_t level) {
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      uint32_t c = 0;
      switch (icon[y][x]) {
        case 'c': c = accent; break;
        case 'w': c = strip.Color(255, 255, 255); break;
        case 'r': c = strip.Color(255, 0, 0); break;
        case 'g': c = strip.Color(0, 255, 0); break;
      }
      if (c) setPixel(x, y, scaleColor(c, level));
    }
  }
}

// =====================================================
// Game 1: PONG
// =====================================================

void movePaddle(int &px, EMGChannel &c) {
  if (isActive(c)) px++;   // Flex -> right
  else px--;               // Default -> left
  px = constrain(px, 0, MATRIX_W - PADDLE_W);
}

void pongServe(int towardPlayer, unsigned long now) {
  ballX = random(2, MATRIX_W - 2);
  if (towardPlayer == 1) { ballY = MATRIX_H / 2;     ballDY = -1; }
  else                   { ballY = MATRIX_H / 2 - 1; ballDY =  1; }
  ballDX = random(2) ? 1 : -1;
  ballInterval = BALL_START_MS;   // Speed resets on every serve (after each point)
  serveAt = now + SERVE_DELAY_MS;
  lastBallMs = now;
  lastSpeedupMs = serveAt;        // 5 s timer starts when the ball starts moving
}

void pongStart(unsigned long now) {
  score1 = score2 = 0;
  p1X = p2X = (MATRIX_W - PADDLE_W) / 2;
  pongPhase = PONG_RALLY;
  lastPaddleMs = now;
  pongServe(random(1, 3), now);
}

void bounceOffPaddle(int paddleX, int hitX) {
  ballDY = -ballDY;
  int hit = hitX - paddleX;
  if (hit == 0) ballDX = -1;
  else if (hit == PADDLE_W - 1) ballDX = 1;
}

// Returns 0 = rally continues, 1 = P1 scored, 2 = P2 scored
int stepBall() {
  int nx = ballX + ballDX;
  if (nx < 0 || nx >= MATRIX_W) {
    ballDX = -ballDX;
    nx = ballX + ballDX;
  }
  int ny = ballY + ballDY;

  if (ny == 0) {
    if (nx >= p1X && nx < p1X + PADDLE_W) {
      bounceOffPaddle(p1X, nx);
      ny = ballY + ballDY;
    } else {
      ballX = nx; ballY = ny;
      return 2;
    }
  } else if (ny == MATRIX_H - 1) {
    if (nx >= p2X && nx < p2X + PADDLE_W) {
      bounceOffPaddle(p2X, nx);
      ny = ballY + ballDY;
    } else {
      ballX = nx; ballY = ny;
      return 1;
    }
  }

  ballX = nx;
  ballY = ny;
  return 0;
}

// Returns 0 while playing, 1 or 2 when that player wins the match
int pongUpdate(unsigned long now) {
  if (pongPhase == PONG_RALLY) {
    if (now - lastPaddleMs >= PADDLE_STEP_MS) {
      lastPaddleMs = now;
      movePaddle(p1X, ch1);
      movePaddle(p2X, ch2);
    }
    // Speed up by PONG_SPEEDUP_PCT every PONG_SPEEDUP_EVERY_MS while the ball is in play
    if ((long)(now - serveAt) >= 0 && now - lastSpeedupMs >= PONG_SPEEDUP_EVERY_MS) {
      lastSpeedupMs += PONG_SPEEDUP_EVERY_MS;
      ballInterval = ballInterval * 100 / (100 + PONG_SPEEDUP_PCT);
      if (ballInterval < BALL_MIN_MS) ballInterval = BALL_MIN_MS;
    }
    if ((long)(now - serveAt) >= 0 && now - lastBallMs >= ballInterval) {
      lastBallMs = now;
      int r = stepBall();
      if (r) {
        pointWinner = r;
        pongPhase = PONG_MISS;
        pongPhaseStart = now;
      }
    }
  } else if (pongPhase == PONG_MISS) {
    if (now - pongPhaseStart >= MISS_BLINK_MS) {
      if (pointWinner == 1) score1++;
      else score2++;
      if (score1 >= PONG_WIN_SCORE || score2 >= PONG_WIN_SCORE) return pointWinner;
      pongPhase = PONG_SCORE;
      pongPhaseStart = now;
    }
  } else {  // PONG_SCORE
    if (now - pongPhaseStart >= SCORE_SHOW_MS) {
      p1X = p2X = (MATRIX_W - PADDLE_W) / 2;
      pongPhase = PONG_RALLY;
      lastPaddleMs = now;
      pongServe(pointWinner == 1 ? 2 : 1, now);  // Loser receives
    }
  }
  return 0;
}

void pongDraw(unsigned long now) {
  if (pongPhase == PONG_SCORE) {
    for (int i = 0; i < score1; i++) setPixel(i, 2, COLOR_P1);
    for (int i = 0; i < score2; i++) setPixel(i, MATRIX_H - 3, COLOR_P2);
    return;
  }
  for (int i = 0; i < PADDLE_W; i++) {
    setPixel(p1X + i, 0, COLOR_P1);
    setPixel(p2X + i, MATRIX_H - 1, COLOR_P2);
  }
  if (pongPhase == PONG_MISS) {
    if (((now - pongPhaseStart) / 150) % 2 == 0) setPixel(ballX, ballY, COLOR_MISS);
  } else {
    setPixel(ballX, ballY, COLOR_BALL);
  }
}

// =====================================================
// Game 2: TUG OF WAR
// =====================================================

void tugStart(unsigned long now) {
  tugPos = 0;
  ch1.latched = true;   // Must relax once before the first pull counts
  ch2.latched = true;
  tugFlash1 = tugFlash2 = now;
}

// Returns 0 while playing, 1 or 2 when that player wins
int tugUpdate(unsigned long now) {
  if (detectPull(ch1)) { tugPos--; tugFlash1 = now + TUG_FLASH_MS; }
  if (detectPull(ch2)) { tugPos++; tugFlash2 = now + TUG_FLASH_MS; }
  if (tugPos <= -TUG_WIN_UNITS) return 1;
  if (tugPos >=  TUG_WIN_UNITS) return 2;
  return 0;
}

// Simple view: blue rope (P1) | white marker | orange rope (P2)
// A player's rope side lights up bright while they flex or right after a pull.
void tugDraw(unsigned long now) {
  int mx = (MATRIX_W / 2 - 1) + tugPos / TUG_UNITS_PER_PX;   // Marker left column (3 at start)
  mx = constrain(mx, 0, MATRIX_W - 2);

  bool b1 = isActive(ch1) || (long)(tugFlash1 - now) > 0;
  bool b2 = isActive(ch2) || (long)(tugFlash2 - now) > 0;
  uint32_t rope1 = scaleColor(COLOR_P1, b1 ? 255 : 110);
  uint32_t rope2 = scaleColor(COLOR_P2, b2 ? 255 : 110);

  // Rope on rows 3-4
  for (int x = 0; x < mx; x++)            { setPixel(x, 3, rope1); setPixel(x, 4, rope1); }
  for (int x = mx + 2; x < MATRIX_W; x++) { setPixel(x, 3, rope2); setPixel(x, 4, rope2); }

  // Marker: 2 columns wide, rows 1-6, white
  for (int x = mx; x <= mx + 1; x++)
    for (int y = 1; y <= MATRIX_H - 2; y++) setPixel(x, y, COLOR_BALL);
}

// =====================================================
// Game 3: QUICK DRAW
// =====================================================

bool isRelaxed(EMGChannel &c) {
  return c.envelope < c.threshold * RELEASE_RATIO;
}

void qdNewRound(unsigned long now) {
  qdPhase = QD_ARMING;
  qdPhaseStart = now;
}

void qdStart(unsigned long now) {
  qdScore1 = qdScore2 = 0;
  qdNewRound(now);
}

void qdEndRound(int roundWinner, bool foul, unsigned long now) {
  qdRoundWinner = roundWinner;
  qdFoul = foul;
  if (roundWinner == 1) qdScore1++;
  else if (roundWinner == 2) qdScore2++;
  qdPhase = QD_RESULT;
  qdPhaseStart = now;
}

// Returns 0 while playing, 1 or 2 when that player wins the match
int qdUpdate(unsigned long now) {
  bool a1 = isActive(ch1), a2 = isActive(ch2);

  switch (qdPhase) {
    case QD_ARMING:   // Dim red: wait until both players are relaxed
      if (isRelaxed(ch1) && isRelaxed(ch2)) {
        qdPhase = QD_WAITING;
        qdPhaseStart = now;
        qdGoAt = now + random(QD_MIN_WAIT_MS, QD_MAX_WAIT_MS);
      }
      break;

    case QD_WAITING:  // Bright red: flexing now is a foul
      if (a1 || a2) {
        int roundWinner = (a1 && a2) ? 0 : (a1 ? 2 : 1);
#ifndef DEBUG
        Serial.println(a1 && a2 ? "QUICK DRAW: both fouled" : (a1 ? "QUICK DRAW: P1 foul" : "QUICK DRAW: P2 foul"));
#endif
        qdEndRound(roundWinner, true, now);
      } else if ((long)(now - qdGoAt) >= 0) {
        qdPhase = QD_GO;
        drawState(now);
        lastFrameMs = now;
        qdPhaseStart = millis();
      }
      break;

    case QD_GO:       // Green: first to flex wins the round
      if (now - qdPhaseStart >= QD_GO_TIMEOUT_MS) {
        qdEndRound(0, false, now);
      } else if (a1 || a2) {
        int roundWinner = (a1 && a2) ? 0 : (a1 ? 1 : 2);
#ifndef DEBUG
        Serial.print("QUICK DRAW: ");
        Serial.print(roundWinner == 0 ? "tie" : (roundWinner == 1 ? "P1" : "P2"));
        Serial.print(" reaction ms = ");
        Serial.println(now - qdPhaseStart);
#endif
        qdEndRound(roundWinner, false, now);
      }
      break;

    case QD_RESULT:
      if (now - qdPhaseStart >= QD_RESULT_MS) {
        if (qdScore1 >= QD_WIN_SCORE) return 1;
        if (qdScore2 >= QD_WIN_SCORE) return 2;
        qdNewRound(now);
      }
      break;
  }
  return 0;
}

// Fill columns x0..x1 on rows 1-6 (rows 0 and 7 hold the score dots)
void fillCols(int x0, int x1, uint32_t c) {
  for (int x = x0; x <= x1; x++)
    for (int y = 1; y <= MATRIX_H - 2; y++) setPixel(x, y, c);
}

void qdDraw(unsigned long now) {
  // Scores: P1 top row from left, P2 bottom row from right
  for (int i = 0; i < qdScore1; i++) setPixel(i, 0, COLOR_P1);
  for (int i = 0; i < qdScore2; i++) setPixel(MATRIX_W - 1 - i, MATRIX_H - 1, COLOR_P2);

  uint32_t red = strip.Color(255, 0, 0);
  switch (qdPhase) {
    case QD_ARMING:    // Dim red square: relax
    case QD_WAITING: { // Bright red square: wait for green
      uint32_t c = (qdPhase == QD_ARMING) ? scaleColor(red, 50) : red;
      for (int x = 2; x <= 5; x++)
        for (int y = 2; y <= 5; y++) setPixel(x, y, c);
      break;
    }
    case QD_GO:
      fillCols(0, MATRIX_W - 1, strip.Color(0, 255, 0));
      break;
    case QD_RESULT: {
      unsigned long t = now - qdPhaseStart;
      if (qdRoundWinner == 0) {
        // Tie, double foul or timeout: dim white
        fillCols(0, MATRIX_W - 1, strip.Color(60, 60, 60));
      } else {
        // Winner's half (P1 left, P2 right) in their colour
        if (qdRoundWinner == 1) fillCols(0, 3, COLOR_P1);
        else fillCols(4, 7, COLOR_P2);
        // On a foul, the fouling player's half breathes red
        if (qdFoul) {
          uint32_t fc = scaleColor(red, pulse(t, 500, 30));
          if (qdRoundWinner == 1) fillCols(4, 7, fc);
          else fillCols(0, 3, fc);
        }
      }
      break;
    }
  }
}

// =====================================================
// Game 4: TERRITORY (Paper.io style)
// =====================================================

// Spawn: 2x2 base. P1 top-left heading right, P2 bottom-right heading left.
const int TERR_BASE_X[2] = { 1, 5 };
const int TERR_BASE_Y[2] = { 1, 5 };
const int TERR_HEAD_X[2] = { 1, 6 };
const int TERR_HEAD_Y[2] = { 1, 6 };
const int TERR_HEAD_DIR[2] = { 3, 1 };    // right, left

const uint32_t COLOR_P1_HEAD = Adafruit_NeoPixel::Color(140, 190, 255);  // Pale blue
const uint32_t COLOR_P2_HEAD = Adafruit_NeoPixel::Color(255, 190, 140);  // Pale orange

bool inGrid(int x, int y) {
  return x >= 0 && x < MATRIX_W && y >= 0 && y < MATRIX_H;
}

int terrCount(int8_t grid[MATRIX_H][MATRIX_W], int p) {
  int n = 0;
  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++)
      if (grid[y][x] == p) n++;
  return n;
}

void terrSpawn(int i, unsigned long now) {
  int p = i + 1;
  for (int dy = 0; dy < 2; dy++)
    for (int dx = 0; dx < 2; dx++) {
      int x = TERR_BASE_X[i] + dx, y = TERR_BASE_Y[i] + dy;
      terrOwner[y][x] = p;
      terrTrail[y][x] = 0;
    }
  terrX[i] = TERR_HEAD_X[i];
  terrY[i] = TERR_HEAD_Y[i];
  terrDir[i] = TERR_HEAD_DIR[i];
  terrTurn[i] = false;
  terrFlash[i] = now + TERR_FLASH_MS;
  terrAlive[i] = true;
}

// Death: lose all land and trail. The respawn happens at the end of the step.
void terrKill(int i) {
  int p = i + 1;
  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++) {
      if (terrOwner[y][x] == p) terrOwner[y][x] = 0;
      if (terrTrail[y][x] == p) terrTrail[y][x] = 0;
    }
  terrAlive[i] = false;
#ifndef DEBUG
  Serial.println(i == 0 ? "TERRITORY: P1 died" : "TERRITORY: P2 died");
#endif
}

// Respawn at the starting base, but wait while the other head is inside it
void terrTryRespawn(int i, unsigned long now) {
  int oi = 1 - i;
  if (terrAlive[oi] &&
      terrX[oi] >= TERR_BASE_X[i] && terrX[oi] <= TERR_BASE_X[i] + 1 &&
      terrY[oi] >= TERR_BASE_Y[i] && terrY[oi] <= TERR_BASE_Y[i] + 1) return;
  terrSpawn(i, now);
}

void terrStart(unsigned long now) {
  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++) {
      terrOwner[y][x] = 0;
      terrTrail[y][x] = 0;
    }
  terrSpawn(0, now);
  terrSpawn(1, now);
  terrFlash[0] = terrFlash[1] = now;   // No blink at game start
  ch1.latched = true;                  // Must relax once before the first turn counts
  ch2.latched = true;
  terrStartMs = now;
  terrLastStepMs = now;
}

// Player i is back on own land: trail becomes land, and every area it encloses is captured.
// "Outside" = the region holding the other player's head (or the largest region if that
// head is standing on our land or waiting to respawn). Everything else that is not ours
// gets captured.
void terrCapture(int i) {
  int p = i + 1, o = 2 - i;            // o = opponent id
  int oi = o - 1;

  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++)
      if (terrTrail[y][x] == p) { terrTrail[y][x] = 0; terrOwner[y][x] = p; }

  // Label connected regions of cells that are not ours
  int8_t comp[MATRIX_H][MATRIX_W];
  int compSize[NUM_PIXELS];
  int nComp = 0;
  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++) comp[y][x] = -1;

  uint8_t stack[NUM_PIXELS];
  for (int y = 0; y < MATRIX_H; y++) {
    for (int x = 0; x < MATRIX_W; x++) {
      if (terrOwner[y][x] == p || comp[y][x] >= 0) continue;
      int sp = 0, size = 0;
      stack[sp++] = y * MATRIX_W + x;
      comp[y][x] = nComp;
      while (sp > 0) {
        int c = stack[--sp];
        int cx = c % MATRIX_W, cy = c / MATRIX_W;
        size++;
        for (int d = 0; d < 4; d++) {
          int nx = cx + DIR_DX[d], ny = cy + DIR_DY[d];
          if (!inGrid(nx, ny) || terrOwner[ny][nx] == p || comp[ny][nx] >= 0) continue;
          comp[ny][nx] = nComp;
          stack[sp++] = ny * MATRIX_W + nx;
        }
      }
      compSize[nComp++] = size;
    }
  }
  if (nComp == 0) return;

  int outside = terrAlive[oi] ? comp[terrY[oi]][terrX[oi]] : -1;
  if (outside < 0) {                   // No opponent head in a region: biggest region is outside
    outside = 0;
    for (int k = 1; k < nComp; k++) if (compSize[k] > compSize[outside]) outside = k;
  }

  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++)
      if (comp[y][x] >= 0 && comp[y][x] != outside) {
        terrOwner[y][x] = p;
        terrTrail[y][x] = 0;
      }

  // Opponent left with no land at all counts as a death
  if (terrAlive[oi] && terrCount(terrOwner, o) == 0) terrKill(oi);
}

// At a wall the head slides along it: try the current direction, then left, then right.
// Never reverses (a U-turn would run straight into its own trail).
int terrPickDir(int i, int prevDir) {
  int d = terrDir[i];
  int cand[4] = { d, (d + 1) % 4, (d + 3) % 4, (d + 2) % 4 };
  int reverse = (prevDir + 2) % 4;
  for (int k = 0; k < 4; k++) {
    int c = cand[k];
    if (c == reverse) continue;
    if (inGrid(terrX[i] + DIR_DX[c], terrY[i] + DIR_DY[c])) return c;
  }
  return reverse;
}

// One movement tick, resolved in a fixed order so no part sees a half-updated board:
// 1. pick both moves, 2. find deaths on the board before anyone moves, 3. clear the dead,
// 4. move the survivors, 5. captures (P1 first), 6. respawn the dead.
void terrStep(unsigned long now) {
  // 1. Pick both moves
  int nx[2], ny[2];
  for (int i = 0; i < 2; i++) {
    if (!terrAlive[i]) continue;
    int prev = terrDir[i];
    if (terrTurn[i]) {                 // Flex = turn left (anti-clockwise)
      terrDir[i] = (terrDir[i] + 1) % 4;
      terrTurn[i] = false;
    }
    int d = terrPickDir(i, prev);
    terrDir[i] = d;
    nx[i] = terrX[i] + DIR_DX[d];
    ny[i] = terrY[i] + DIR_DY[d];
  }

  // 2. Find deaths
  bool dead[2] = { false, false };

  // Head-on crash (same cell or swapping cells): both die
  if (terrAlive[0] && terrAlive[1]) {
    bool sameCell = (nx[0] == nx[1] && ny[0] == ny[1]);
    bool swapped  = (nx[0] == terrX[1] && ny[0] == terrY[1] && nx[1] == terrX[0] && ny[1] == terrY[0]);
    if (sameCell || swapped) dead[0] = dead[1] = true;
  }

  // Trails: hit own trail = you die, hit opponent trail = they die
  for (int i = 0; i < 2; i++) {
    if (!terrAlive[i]) continue;
    int t = terrTrail[ny[i]][nx[i]];
    if (t == i + 1) dead[i] = true;
    else if (t != 0) dead[t - 1] = true;
  }

  // 3. Clear the dead (no respawn yet)
  for (int i = 0; i < 2; i++) if (dead[i]) terrKill(i);

  // 4. Move the survivors
  bool home[2] = { false, false };     // Back on own land with a trail to close
  for (int i = 0; i < 2; i++) {
    if (!terrAlive[i]) continue;
    int p = i + 1;
    terrX[i] = nx[i];
    terrY[i] = ny[i];
    if (terrOwner[ny[i]][nx[i]] == p) home[i] = terrCount(terrTrail, p) > 0;
    else terrTrail[ny[i]][nx[i]] = p;
  }

  // 5. Captures, after both heads have moved. P1's capture can kill P2, so check again.
  for (int i = 0; i < 2; i++)
    if (home[i] && terrAlive[i]) terrCapture(i);

  // 6. Respawn the dead, once both heads are in their final cells
  for (int i = 0; i < 2; i++)
    if (!terrAlive[i]) terrTryRespawn(i, now);
}

// Returns 0 while playing, 1 or 2 when that player wins
int terrUpdate(unsigned long now) {
  if (detectPull(ch1)) terrTurn[0] = true;
  if (detectPull(ch2)) terrTurn[1] = true;

  if (now - terrLastStepMs >= TERR_STEP_MS) {
    terrLastStepMs = now;
    terrStep(now);
  }

  int n1 = terrCount(terrOwner, 1), n2 = terrCount(terrOwner, 2);
  if (n1 >= TERR_WIN_CELLS) return 1;
  if (n2 >= TERR_WIN_CELLS) return 2;
  if (now - terrStartMs >= TERR_TIME_MS && n1 != n2) {   // Tie at time-up: keep playing
#ifndef DEBUG
    Serial.print("TERRITORY: time up, P1 = "); Serial.print(n1);
    Serial.print(", P2 = "); Serial.println(n2);
#endif
    return (n1 > n2) ? 1 : 2;
  }
  return 0;
}

// Land = dim player colour, trail = full player colour, head = pale player colour
void terrDrawBoard() {
  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++) {
      uint32_t c = 0;
      if (terrOwner[y][x] == 1) c = scaleColor(COLOR_P1, 90);
      else if (terrOwner[y][x] == 2) c = scaleColor(COLOR_P2, 90);
      if (terrTrail[y][x] == 1) c = COLOR_P1;
      else if (terrTrail[y][x] == 2) c = COLOR_P2;
      if (c) setPixel(x, y, c);
    }
}

void terrDraw(unsigned long now) {
  terrDrawBoard();
  for (int i = 0; i < 2; i++) {
    if (!terrAlive[i]) continue;       // Waiting to respawn
    uint32_t c = (i == 0) ? COLOR_P1_HEAD : COLOR_P2_HEAD;
    if ((long)(terrFlash[i] - now) > 0 && ((terrFlash[i] - now) / 100) % 2 == 0) c = COLOR_BALL;
    setPixel(terrX[i], terrY[i], c);
  }
}

// Preview: both starting bases, heads bright while that player flexes
void terrDrawPreview(uint32_t c1, uint32_t c2) {
  for (int i = 0; i < 2; i++) {
    uint32_t land = scaleColor(i == 0 ? COLOR_P1 : COLOR_P2, 90);
    for (int dy = 0; dy < 2; dy++)
      for (int dx = 0; dx < 2; dx++) setPixel(TERR_BASE_X[i] + dx, TERR_BASE_Y[i] + dy, land);
  }
  setPixel(TERR_HEAD_X[0], TERR_HEAD_Y[0], c1);
  setPixel(TERR_HEAD_X[1], TERR_HEAD_Y[1], c2);
}

// =====================================================
// App state machine
// =====================================================

void enterState(AppState s, unsigned long now) {
  state = s;
  stateStart = now;
  if (s == ST_WAIT_START) {
    tugPos = 0;           // Previews start from a clean state
    tugFlash1 = tugFlash2 = now;
    startArmed = false;   // Both must relax first, so a held flex does not instantly restart
    bothActive = false;
  }
}

void startGame(unsigned long now) {
  if (currentGame == GAME_PONG) pongStart(now);
  else if (currentGame == GAME_TUG) tugStart(now);
  else if (currentGame == GAME_QUICKDRAW) qdStart(now);
  else terrStart(now);
}

void updateWaitStart(unsigned long now) {
  bool a1 = isActive(ch1), a2 = isActive(ch2);
  if (!startArmed) {
    if (!a1 && !a2) startArmed = true;
    return;
  }
  if (a1 && a2) {
    if (!bothActive) { bothActive = true; bothSince = now; }
    else if (now - bothSince >= START_HOLD_MS) enterState(ST_COUNTDOWN, now);
  } else {
    bothActive = false;
  }
}

void updateState(unsigned long now) {
  switch (state) {
    case ST_INTRO:
      break;
    case ST_WAIT_START:
      updateWaitStart(now);
      break;
    case ST_COUNTDOWN:
      if (now - stateStart >= 3UL * COUNTDOWN_STEP_MS) {
        startGame(now);
        enterState(ST_PLAYING, now);
      }
      break;
    case ST_PLAYING: {
      int r;
      if (currentGame == GAME_PONG) r = pongUpdate(now);
      else if (currentGame == GAME_TUG) r = tugUpdate(now);
      else if (currentGame == GAME_QUICKDRAW) r = qdUpdate(now);
      else r = terrUpdate(now);
      if (r) {
        winner = r;
        enterState(ST_GAME_OVER, now);
      }
      break;
    }
    case ST_GAME_OVER:
      if (now - stateStart >= WIN_FLASH_MS + WIN_TROPHY_MS) enterState(ST_WAIT_START, now);
      break;
  }
}

// Intro: plain static controller (purple body, white d-pad, red + green buttons)
void drawIntro(unsigned long now) {
  drawIcon(ICON_CONTROLLER, strip.Color(120, 0, 255), fadeIn(now - stateStart));
}

// Game selection screen: the game's own start screen, shown directly.
// Each player's part is bright while they flex, dim when relaxed.
void drawWaitStart(unsigned long now) {
  uint32_t c1 = isActive(ch1) ? COLOR_P1 : scaleColor(COLOR_P1, 70);
  uint32_t c2 = isActive(ch2) ? COLOR_P2 : scaleColor(COLOR_P2, 70);

  if (currentGame == GAME_PONG) {
    int px = (MATRIX_W - PADDLE_W) / 2;
    for (int i = 0; i < PADDLE_W; i++) {
      setPixel(px + i, 0, c1);
      setPixel(px + i, MATRIX_H - 1, c2);
    }
    setPixel(3, 3, COLOR_BALL);
  } else if (currentGame == GAME_TUG) {
    tugDraw(now);                        // Marker at centre, rope sides light up on flex
  } else if (currentGame == GAME_TERRITORY) {
    terrDrawPreview(isActive(ch1) ? COLOR_P1_HEAD : scaleColor(COLOR_P1_HEAD, 70),
                    isActive(ch2) ? COLOR_P2_HEAD : scaleColor(COLOR_P2_HEAD, 70));
  } else {
    for (int x = 2; x <= 5; x++)         // Dim red square
      for (int y = 2; y <= 5; y++) setPixel(x, y, strip.Color(70, 0, 0));
    for (int x = 0; x < MATRIX_W / 2; x++) setPixel(x, 0, c1);
    for (int x = MATRIX_W / 2; x < MATRIX_W; x++) setPixel(x, MATRIX_H - 1, c2);
  }
}

// Countdown: three blocks (red -> yellow -> green), the last one fades out each step
void drawCountdown(unsigned long now) {
  unsigned long t = now - stateStart;
  int remaining = 3 - (int)(t / COUNTDOWN_STEP_MS);
  if (remaining < 1) remaining = 1;
  uint32_t colors[4] = { 0, strip.Color(0, 255, 0), strip.Color(255, 200, 0), strip.Color(255, 0, 0) };
  uint32_t c = colors[remaining];
  uint8_t lastLevel = 255 - (t % COUNTDOWN_STEP_MS) * 255 / COUNTDOWN_STEP_MS;

  for (int b = 0; b < remaining; b++) {
    uint32_t bc = (b == remaining - 1) ? scaleColor(c, lastLevel) : c;
    int bx = b * 3;                       // Blocks at columns 0-1, 3-4, 6-7
    for (int dx = 0; dx < 2; dx++) {
      setPixel(bx + dx, 3, bc);
      setPixel(bx + dx, 4, bc);
    }
  }
}

// Winner: smooth full-screen pulse -> breathing trophy, all in winner colour
void drawGameOver(unsigned long now) {
  unsigned long t = now - stateStart;
  uint32_t c = (winner == 1) ? COLOR_P1 : COLOR_P2;
  if (t < WIN_FLASH_MS) {
    fillAll(scaleColor(c, pulse(t, 400, 20)));
  } else {
    uint8_t lv = (uint16_t)fadeLevel(t - WIN_FLASH_MS, WIN_TROPHY_MS, FADE_MS) * pulse(t, 1000, 140) / 255;
    drawIcon(ICON_TROPHY, c, lv);
  }
}

void drawState(unsigned long now) {
  strip.clear();
  switch (state) {
    case ST_INTRO:      drawIntro(now);      break;
    case ST_WAIT_START: drawWaitStart(now);  break;
    case ST_COUNTDOWN:  drawCountdown(now);  break;
    case ST_PLAYING:
      if (currentGame == GAME_PONG) pongDraw(now);
      else if (currentGame == GAME_TUG) tugDraw(now);
      else if (currentGame == GAME_QUICKDRAW) qdDraw(now);
      else terrDraw(now);
      break;
    case ST_GAME_OVER:  drawGameOver(now);   break;
  }
  strip.show();
}

// =====================================================
// Setup / loop
// =====================================================

void setup() {
  // Initialize serial communication
  Serial.begin(BAUD_RATE);
  Serial.println("EMG GAMEBOY - press the button to choose a game");

  initButton();

  ch1.threshold = P1_THRESHOLD;
  ch2.threshold = P2_THRESHOLD;

  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.clear();
  strip.show();

  randomSeed(analogRead(A5) ^ micros());

  enterState(ST_INTRO, millis());
  resetSampleTimer();
}

void loop() {
  bool sampled = sampleEMG();

  unsigned long now = millis();

  // Button: from intro -> game 1, otherwise -> next game
  if (buttonPressed(now)) {
    if (state != ST_INTRO) currentGame = (currentGame + 1) % NUM_GAMES;
    enterState(ST_WAIT_START, now);
#ifndef DEBUG
    Serial.print("GAME ");
    Serial.print(currentGame + 1);
    Serial.print(": ");
    Serial.println(GAME_NAMES[currentGame]);
#endif
  }

  updateState(now);

  // Refresh the matrix right after a sample, so the ~1.9 ms show() fits in the gap
  // before the next sample is due
  if (sampled && now - lastFrameMs >= FRAME_MS) {
    lastFrameMs = now;
    drawState(now);
  }
}