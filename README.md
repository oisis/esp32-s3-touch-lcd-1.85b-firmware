# Firmware for the Waveshare ESP32-S3-Touch-LCD-1.85B

An unofficial firmware for one board: the round 360 × 360 **ESP32-S3-Touch-LCD-1.85B**
with 16 MB flash and 8 MB PSRAM. It is a modified version of Waveshare's
[factory application](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B/tree/main/examples/factory).
It is not made, reviewed or supported by Waveshare or Espressif.

What differs from the factory application:

- No voice chat, no access point and no web server. The board joins Wi-Fi
  networks that you choose on its screen.
- The interface is in English, German, Spanish, French, Polish or Brazilian Portuguese.
- The microSD card works as a USB disk and can be formatted on the board.
- Weather comes from Open-Meteo, for any city you search for.
- You can choose the time zone and the wallpaper, or use your own photo as wallpaper.
- The clock can be set from a computer over USB.
- Test apps, media apps and games are in three groups on the desktop.
- The board can be a Bluetooth remote for the player on your phone or computer.
- The Badge app is gone.

## Screenshots

These pictures come from the board. The photo, the music, the video and
the connection in Remote are samples, and the black ring was added afterwards. [Apps](#apps) describes what each app does.

| <img src="docs/images/desktop.png" width="180" alt="Desktop"><br>Desktop | <img src="docs/images/weather.png" width="180" alt="Weather"><br>Weather | <img src="docs/images/watch.png" width="180" alt="Watch"><br>Watch | <img src="docs/images/settings.png" width="180" alt="Settings"><br>Settings |
| :---: | :---: | :---: | :---: |
| <img src="docs/images/multimedia.png" width="180" alt="Multimedia"><br>Multimedia | <img src="docs/images/photos.png" width="180" alt="Photos"><br>Photos | <img src="docs/images/music.png" width="180" alt="Music"><br>Music | <img src="docs/images/remote.png" width="180" alt="Remote"><br>Remote |
| <img src="docs/images/games.png" width="180" alt="Games"><br>Games | <img src="docs/images/2048.png" width="180" alt="2048"><br>2048 | <img src="docs/images/gravity.png" width="180" alt="Gravity"><br>Gravity | <img src="docs/images/lucky-wheel.png" width="180" alt="Lucky Wheel"><br>Lucky Wheel |
| <img src="docs/images/diagnostics.png" width="180" alt="Diagnostics"><br>Diagnostics | <img src="docs/images/battery.png" width="180" alt="Battery"><br>Battery | <img src="docs/images/sensor.png" width="180" alt="Sensor"><br>Sensor | <img src="docs/images/mic-test.png" width="180" alt="Mic Test"><br>Mic Test |
| <img src="docs/images/wallpaper.png" width="180" alt="Wallpaper"><br>Wallpaper | <img src="docs/images/video.png" width="180" alt="Video"><br>Video | <img src="docs/images/touch-test.png" width="180" alt="Touch Test"><br>Touch Test | <img src="docs/images/button-test.png" width="180" alt="Button Test"><br>Button Test |

## Before you install

- **Check the exact model.** The ESP32-S3-Touch-LCD-1.85 and 1.85C are different
  boards. This firmware sets up the display, power and audio chips of the 1.85B only.
- **Check the battery.** The firmware writes the profile of the supplied 3.7 V,
  500 mAh battery to the BQ27220 gauge, as the factory application does. With a
  different battery the charge level is wrong.
- **There is no warranty.** You flash the board at your own risk. The firmware
  has been tested on one board.

## Install

You need a USB data cable, Python 3 and
[esptool](https://docs.espressif.com/projects/esptool/) 5. On macOS and Linux:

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

2. Download `firmware.bin` from the release and compare its SHA-256 with
   `SHA256SUMS`. Then write it. This deletes the saved settings and the Wi-Fi
   network.

   ```sh
   python -m esptool --chip esp32s3 --port <PORT> write-flash 0x0 firmware.bin
   ```

3. On the board open Settings and choose the language, the Wi-Fi network and the
   time zone.

### Update and keep the settings

If this firmware is already on the board, write only the application. Settings,
Wi-Fi and wallpaper stay. Release notes say so if a version needs
the full image instead.

```sh
python -m esptool --chip esp32s3 --port <PORT> write-flash 0x20000 app.bin
```

### Return to the original firmware

Write your backup:

```sh
python -m esptool --chip esp32s3 --port <PORT> write-flash 0x0 backup.bin
```

Without a backup, use the current image and instructions from
[Waveshare](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B/tree/main/firmware).

## Build

You need Git, Bash and Docker. The script downloads the ESP-IDF v5.5.4 image
(several gigabytes) and builds everything in it:

```sh
scripts/build.sh
```

The results are `dist/firmware.bin` for address `0x0` and `dist/app.bin` for
address `0x20000`. Set `BUILD_HOST` to an SSH host name to build on another
computer. The script then copies the source to `~/workspace/ws185b-firmware` there
(`BUILD_DIR` changes the folder) and deletes everything else in it. With ESP-IDF v5.5.4 installed, `idf.py set-target esp32s3` and
`idf.py build` work too.

`scripts/test_host.sh` runs the tests that need no board. It needs a C compiler
and, in `CJSON_DIR`, the folder with `cJSON.c`, for example
`$IDF_PATH/components/json/cJSON`.

## Apps

The desktop shows four icons per page. Swipe left or right to change pages. An app
opened from a group returns to it when you leave the app.

| App | Function | Operation and requirements |
| --- | --- | --- |
| Settings | Adjust brightness/volume, set up Wi-Fi, choose the language, time zone and wallpaper, inspect SD card/device information and use the card as a USB disk | Drag the sliders; networks are chosen on the device (Settings, Wi-Fi); scroll longer pages vertically; the USB disk and format buttons are at the bottom of Settings, SD card. |
| Diagnostics | Group: Display Test, Battery, Touch Test, Sensor, Mic Test and Button Test | Tap a tile; tap the upper-left back button or press BOOT to return to the desktop. |
| Display Test | Cycle full-screen red, green, blue, yellow and white to inspect the display | Each color lasts one second; double-tap the screen or press BOOT to exit. |
| Battery | Show charge level, charging/discharging state, voltage, current and capacity data | Switch between Overview and Details; connect the battery before USB. |
| Touch Test | Draw touch trails to check coordinates and continuity | Draw on the screen; use the clear button to start again; tap the upper-left back button or press BOOT to exit. |
| Sensor | Read RTC date/time and QMI8658 three-axis acceleration/angular velocity | Readings update automatically; move the board to observe motion values; no network required. |
| Mic Test | Show separate microphone meters, record and play back each channel | Tap Record for up to five seconds, or Stop to finish early; use MIC1/MIC2 to play each recording; no SD card required. |
| Button Test | Check BOOT input state and valid press counts | Press and release BOOT to obtain PASS; tap Test again to reset; BOOT is the test input in this app. |
| Multimedia | Group: Photos, Music, Video and Remote | As in Diagnostics. |
| Photos | View full-screen JPEG images from the SD card | Put images in `photo/`; swipe left/right to change images and up from the bottom edge to exit. |
| Music | Play MP3 files from the SD card with track, progress and duration information | Put files in `music/`; use play/pause, previous and next controls; adjust volume in Settings. |
| Video | Play AVI/MJPEG videos from the SD card | Put files in `video/` and select a list entry; tap the playback area to stop and return to the list; video audio tracks are not played. |
| Remote | Control the player on a phone or computer over Bluetooth | Pair the board first, see [Remote](#remote); play/pause, previous, next and volume. |
| Weather | Show city, date, conditions, temperature, humidity, wind speed and direction | Requires Internet; the city comes from the time zone, or tap its name and search for another one; updated every 15 minutes; tap the upper-right refresh button to update now; readings already fetched during the current session remain available offline. |
| Games | Group: 2048, Gravity and Lucky Wheel | As in Diagnostics. |
| 2048 | Merge numbered tiles and track score/best score | Swipe in four directions on the board; use the upper-right restart button or upper-left back button. |
| Gravity | Roll a ball over the coins by tilting the board | Hold the board still during calibration, then tilt it; press BOOT to recalibrate or tap back to exit. |
| Lucky Wheel | Full-screen wheel that randomly selects a number | Tap SPIN; use Options for 2 to 18 choices; no network or SD card required. |
| Watch | Analog clock with time/date and synchronization status | Tap to cycle three views; RTC restores time at boot and network synchronization updates RTC; swipe up from the bottom edge or press BOOT to exit. |

For media, insert a FAT32 microSD card with JPEG images in `photo/`, MP3 files in
`music/` and AVI/MJPEG videos in `video/` (frames up to 360 × 360, played without
sound). A damaged AVI file can make the board restart. Online features need 2.4 GHz
Wi-Fi.

## Wi-Fi

Choose the network on the device (Settings, Wi-Fi). The firmware never starts an
access point or a web server.

The Wi-Fi password is stored unencrypted in the board's flash. **Forget** stops
the board from using it but does not physically erase it. The Bluetooth keys of
[Remote](#remote) are stored in the same way. With a copy of the flash somebody could pose as your
remote, so remove **ESP32-S3 Remote** from your phone and computer when you no longer
have the board. Before giving the board away, erase the whole flash with
`python -m esptool --chip esp32s3 --port <PORT> erase-flash`. This also removes
the firmware and your wallpaper photo.

## USB disk

A computer can use the SD card as a USB disk. This has been tested with macOS;
Windows and Linux should work too. Open Settings, SD card and tap
**Use as USB disk**, or tap **Show** in the window that appears when you connect a
computer. The board restarts into a screen that does nothing else.

Eject the disk on the computer before you unplug the cable or tap **Finish**.
The board then restarts to the desktop.

- The card must be formatted as FAT32. To format it on the board, open Settings, SD card and tap
  **Format card**, then confirm. This deletes every partition and file and creates one partition
  named `esp32s3`. Nothing else in the firmware formats the card.
- The computer can read and change everything on the card, including deleted
  files that can still be recovered.
- Transfers run at about 0.7 MB/s (writing) to 0.9 MB/s (reading).
- The serial port is not available in this mode: no flashing, logs or time over USB.
- A computer that goes to sleep ends the mode after 10 seconds.

## Language

The interface is in English (default), German, Spanish, French, Polish or
Brazilian Portuguese. Choose it in Settings, Language. The board saves the choice
and restarts. This file uses the English names of apps, buttons and messages.
Native speakers have not checked the German, Spanish, French and Portuguese
texts yet; corrections are welcome.

English and Polish are in `components/app_support/ui_text.def`, the other
languages in `ui_text_de.def`, `ui_text_es.def`, `ui_text_fr.def` and
`ui_text_pt.def` next to it. To correct a translation, edit the text in its file
and run `scripts/test_host.sh`. It reports missing texts, letters that the fonts
lack, and texts too long for the program's buffers. It does not measure the width
on the screen, so check that there.

The built-in LVGL fonts have no accented letters, so
`components/app_support/fonts/` holds small fonts that add them and fall back to
the built-in fonts for everything else. They are
generated from Montserrat with `scripts/gen_fonts.sh`, which is run by hand and
is not part of the build. Montserrat is licensed under the SIL Open Font License
1.1; see `components/app_support/fonts/OFL-Montserrat.txt`.

## Time zone

A new board shows the time in UTC. Open Settings, Language and tap the
**Time zone** button, pick a city and tap **Save**. The board saves the city and
restarts. Daylight saving time follows the rules of that city. City names are in
English in every language.

The city also sets the Wi-Fi country. Where ESP-IDF has no code for the country,
and with UTC, the board uses the world-safe setting `01`. It then only listens
on channels 12 and 13 while searching.

## Weather

Weather data by [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0). City data
from [GeoNames](https://www.geonames.org/) (CC BY 4.0). The free service is for
non-commercial use. Whenever it is on Wi-Fi, the board asks Open-Meteo for the
weather every 15 minutes, even if you never open the app. It sends the
coordinates of the chosen city, or of the time zone's city, rounded to 0.01
degree. A search sends the text you type and the interface language. With UTC and
no chosen city it sends nothing.

## Wallpaper

Settings, Wallpaper offers five generated pictures and one photo of your own. To
use a photo, open **Photos** in Multimedia, tap the picture and tap **Set as wallpaper**. The
photo is stored in the 4 MB `assets` flash partition, which the board formats on
first use if it holds no valid file system.

Pictures saved by the Badge app of the factory application stay in that partition,
but this firmware does not show them. Erasing the whole flash removes them.

## Remote

YouTube and Spotify do not run on this board. Remote controls them, or any other
player that answers to media keys, on your phone or computer. The sound stays there.
The board needs no account and no Wi-Fi for this.

To pair, open **Remote** in Multimedia, open the Bluetooth settings of the phone or
computer and choose **ESP32-S3 Remote**. After that it connects each time you open
the app. Bluetooth is off while the app is closed.

- The board remembers three devices and connects to one at a time. A fourth one replaces
  the oldest.
- To add a device, tap **Pair new**. If the first device keeps connecting, turn its
  Bluetooth off for a moment.
- **Forget** deletes all pairings from the board. Remove **ESP32-S3 Remote** on the
  phone or computer as well, or it will not pair again.
- Pairing needs no code. If the board says **Connected** and your device does not,
  somebody else has paired with it: tap **Pair new**, then **Forget**.
- While the app is open, devices nearby can see the name and the fixed Bluetooth address
  of the board. A paired device can also read its battery level.
- The title and artist can only come from an iPhone or iPad. Other systems do not send
  them to a Bluetooth remote.
- Remote has been tested with Linux only. Which buttons work depends on the player.

This firmware is not made or endorsed by YouTube, Google, Spotify or Apple.

## Lucky Wheel

Tap **SPIN** in the center. The wheel turns in a random direction for 2.4 to 3.6
seconds, and every number has the same chance. Tap **Options** to choose 2 to 18
numbers (8 by default); the choice lasts until the board restarts. To leave, choose
**Exit**, swipe up from the bottom edge or press BOOT.

## Watch

Tap to change between the plain dial, the dial with time and date, and the hands
alone. Swipe up from the bottom edge or press BOOT to leave.

At start the board sets its clock from the battery-backed RTC. On Wi-Fi it asks
Google Public NTP (`time.google.com`) every hour and corrects both. The RTC keeps
UTC; the screens show the time of the city chosen in [Time zone](#time-zone).

The details view names the time source: **RTC**, **SYNCED** after a network
correction, or **USB**. If no source has set the time, it shows
**Waiting for time**. The RTC is used only after this firmware has set it, so after
an update from the factory application connect to Wi-Fi once or set the time over
USB.

### Setting the time over USB

Without Wi-Fi, connect the board to a computer with a correct clock and run
`scripts/set_time.sh` (add the port, for example `/dev/ttyACM0`, if there are
several). The script needs `python3` and does not restart the board. The details
view then shows **USB** as the time source. Once SNTP has set the clock, the
board ignores the time from the computer.

## Screen

After 30 seconds without use the screen dims to 10 %, and after 60 seconds it
goes dark. A touch or BOOT turns it back on; that first touch or press does
nothing else. Music, the Remote connection, Wi-Fi and the clock keep running.
The screen stays on while a video plays, and in Gravity and Display Test.

## Battery

Connect the battery before USB. Readings without a battery, or after connecting
it to a running board, can be inaccurate. The temperature is that of the gauge,
not of the room.

## Network connections

The firmware contacts only these servers:

| Server | When | What it receives |
| --- | --- | --- |
| `time.google.com` | Every hour on Wi-Fi | A time request |
| `api.open-meteo.com` | Every 15 minutes on Wi-Fi | Rounded coordinates of the city |
| `geocoding-api.open-meteo.com` | When you search for a city | The text you type and the language |

Each of them also sees your public IP address, as any server does. Bluetooth is on
only while Remote is open.

## Licences

The source code is under the [Apache License 2.0](LICENSE), except for the parts
listed in [NOTICE](NOTICE). NOTICE also says where the pictures come from.

The binary images contain Espressif libraries whose licences allow use on
Espressif chips only. Weather data from the free Open-Meteo service is for
non-commercial use.

Waveshare, Espressif, M5Stack and other names belong to their owners and are used
here only to say what the firmware runs on and where its parts come from.
