# Install, update and go back

[Back to the README](../README.md)

## Before you install

- **Check the exact model.** The ESP32-S3-Touch-LCD-1.85 and 1.85C are different
  boards. This firmware sets up the display, power and audio chips of the 1.85B only.
- **Check the battery.** The firmware writes the profile of the supplied 3.7 V,
  500 mAh battery to the BQ27220 gauge, as the factory application does. With a
  different battery the charge level is wrong.
- **There is no warranty.** You flash the board at your own risk. The firmware
  has been tested on one board. The [README](../README.md) says what is still untested in 1.2.0.

## Choose a way

There are two ways. Both need a USB **data** cable; some cables only charge.

| | In the browser | With esptool |
| --- | --- | --- |
| What you need | Chrome or Edge on a computer | Python 3 and a terminal |
| Backup of the current flash | No | Yes |
| Tested with this board | No | Yes |

## In the browser

[esptool-js](https://espressif.github.io/esptool-js/) is a web page by Espressif, the maker of
the chip. It does not work in Safari. It offers no backup, but you can always go back to
[Waveshare's image](#return-to-the-original-firmware).

1. Download `firmware.bin` from the
   [latest release](https://github.com/oisis/esp32-s3-touch-lcd-1.85b-firmware/releases/latest).
2. Connect the board with the USB cable. If the browser does not list it, hold BOOT while you
   connect the cable.
3. Open esptool-js, connect to the board, set the flash address to `0x0`, choose
   `firmware.bin` and start the program step. This deletes the saved settings and the
   Wi-Fi network.
4. When it is done, unplug the cable and plug it in again. On the board open Settings and choose the language,
   the Wi-Fi network and the time zone.

## With esptool

You need Python 3 and [esptool](https://docs.espressif.com/projects/esptool/) 5. On macOS and
Linux:

```sh
python3 -m venv esptool-env
. esptool-env/bin/activate
python -m pip install "esptool>=5,<6"
```

On Windows, run the last line only. Use the same terminal for the commands below.

Replace `<PORT>` with the serial port of the board, for example `/dev/cu.usbmodem101`
on macOS, `/dev/ttyACM0` on Linux or `COM5` on Windows. If no port appears, hold
BOOT while you connect the cable.

1. Save the whole flash, so that you can return to exactly what is on the board
   now. The file contains your Wi-Fi password, so keep it private.

   ```sh
   python -m esptool --chip esp32s3 --port <PORT> read-flash 0 0x1000000 backup.bin
   ```

2. Download `firmware.bin` from the
   [latest release](https://github.com/oisis/esp32-s3-touch-lcd-1.85b-firmware/releases/latest) and compare its SHA-256 with
   `SHA256SUMS`. Then write it. This deletes the saved settings and the Wi-Fi
   network.

   ```sh
   python -m esptool --chip esp32s3 --port <PORT> write-flash 0x0 firmware.bin
   ```

3. On the board open Settings and choose the language, the Wi-Fi network and the
   time zone.

## First steps

The desktop shows four icons per page; swipe left or right to change pages. Multimedia,
Games and Diagnostics are groups: tap one, turn the list with your finger and tap an app. The
button in the upper left corner goes back. In most other apps the same button takes you back to the desktop.

## Update and keep the settings

If this firmware is already on the board, write only the application. Settings,
Wi-Fi and wallpaper stay. Release notes say so if a version needs
the full image instead.

```sh
python -m esptool --chip esp32s3 --port <PORT> write-flash 0x20000 app.bin
```

## Return to the original firmware

Write your backup:

```sh
python -m esptool --chip esp32s3 --port <PORT> write-flash 0x0 backup.bin
```

Without a backup, use the current image and instructions from
[Waveshare](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B/tree/main/firmware).
