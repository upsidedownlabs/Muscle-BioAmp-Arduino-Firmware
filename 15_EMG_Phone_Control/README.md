# EMG Phone Control

Control your phone or tablet with your muscles. The Arduino reads muscle signals (EMG) from both forearms and works like a USB keyboard plugged into your device.

## What You Need

- Arduino UNO R4 Minima
- Muscle BioAmp Shield (left arm) and a BioAmp EXG Pill (right arm)
- A STEMMA cable (3-pin) with female ends, for the EXG Pill
- 2 BioAmp v3 cables
- 6 gel electrodes (3 for each arm)
- Alcohol swabs or wet wipes
- A phone or tablet that supports USB OTG, and a cable or adapter to connect the Arduino to it

> **Important:** Whenever the electrodes are on your skin, nothing in the setup may be connected to a charger or a wall socket. Run the laptop on battery, and unplug the phone or tablet from its charger. Chargers also add noise to the signal.

## Setup

1. Stack the Muscle BioAmp Shield on the Arduino. The shield's own channel is on `A0` and reads the **left** arm.
2. Connect the EXG Pill to the shield's `A2` port with the STEMMA cable. It reads the **right** arm.

| STEMMA cable wire    | EXG Pill pin |
|----------------------|--------------|
| Red (VCC)            | `VCC`        |
| Black (GND)          | `GND`        |
| Yellow (Signal, A2)  | `OUT`        |

3. With the electrode leads disconnected from the shield and EXG Pill, install **Arduino UNO R4 Boards** in Boards Manager and **Keyboard** (by Arduino) in Library Manager. Open `15_EMG_Phone_Control.ino`, select **Arduino UNO R4 Minima** and its port, and click **Upload**.
4. Unplug the Arduino from your computer and connect it to your battery-powered phone or tablet with its charger unplugged. Plug one BioAmp cable into the shield (left arm) and the other into the EXG Pill (right arm).
5. Clean the skin with an alcohol swab. On each arm, place the **positive** and **negative** electrodes on the forearm muscle, and the **reference** on a bony spot like the elbow, then snap them onto the cable ends. See the [skin preparation guide](https://docs.upsidedownlabs.tech/guides/usage-guides/skin-preparation/index.html).
6. Open a notes app and do a quick clench with your left or right arm. The cursor should move. The LED on the Arduino blinks every time a key is sent.

## Gestures

| Gesture                              | Key sent      |
|--------------------------------------|---------------|
| Quick clench, left arm               | `Left Arrow`  |
| Quick clench, right arm              | `Right Arrow` |
| Long clench (hold 0.5 s), left arm   | `Up Arrow`    |
| Long clench (hold 0.5 s), right arm  | `Down Arrow`  |
| Clench both arms together            | `Space`       |

## Controlling the Device

Your device has a built-in accessibility feature that lets each gesture do an action, like going Home or selecting an item.

- **iOS / iPadOS:** `Settings → Accessibility → Switch Control → Switches → Add New Switch → External`
- **Android:** `Settings → Accessibility → Switch Access → Settings → Assign switches`

Do a gesture, then choose its action. Repeat for each gesture. Some Android devices let you assign only 2 switches. For example:

| Gesture                 | Action   |
|-------------------------|----------|
| Quick clench, left arm  | Previous |
| Quick clench, right arm | Next     |
| Long clench, left arm   | Scroll   |
| Long clench, right arm  | Home     |
| Clench both arms        | Select   |

Turn the feature on to start using it.

> **Tip:** Set up the accessibility shortcut first (`Settings → Accessibility → Accessibility Shortcut`). Then you can turn the feature off quickly if you get stuck: triple-click the side button on iOS / iPadOS, or hold both volume keys on Android.

## Playing Games

This sketch works as a USB keyboard, not a game controller. It sends the arrow keys and Space from the gesture table, so start with a game that accepts those keys.

**iOS / iPadOS:** A Switch Control recipe can map each switch to an action inside an app. Go to `Settings → Accessibility → Switch Control → Recipes → Create New Recipe`, assign each switch, then select the recipe in **Launch Recipe**. See [Apple's Switch Control guide](https://support.apple.com/guide/iphone/iph400b2f114/ios). Game and recipe compatibility varies.

**Android:** The keys work as normal keyboard input. Game controls have not been tested. If your device does not have Switch Access, see [Google's installation instructions](https://support.google.com/accessibility/android/answer/13174855).

## Tested Devices

Tested with a USB-C to USB-C data cable on:

- iPad Air (M2), iPadOS 26
- Moto Edge 70 Max, Android

## Settings

You can change these at the top of the sketch:

| Setting                    | What it does                                    |
|----------------------------|-------------------------------------------------|
| `THRESHOLD1`, `THRESHOLD2` | How strong a clench must be (left, right)       |
| `LONG_MS`                  | How long to hold for a long clench              |
| `CH1_SHORT_KEY` ... `BOTH_KEY` | Which key each gesture sends                |

**To set the threshold:** uncomment `#define DEBUG` and upload with both electrode leads disconnected from the hardware. After the upload, reconnect the electrode leads. Open the Serial Plotter at 115200 baud on a laptop running on battery with its charger unplugged. Clench each arm and set the threshold between the relaxed level and the clench level. Comment `#define DEBUG` again when done. Disconnect both electrode leads before each upload.

## Troubleshooting

| Problem                          | What to try |
|----------------------------------|-------------|
| Device does not react            | Check that it supports USB OTG. Try another cable or adapter. |
| Keys are sent without clenching  | Increase the threshold. Press the electrodes down firmly. |
| Clenches are missed              | Decrease the threshold. Check the electrodes are on the muscle. |
| Noisy signal                     | Move away from chargers and AC appliances. See the [troubleshooting tips](https://docs.upsidedownlabs.tech/guides/troubleshoot/tips/index.html). |
