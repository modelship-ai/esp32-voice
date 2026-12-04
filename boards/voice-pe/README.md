# Home Assistant Voice PE

[The device](https://www.home-assistant.io/voice-pe/): an ESP32-S3 with 16 MB of flash and 8 MB of PSRAM, a second
processor for the microphones, a speaker, an LED ring, a centre button, a dial and a mute switch.

Flashing it replaces the original firmware. **Back that up first.**

## You need

- The device and a USB-C cable that carries data.
- A 2.4 GHz Wi-Fi network.
- An OpenAI API key, or a [server of your own](../../README.md#server).

## Build

From the repository's top folder:

```bash
uvx --python 3.12 --from esphome==2026.11.0b4 esphome compile boards/voice-pe/voice-pe.yaml
```

The image is `boards/voice-pe/.esphome/build/voice-pe/build/firmware.factory.bin`.

## Flash

Plug the device into the computer. The commands use Linux's `/dev/ttyACM0`; on macOS the port is `/dev/cu.usbmodem*`,
on Windows `COM3` or similar. If Linux refuses access, add yourself to the `dialout` group and log in again.

### The first time

1. Copy the whole flash to a file. It takes a few minutes. Keep the file private: it holds whatever the device had
   stored, a Wi-Fi password included.

   ```bash
   uvx --from esptool esptool --port /dev/ttyACM0 read-flash 0 0x1000000 voice-pe-original.bin
   ```

2. Erase the device and write the new firmware:

   ```bash
   uvx --from esptool esptool --port /dev/ttyACM0 erase-flash
   uvx --from esptool esptool --port /dev/ttyACM0 write-flash 0 boards/voice-pe/.esphome/build/voice-pe/build/firmware.factory.bin
   ```

3. Set it up from your phone: [the owner's guide](owner-guide.md).

### Updating

Write the new image **without erasing**, and the Wi-Fi, settings and password stay:

```bash
uvx --from esptool esptool --port /dev/ttyACM0 write-flash 0 boards/voice-pe/.esphome/build/voice-pe/build/firmware.factory.bin
```

There is no over-the-air update.

### Going back to the original firmware

```bash
uvx --from esptool esptool --port /dev/ttyACM0 write-flash 0 voice-pe-original.bin
```
