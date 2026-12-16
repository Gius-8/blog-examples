# Firmware updates over Bluetooth with MCUboot

The Bluetooth LE temperature sensor of [`nrf-ble-sensor`](../nrf-ble-sensor)
with **MCUboot** and over-the-air updates through **MCUmgr** (SMP over
Bluetooth). A phone sends a signed image with nRF Connect Device Manager;
MCUboot verifies the signature, swaps the images in test mode and reverts to
the previous version if the new one is not confirmed.

Compared with `nrf-ble-sensor`, the project adds:

| File | Change |
| --- | --- |
| `sysbuild.conf` | `SB_CONFIG_BOOTLOADER_MCUBOOT=y`: build MCUboot with the application |
| `prj.conf` | `CONFIG_NCS_SAMPLE_MCUMGR_BT_OTA_DFU=y`: MCUmgr, SMP Bluetooth transport, image and OS groups |
| `VERSION` | image version, used by the signing step and by `APP_VERSION_STRING` |
| `src/main.c` | prints `firmware <version>` after Bluetooth starts |

## Boards

Built with **nRF Connect SDK v3.4.2** for:

| Board | Default signature | Application | MCUboot |
| --- | --- | --- | --- |
| nRF52 DK (`nrf52dk/nrf52832`), tested | RSA-2048 | 144 908 B flash, 40 608 B RAM | 35 192 B |
| nRF52840 DK (`nrf52840dk/nrf52840`) | ECDSA P-256 | 158 500 B flash, 44 192 B RAM | 32 628 B |
| nRF54L15 DK (`nrf54l15dk/nrf54l15/cpuapp`) | Ed25519 | 171 124 B flash, 48 488 B RAM | 40 668 B |

All three use the swap-using-move mode.

## Build and flash

```bash
west build -p -b nrf52dk/nrf52832 -d build-52832 path/to/nrf-ble-dfu
west flash -d build-52832
```

`west flash` writes MCUboot and the signed application. The update package is
`build-52832/dfu_application.zip`.

## Signing key

Without a key, the build signs with the MCUboot debug key and prints
`WARNING: Using default MCUboot signing key file, this file is for debug use
only and is not secure!`. That key is public: anyone can sign an image that
your bootloader accepts. Generate your own key and keep it out of the
repository:

```bash
python3 bootloader/mcuboot/scripts/imgtool.py keygen -k keys/signing-key.pem -t rsa-2048
```

Then add to `sysbuild.conf`:

```ini
SB_CONFIG_BOOT_SIGNATURE_KEY_FILE="${APP_DIR}/keys/signing-key.pem"
```

Flash MCUboot again after changing the key: it embeds the public key.

## Update from the phone

1. Flash version 1.0.0. The log shows `firmware 1.0.0`.
2. Set `VERSION_MINOR = 1` in `VERSION` and build again.
3. Copy `dfu_application.zip` to the phone.
4. In nRF Connect Device Manager, connect to **Temp Sensor**, open Image,
   select the file and start the upload.
   - **Test only**: the device runs 1.1.0 after the reset and goes back to
     1.0.0 at the following reset, because nobody confirms the image.
   - **Test and Confirm**: the app confirms the image after the reset and
     1.1.0 stays.

Tested on the nRF52 DK with an iPhone: a 145 kB image uploaded at 27 kB/s.
Excerpt of the MCUboot log after a Test only upload:

```text
Secondary image: magic=good, swap_type=0x2
Swap type: test
Starting swap using move algorithm.
Image version: v1.1.0
```

## Notes

- The SMP service is open to any device in range: the nRF Connect SDK option
  selects `CONFIG_MCUMGR_TRANSPORT_BT_PERM_RW`, even with `CONFIG_BT_SMP=y`.
  To require authenticated pairing, set both `CONFIG_BT_SMP=y` and
  `CONFIG_MCUMGR_TRANSPORT_BT_PERM_RW_AUTHEN=y`; the device then needs a way to
  authenticate, such as a passkey.
- In a product the firmware should confirm itself after a self-test, with
  `boot_write_img_confirmed()` from `zephyr/dfu/mcuboot.h`.
- During an upload MCUmgr asks for a 7.5–11.25 ms connection interval
  (`MCUMGR_TRANSPORT_BT_CONN_PARAM_CONTROL`); the phone decides. The iPhone
  used 30 ms.
