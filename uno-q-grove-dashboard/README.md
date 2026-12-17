# Grove sensor dashboard on the Arduino UNO Q

An Arduino App Lab app for the **Arduino UNO Q**. The STM32U585 reads the
sensors of the Grove Beginner Kit for Arduino and shows them on the kit's OLED
display; Linux stores the readings in a time series database and serves a web
page with live values, the last 15 minutes of history and a button that drives
the board's RGB LED.

```text
sensors -> sketch (STM32U585, Zephyr) -> Bridge.notify("samples") -> Python (Debian)
        -> TimeSeriesStore (InfluxDB) + WebUI (HTTP and Socket.IO) -> browser
browser button -> Socket.IO "led" -> Python -> Bridge.call("set_led") -> sketch
```

## Hardware

- Arduino UNO Q (tested on the 2 GB / 16 GB version, App Lab 0.12.0,
  `arduino:zephyr` 1.1.0)
- Grove Beginner Kit for Arduino (2020 version), modules broken out of the
  kit board: Temperature & Humidity (DHT11), Air Pressure (BMP280), Light,
  Sound, OLED Display 0.96" (SSD1315)
- Grove to male jumper cables and a breadboard for the 3.3 V and GND rails

## Wiring

All modules are powered from **3V3**, never 5V: the analog inputs of the UNO Q
accept at most 3.6 V.

| Module | Yellow | White | Red | Black |
| --- | --- | --- | --- | --- |
| OLED Display 0.96" (I2C 0x3C) | SCL (D21) | SDA (D20) | 3V3 | GND |
| Air Pressure BMP280 (I2C 0x77) | SCL (D21) | SDA (D20) | 3V3 | GND |
| Temperature & Humidity DHT11 | D2 | — | 3V3 | GND |
| Light | A0 | — | 3V3 | GND |
| Sound | A1 | — | 3V3 | GND |

The LED driven from the web page is the RGB LED on the board (`LED_BUILTIN`).

## Run it

Copy the folder into `~/ArduinoApps/` on the board (or open it in App Lab) and
start it:

```bash
scp -r uno-q-grove-dashboard arduino@<board-ip>:ArduinoApps/
ssh arduino@<board-ip> 'arduino-app-cli app start ~/ArduinoApps/uno-q-grove-dashboard'
```

Then open `http://<board-ip>:7000` in a browser on the same network.
The sketch prints one line every two seconds on the Monitor, for example
`T 25.3 C, RH 47 %, p 1019.4 hPa, light 59 %, sound 663`.

## Notes and limits

- **DHT11:** the Seeed "Grove Temperature And Humidity Sensor" library times
  the bits by counting `delayMicroseconds(1)` loops, which works on AVR boards
  only. The sketch times them with `micros()` and locks the Zephyr scheduler
  (`k_sched_lock()`) for the ~5 ms of the sensor's answer, because a Bridge
  thread running in the middle of it made every read fail.
- **BMP280:** the Seeed library waits forever for a missing sensor, so the
  sketch checks the I2C address first.
- **Light sensor:** its LM358 output cannot rise above about 1.9 V when
  powered at 3.3 V, so the reading saturates near 59 % of the ADC range in a
  lit room. It still drops in the dark.
- **Sound level:** peak-to-peak amplitude over 50 ms, in ADC counts (12 bit).
- **LED round trip:** `Bridge.call` takes about 7 ms; most of the time shown
  on the page is the Wi-Fi network. On the test network a plain ping from a
  computer to the board took between 4 and 211 ms.
- **OLED:** with the U8g2 defaults the display was very dim. The sketch sets
  the highest contrast, pre-charge, VCOMH level and display clock, and a
  charge pump value (`0x95`) higher than the `0x14` used by U8g2. I could not
  find the official SSD1315 command table to confirm the voltage it selects.
- `assets/libs/socket.io.min.js` is the Socket.IO 4.8.1 client (MIT License),
  the same file App Lab examples ship with.
