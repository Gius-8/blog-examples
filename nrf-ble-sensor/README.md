# Bluetooth LE temperature sensor with the nRF Connect SDK

A Bluetooth LE peripheral that measures the chip temperature and publishes it
with the standard **Environmental Sensing** service. A custom service lets a
phone change the measurement period.

| Service | UUID | Characteristic | Properties |
| --- | --- | --- | --- |
| Environmental Sensing | `0x181A` | Temperature `0x2A6E`: int16, hundredths of °C, little endian | Read, Notify |
| Sensor (custom) | `5e7a0001-6c2b-4f3e-9a51-2d8c4b7e1f60` | Measurement period `5e7a0002-…`: uint16, seconds, 1–3600, default 5 | Read, Write |

The peripheral asks for a connection interval of 200–400 ms, latency 4 and a
6 s supervision timeout, 5 s after the connection.

## Boards

Built with **nRF Connect SDK v3.4.2** for:

- nRF52 DK (`nrf52dk/nrf52832`), tested with nRF Connect for Mobile on iPhone
- nRF52840 DK (`nrf52840dk/nrf52840`)
- nRF54L15 DK (`nrf54l15dk/nrf54l15/cpuapp`)

Each board needs an overlay in [`boards`](boards) that defines the
`status-led` alias. On the nRF54L15 the overlay also enables the `temp` node.

## Build and flash

```bash
west build -p -b nrf52dk/nrf52832 -d build-52832 path/to/nrf-ble-sensor
west flash -d build-52832
```

## Try it

1. Open the serial port of the DK at 115200 baud. The firmware prints
   `advertising as "Temp Sensor"` and then one temperature line per period.
2. In nRF Connect for Mobile, scan and connect to **Temp Sensor**. The status
   LED (LED2) turns on.
3. In service `181A`, read characteristic `2A6E` or enable notifications.
   `730A` means `0x0A73` = 2675, that is 26.75 °C.
4. In service `5E7A0001-…`, write `0A00` (10, little endian) to
   characteristic `5E7A0002-…` to measure every 10 s. `0000` is rejected.
5. BUTTON1 forces a measurement.

Excerpt of the log on the nRF52 DK, with an iPhone:

```text
[01:12:46.015,838] <inf> ble_sensor: disconnected: 0x13
[01:12:46.016,754] <inf> ble_sensor: advertising as "Temp Sensor"
[01:12:54.201,110] <inf> ble_sensor: connected, interval 30.00 ms
[01:12:54.654,876] <wrn> bt_l2cap: Ignoring data for unknown channel ID 0x003a
[01:12:55.806,549] <inf> ble_sensor: temperature 23.75 °C
[01:12:59.454,803] <inf> ble_sensor: parameters: interval 390.00 ms, latency 4, timeout 6000 ms
```

The phone decides the connection parameters: here it chose 390 ms with
latency 4. The `bt_l2cap` warning is a channel opened by the iPhone that this
sensor does not offer; the stack ignores it.

## Notes

- With Bluetooth enabled, the nRF Connect SDK reads the temperature through
  MPSL (`TEMP_NRF5_MPSL` driver), in 0.25 °C steps.
- Advertising restarts in the `recycled` callback, when the connection object
  is free again, not in `disconnected`.
- Any device in range can change the period: there is no pairing. A product
  should protect the write with `BT_GATT_PERM_WRITE_ENCRYPT` or
  `BT_GATT_PERM_WRITE_AUTHEN`.
