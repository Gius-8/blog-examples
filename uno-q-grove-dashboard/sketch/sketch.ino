// Grove dashboard: the STM32U585 reads the Grove Beginner Kit sensors
// and sends them to Linux every two seconds over Bridge.
#include <Arduino_RouterBridge.h>
#include <Wire.h>
#include <Seeed_BMP280.h>
#include <U8g2lib.h>

// Grove modules wired to the UNO Q headers, all powered from 3V3.
const int DHT_PIN = 2;     // Temperature & Humidity (DHT11)
const int LIGHT_PIN = A0;  // Light sensor
const int SOUND_PIN = A1;  // Sound sensor

const uint8_t BMP280_I2C_ADDRESS = 0x77;

BMP280 bmp;
U8G2_SSD1315_128X64_NONAME_F_HW_I2C oled(U8G2_R0);  // Grove OLED 0.96" (SSD1315), I2C 0x3C
bool bmpReady = false;

// The BMP280 library waits forever for a missing sensor: check the address first.
bool i2cDevicePresent(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

// Waits while the DHT11 line stays at `level`; returns the time in us, or -1 on timeout.
long pulseWhile(int level, long timeoutUs) {
  unsigned long start = micros();
  while (digitalRead(DHT_PIN) == level) {
    if ((long)(micros() - start) > timeoutUs) {
      return -1;
    }
  }
  return micros() - start;
}

// DHT11 read timed with micros(): the Seeed library counts delayMicroseconds(1)
// loops, which only matches the timing of an AVR board.
bool readDht11Bits(float& temperature, float& humidity);

bool readDht11(float& temperature, float& humidity) {
  pinMode(DHT_PIN, OUTPUT);
  digitalWrite(DHT_PIN, LOW);
  delay(20);  // start signal: at least 18 ms low
  // The answer lasts about 4 ms and a bit is told apart by 40 us: no other
  // Zephyr thread (Bridge, Monitor) may run in the middle of it.
  k_sched_lock();
  bool ok = readDht11Bits(temperature, humidity);
  k_sched_unlock();
  return ok;
}

bool readDht11Bits(float& temperature, float& humidity) {
  uint8_t data[5] = {0, 0, 0, 0, 0};

  pinMode(DHT_PIN, INPUT);  // the module's pull-up takes the line high

  // Sensor answer: line still high, then 80 us low and 80 us high.
  if (pulseWhile(HIGH, 200) < 0 || pulseWhile(LOW, 200) < 0 || pulseWhile(HIGH, 200) < 0) {
    return false;
  }
  // 40 bits: 50 us low, then high for about 27 us (0) or 70 us (1).
  for (int i = 0; i < 40; i++) {
    if (pulseWhile(LOW, 200) < 0) {
      return false;
    }
    long high = pulseWhile(HIGH, 200);
    if (high < 0) {
      return false;
    }
    data[i / 8] = (data[i / 8] << 1) | (high > 48 ? 1 : 0);
  }
  if ((uint8_t)(data[0] + data[1] + data[2] + data[3]) != data[4]) {
    return false;  // checksum mismatch
  }
  humidity = data[0] + data[1] * 0.1f;
  temperature = (data[2] & 0x7F) + data[3] * 0.1f;
  if (data[2] & 0x80) {
    temperature = -temperature;
  }
  return true;
}

// Peak-to-peak amplitude of the sound sensor over a 50 ms window, in ADC counts.
int soundLevel() {
  int low = 4095;
  int high = 0;
  unsigned long start = millis();
  while (millis() - start < 50) {
    int value = analogRead(SOUND_PIN);
    low = min(low, value);
    high = max(high, value);
  }
  return high - low;
}

// Called by Linux from the web page. provide_safe runs it inside loop().
void setLed(bool on) {
  digitalWrite(LED_BUILTIN, on ? LOW : HIGH);  // the RGB LED is active-low
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  analogReadResolution(12);
  Wire.begin();
  pinMode(DHT_PIN, INPUT);

  Bridge.begin();
  Monitor.begin();
  Bridge.provide_safe("set_led", setLed);

  bmpReady = i2cDevicePresent(BMP280_I2C_ADDRESS) && bmp.init();
  oled.begin();
  oled.setContrast(255);
  oled.sendF("ca", 0x8D, 0x95);  // charge pump on, higher setting than the 0x14 of U8g2
  oled.sendF("ca", 0xD9, 0xF1);  // longest pre-charge phase 2
  oled.sendF("ca", 0xDB, 0x40);  // highest VCOMH deselect level
  oled.sendF("ca", 0xD5, 0xF0);  // fastest display clock
}

// Prints one "label value unit" row; "--" when the reading is missing.
void oledRow(int y, const char* label, float value, int digits, const char* unit) {
  oled.setCursor(0, y);
  oled.print(label);
  oled.setCursor(48, y);
  if (isnan(value)) {
    oled.print("--");
  } else {
    oled.print(value, digits);
    oled.print(unit);
  }
}

void showOnOled(float temperature, float humidity, float pressure, float light, int sound) {
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  oledRow(12, "Temp", temperature, 1, " C");
  oledRow(24, "Hum", humidity, 0, " %");
  oledRow(36, "Press", pressure, 1, " hPa");
  oledRow(48, "Light", light, 0, " %");
  oledRow(60, "Sound", sound, 0, "");
  oled.sendBuffer();
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last < 2000) {  // the DHT11 needs at least 1 s between reads
    return;
  }
  last = millis();

  float temperature = NAN;
  float humidity = NAN;
  readDht11(temperature, humidity);

  float pressure = NAN;
  if (bmpReady) {
    pressure = bmp.getPressure() / 100.0f;  // Pa to hPa
  }

  float light = analogRead(LIGHT_PIN) * 100.0f / 4095.0f;  // percent of full scale
  int sound = soundLevel();

  Bridge.notify("samples", temperature, humidity, pressure, light, sound);
  showOnOled(temperature, humidity, pressure, light, sound);
  Monitor.print("T ");
  Monitor.print(temperature, 1);
  Monitor.print(" C, RH ");
  Monitor.print(humidity, 0);
  Monitor.print(" %, p ");
  Monitor.print(pressure, 1);
  Monitor.print(" hPa, light ");
  Monitor.print(light, 0);
  Monitor.print(" %, sound ");
  Monitor.println(sound);
}
