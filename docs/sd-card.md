# microSD card and USB disk

[Back to the README](../README.md)

## Prepare the card

Use a microSD card formatted as FAT32 and put the files in these folders:

| Folder | Files | App |
| --- | --- | --- |
| `photo/` | JPEG pictures | Photos |
| `music/` | MP3 files | Music |
| `video/` | AVI videos with MJPEG pictures, up to 360 × 360 | Video |

The board can format the card itself: see below.

## Use the board as a USB disk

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
