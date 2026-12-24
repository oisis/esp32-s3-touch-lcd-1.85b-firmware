# Firmware for the Waveshare ESP32-S3-Touch-LCD-1.85B

Turn the small round Waveshare board into a watch, a weather station, a music player and a
remote for your phone, with a few games. You set everything up on its touch screen: no app,
no account and no programming.

| <img src="docs/images/watch.png" width="180" alt="Watch"><br>Watch | <img src="docs/images/weather.png" width="180" alt="Weather"><br>Weather | <img src="docs/images/desktop.png" width="180" alt="Desktop"><br>Desktop | <img src="docs/images/standby.gif" width="180" alt="Eyes that blink and close"><br>Standby |
| :---: | :---: | :---: | :---: |

**[Download the latest release](https://github.com/oisis/esp32-s3-touch-lcd-1.85b-firmware/releases/latest)**
and follow the [installation guide](docs/install.md). You can go back to the original firmware
at any time.

It is free and open source. It runs on one board only: the **ESP32-S3-Touch-LCD-1.85B** with a
round 360 × 360 screen. The 1.85 and 1.85C are different boards.

## What it can do

- **[Watch](docs/watch.md)** with three faces. The clock sets itself over Wi-Fi.
- **[Weather](docs/weather.md)** for any city, without an account or a key.
- **[Photos, music and video](docs/multimedia.md)** from a microSD card.
- **[Remote](docs/remote.md)** over Bluetooth for YouTube, Spotify or another player on your
  phone or computer.
- **[Games](docs/games.md)**: 2048, a ball that you roll by tilting the board, and a lucky wheel.
- **[Wallpapers](docs/wallpaper.md)**, five built in or your own photo.
- **[USB disk](docs/sd-card.md)**: copy files to the card without taking it out.
- **[Wi-Fi](docs/wifi.md)** set up on the screen, with a QWERTY keyboard.
- **[Six languages](docs/language-and-time.md)**: English, German, Spanish, French, Polish and
  Brazilian Portuguese.
- **[Battery](docs/battery.md)** and [hardware tests](docs/diagnostics.md) for the screen,
  touch, microphones and motion sensor.
- **[Private](docs/privacy.md)**: no voice service, no telemetry, no hidden access point.

### New in version 1.2.0

On a board we checked that it starts, that the apps open, the menus and standby. The buttons,
dictation and the Tailscale login were only tested on a computer. If something does not work,
[version 1.1.0](https://github.com/oisis/esp32-s3-touch-lcd-1.85b-firmware/releases/tag/v1.1.0)
is still there.

- **[Standby with a face](docs/standby.md)**: after 15 seconds without use a pair of eyes opens and
  blinks. It closes before the screen goes dark and opens again when you move the board.
- **[Longer on battery](docs/battery.md)**: the processor sleeps in standby and Wi-Fi switches off
  when no network answers.
- **Menus that turn like a drum**: Settings, the app groups and the other lists have larger text,
  and every app in a group shows its icon.
- **[Light or dark theme](docs/themes.md)**: choose it in Settings, Theme.
- **Settings in one list**: brightness and volume have their own pages with a large slider.
- **[BOOT button](docs/standby.md)**: a short press for standby, a double press for dictation,
  5 seconds to switch off.
- **[Dictation](docs/dictation.md)**: records a command for a local AI that will come later.
- **[Tailscale](docs/tailscale.md)**: the board joins your private network after you scan a
  QR code.

## Screenshots

| <img src="docs/images/multimedia.png" width="180" alt="Multimedia"><br>Multimedia | <img src="docs/images/photos.png" width="180" alt="Photos"><br>Photos | <img src="docs/images/music.png" width="180" alt="Music"><br>Music | <img src="docs/images/video.png" width="180" alt="Video"><br>Video |
| :---: | :---: | :---: | :---: |
| <img src="docs/images/remote.png" width="180" alt="Remote"><br>Remote | <img src="docs/images/2048.png" width="180" alt="2048"><br>2048 | <img src="docs/images/gravity.png" width="180" alt="Gravity"><br>Gravity | <img src="docs/images/lucky-wheel.png" width="180" alt="Lucky Wheel"><br>Lucky Wheel |
| <img src="docs/images/settings.png" width="180" alt="Settings"><br>Settings | <img src="docs/images/settings-dark.png" width="180" alt="Settings in the dark theme"><br>Dark theme | <img src="docs/images/dictation.png" width="180" alt="Dictation"><br>Dictation | <img src="docs/images/tailscale.png" width="180" alt="Tailscale"><br>Tailscale |

The pictures show sample data. Standby, Dictation and Tailscale were drawn on a computer by the
firmware's own screen code; the others come from the board. The black ring was added.

## Install

You need the board, a USB data cable and a computer. The
[installation guide](docs/install.md) shows two ways: in the browser, or with a command-line
tool that also saves a backup of what is on the board now.

You install it at your own risk. It has been tested on one board, with the supplied
500 mAh battery.

## Documentation

| Start | Features | More |
| --- | --- | --- |
| [Install, update, go back](docs/install.md) | [Watch](docs/watch.md), [Weather](docs/weather.md), [Games](docs/games.md) | [Tailscale](docs/tailscale.md) |
| [Wi-Fi](docs/wifi.md) | [Photos, music, video](docs/multimedia.md), [Remote](docs/remote.md) | [Diagnostics](docs/diagnostics.md) |
| [Language, time zone, clock](docs/language-and-time.md) | [Theme](docs/themes.md), [Wallpaper](docs/wallpaper.md), [microSD card](docs/sd-card.md) | [Privacy and security](docs/privacy.md) |
| [Standby, BOOT and PWR](docs/standby.md) | [Dictation](docs/dictation.md), [Battery](docs/battery.md) | [Build from source](docs/building.md) |

Found a mistake, or a clumsy translation? Please open an
[issue](https://github.com/oisis/esp32-s3-touch-lcd-1.85b-firmware/issues).

## Licence

This is an unofficial, modified version of Waveshare's
[factory application](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B/tree/main/examples/factory).
It is not made, reviewed or supported by Waveshare or Espressif.

The source code is under the [Apache License 2.0](LICENSE), except for the parts
listed in [NOTICE](NOTICE). NOTICE also says where the pictures come from.

The binary images contain Espressif libraries whose licences allow use on
Espressif chips only. Weather data from the free Open-Meteo service is for
non-commercial use.

Waveshare, Espressif, M5Stack and other names belong to their owners and are used
here only to say what the firmware runs on and where its parts come from.
