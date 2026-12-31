# EMG Gameboy

A 2-player game console you play with your muscles. Each player wears one EMG sensor on the forearm, and the games are shown on an 8x8 NeoPixel matrix. There are 4 games to choose from: **Pong**, **Tug of War**, **Quick Draw** and **Territory**.

## What You Need

These come with the [DIY Neuroscience Kit Pro](https://store.upsidedownlabs.tech/product/diy-neuroscience-kit-pro/):

- Arduino UNO R4 Minima
- Muscle BioAmp Shield and a BioAmp EXG Pill (one for each player)
- 2 BioAmp v3 cables
- 6 gel electrodes (3 for each player)
- A 3-pin STEMMA cable with female ends for the EXG Pill
- Alcohol swabs or wet wipes
- A USB cable

You also need:

- 8x8 WS2812B matrix (tested with a WS2812B-64 board)
- A USB-C power bank, or a laptop running on battery

> **Important:** Whenever the electrodes are on, power the setup only from a USB-C power bank or a laptop running on battery. Never use a wall charger. Chargers also add noise to the signal.

## Matrix power

**Keep the matrix disconnected until the full supply path has documented current limits and bench clearance. Keep electrode leads disconnected from both players' hardware during matrix power tests.**

The reported bench run used an Arduino UNO R4 Minima, Muscle BioAmp Shield and BioAmp EXG Pill, with a single WS2812B-64 matrix powered through the shield's `D6` STEMMA connector. The matrix ran at `BRIGHTNESS` 20 on laptop USB and on a USB-C power bank. Qualification still requires the exact supply models, a worst-case display pattern, peak shared board and matrix current, and ratings for the full supply path.

## Setup

### Step 1: Connect the EMG hardware

1. Stack the Muscle BioAmp Shield on the Arduino.
2. Connect the EXG Pill to the shield's `A2` port with a STEMMA cable. The shield's own channel is on `A0`.

| STEMMA cable wire    | EXG Pill pin |
|----------------------|--------------|
| Red (VCC)            | `VCC`        |
| Black (GND)          | `GND`        |
| Yellow (Signal, A2)  | `OUT`        |

### Step 2: Upload the code

Keep the matrix and electrode leads disconnected during upload.

1. Install the **Adafruit NeoPixel** library from `Tools → Manage Libraries`.
2. Open `16_EMG_Gameboy.ino` in the Arduino IDE, select **Arduino UNO R4 Minima** and its port, and click **Upload**.

### Step 3: Place the electrodes

Proceed after matrix power qualification for your hardware.

Plug one BioAmp cable into the Muscle BioAmp Shield (Player 1) and the other into the EXG Pill (Player 2). Snap the electrodes onto the cable ends.

Clean the skin with an alcohol swab. On each player's forearm, place the **positive** and **negative** electrodes on the muscle, and the **reference** on a bony spot like the elbow. See the [skin preparation guide](https://docs.upsidedownlabs.tech/guides/usage-guides/skin-preparation/index.html).

## Players

| Player   | Sensor              | Colour |
|----------|---------------------|--------|
| Player 1 | Shield (`A0`)       | Blue   |
| Player 2 | EXG Pill (`A2`)     | Orange |

## How to Play

1. When it turns on, the matrix shows a controller. Press the **SW1** button on the shield to pick a game. Each press goes to the next game.
2. To start, both players relax, then **clench together**.
3. After the countdown (red, yellow, green), play.
4. The winner's colour flashes and a trophy is shown. Then the same game is ready again. Clench together to play again, or press **SW1** to change the game.

## Games

**1. Pong**
Your paddle moves right while you clench and left when you relax. Hit the ball back. The ball gets faster over time. First to 5 points wins.

**2. Tug of War**
Clench and relax quickly to pull the white marker towards your side. The first to pull it all the way wins.

**3. Quick Draw**
Wait while the square is red. When the screen turns green, clench as fast as you can. Clench too early and the other player gets the point. First to 3 points wins.

**4. Territory**
Your dot moves by itself. Clench to turn left. Leave your land to draw a line, then come back to capture the area inside. If you hit your own line, or the other player hits your line, you lose your land. The first to own 40 squares, or whoever owns more after 60 seconds, wins. If both players return home with a trail on the same tick, P1's capture is processed first. A player who loses all their land enters respawn.

## Settings

You can change these at the top of the sketch:

| Setting                          | What it does                                      |
|----------------------------------|---------------------------------------------------|
| `P1_THRESHOLD`, `P2_THRESHOLD`   | How strong a clench must be for each player       |
| `BRIGHTNESS`                     | Matrix brightness (20 in the bench test)          |
| `SERPENTINE`, `FLIP_X`, `FLIP_Y` | Fix the picture if it looks scrambled or mirrored |
| `PONG_WIN_SCORE`, `QD_WIN_SCORE` | Points needed to win Pong and Quick Draw          |
| `TERR_TIME_MS`                   | Length of a Territory match                       |

**To set the threshold:** keep the matrix disconnected and open the Serial Plotter at 115200 baud on a laptop running on battery with its charger unplugged. `P1` and `P2` show each player's muscle signal, and `T1` and `T2` show the thresholds. Clench and relax, then set each threshold between the relaxed level and the clench level. Disconnect both electrode leads from the hardware before uploading the sketch again.

## Troubleshooting

| Problem                          | What to try |
|----------------------------------|-------------|
| Picture looks scrambled or mirrored | Change `SERPENTINE`, `FLIP_X` or `FLIP_Y`. |
| Game does not start              | Both players must relax first, then clench together. Lower the thresholds if needed. |
| Moves happen without clenching   | Increase the threshold. Press the electrodes down firmly. |
| Noisy signal                     | Move away from chargers and AC appliances. See the [troubleshooting tips](https://docs.upsidedownlabs.tech/guides/troubleshoot/tips/index.html). |
