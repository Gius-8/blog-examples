# Gesture recognition on the nRF52 DK with TensorFlow Lite Micro

An IIS2DH accelerometer records 2 s of motion at 100 Hz. The firmware computes
seven features from the samples and a small int8 neural network (2448 bytes)
classifies the gesture as **still**, **shake**, **circle** or **up_down**.

| Folder | Content |
| --- | --- |
| [`capture`](capture) | Zephyr firmware that records labelled windows over the serial port |
| [`data`](data) | The recorded windows, one CSV file per gesture |
| [`training`](training) | Python scripts: capture parser, features, training, export to C |
| [`model`](model) | Trained models (int8 and float) and their parameters |
| [`recognize`](recognize) | Zephyr firmware that runs the model on the board |

## Hardware

- Nordic **nRF52 DK** (PCA10040, nRF52832). Other boards need their own overlay.
- **IIS2DH** accelerometer on the ST **STEVAL-MKI168V1** adapter board.

| STEVAL-MKI168V1 | nRF52 DK |
| --- | --- |
| JP1-1 VDD | VDD |
| JP1-2 VDDIO | VDD |
| JP2-13 GND | GND |
| JP2-19 CS | VDD (selects I2C) |
| JP2-20 SCL | P0.27 |
| JP2-21 SDA | P0.26 |
| JP2-22 SDO | GND (address 0x18) |

The overlay enables the nRF52 internal pull-ups on SDA and SCL.

## Software

- **nRF Connect SDK v3.4.2** with its toolchain (Zephyr SDK). Other versions
  may need changes.
- **TensorFlow Lite Micro** as a Zephyr module. It is an optional module that
  the nRF Connect SDK does not fetch, so clone it at the revision listed in
  `zephyr/submanifests/optional.yaml` of the SDK:

  ```bash
  git clone https://github.com/tensorflow/tflite-micro.git
  git -C tflite-micro checkout fcc760af130f3a595b5802cdebcc77461e54f382
  ```

- Python 3 with the packages in [`training/requirements.txt`](training/requirements.txt),
  only to train the model again.

## Build and flash

From the nRF Connect SDK workspace, with its toolchain environment active:

```bash
# Data capture
west build -p -b nrf52dk/nrf52832 -d build-capture path/to/nrf52-gesture-recognition/capture
west flash -d build-capture

# Recognition: point ZEPHYR_EXTRA_MODULES to the tflite-micro clone
west build -p -b nrf52dk/nrf52832 -d build-recognize path/to/nrf52-gesture-recognition/recognize \
    -- -DZEPHYR_EXTRA_MODULES=/absolute/path/to/tflite-micro
west flash -d build-recognize
```

In nRF Connect for VS Code, add `-DZEPHYR_EXTRA_MODULES=/absolute/path/to/tflite-micro`
to the extra CMake arguments of the build configuration.

## Usage

Open the serial port of the board at 115200 baud.

**Capture.** Press BUTTON1: LED1 blinks twice, then stays on for 2 s while the
gesture is recorded. Every window is printed as `# window N`, 200 lines
`N,sample,ax,ay,az` in m/s² and `# end of window N`. Save one capture file per
gesture and convert it:

```bash
cd training
python parse_capture.py circle.txt ../data/circle.csv
```

**Recognition.** Press BUTTON1 and make the gesture while LED1 is on. The
result turns on one LED: LED1 still, LED2 shake, LED3 circle, LED4 up_down.
The serial output looks like this (times measured on an nRF52 DK):

```text
model: 2448 bytes, arena used: 868 of 2048 bytes
BUTTON1 starts the recognition (2 s)
gesture: circle (100%)  [still 0, shake 0, circle 100, up_down 0]
  features 1060 us, inference 250 us
```

## Train the model again

```bash
cd training
python -m venv .venv && . .venv/bin/activate
pip install -r requirements.txt
python train.py          # writes model/
python export_model.py   # writes recognize/src/model_data.c and normalization.h
```

`train.py` evaluates the model by leaving out one window at a time, then
trains the final model on all windows and converts it to int8. With the data in
this repository and TensorFlow 2.22 on a CPU it gives the same model file as
the one in [`model`](model).

The seven features are the standard deviations of x, y, z and of the
magnitude, the minimum and maximum of the magnitude and its mean change between
samples. They do not depend on how the board is held.
[`training/features.py`](training/features.py) and
[`recognize/src/gesture_features.c`](recognize/src/gesture_features.c) compute
them in the same way.

## Limits

The dataset is small: 15 windows of 2 s from one person and one board
(4 still, 4 shake, 3 circle, 4 up_down), enough to show the method and not to
build a robust product. The features were chosen by looking at the same data,
so the leave-one-window-out result (15 of 15) is optimistic. In a test on the
board, 13 of 14 gestures were recognised; the miss was a counter-clockwise
circle classified as up_down.

About 3 % of the recorded samples repeat the previous one: the sensor output
rate is slightly slower than the 10 ms software timer. Reading the samples on
the IIS2DH data-ready interrupt (INT1) avoids this.
