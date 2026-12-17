# Blog examples

Complete projects for the articles on [giuseppecaccavale.it](https://www.giuseppecaccavale.it).
The articles explain the key parts of the code; each folder here holds
everything needed to build and run the example.

| Folder | Topic | Hardware |
| --- | --- | --- |
| [`uno-q-grove-dashboard`](uno-q-grove-dashboard) | Web dashboard for Grove sensors: Bridge, WebUI, time series storage, OLED | Arduino UNO Q, Grove Beginner Kit |
| [`nrf-ble-sensor`](nrf-ble-sensor) | Bluetooth LE temperature sensor: GATT, notifications, connection parameters | nRF52 DK, nRF52840 DK, nRF54L15 DK |
| [`nrf-ble-dfu`](nrf-ble-dfu) | The same sensor with MCUboot and firmware updates over Bluetooth | nRF52 DK, nRF52840 DK, nRF54L15 DK |
| [`nrf52-gesture-recognition`](nrf52-gesture-recognition) | Gesture recognition with TensorFlow Lite Micro and Zephyr | nRF52 DK, IIS2DH accelerometer |

Articles link to a fixed commit, so the code they point to stays the same as
the one they describe.

Code is released under the [MIT License](LICENSE).
