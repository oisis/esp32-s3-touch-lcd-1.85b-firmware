# Standby, BOOT and PWR

[Back to the README](../README.md)

> This is new and not in a release yet. It has not been tested on a board.

<img src="images/standby.gif" width="180" alt="Eyes closing and opening">

| BOOT | What it does |
| --- | --- |
| Short press | Standby. In standby it wakes the board. |
| Double press | Opens [dictation](dictation.md). |
| Hold for 5 seconds | Switches the board off. A press of BOOT starts it again. |

After 30 seconds without use the screen dims to 10 %. After 60 seconds, or after a short
press of BOOT, a pair of eyes closes and the board goes into standby with the screen off.

When you move the board in standby, the eyes open and blink. Touch the screen and
the view you left comes back; that first touch does nothing else. If nobody touches the
screen for 10 seconds, the eyes close again. After that the board has to lie still for
10 seconds before a movement opens them, so that it does not wake all the time in a pocket.

Music, the Remote connection, Wi-Fi and the clock keep running in standby.
[Tailscale](tailscale.md) disconnects and comes back when you use the board again. A video stops
and Gravity is paused. While a video plays, while you dictate, and in Gravity and Display Test, the
board does not dim or go into standby by itself.

Switching off closes the apps and unmounts the SD card first. The board then sleeps,
but it is not cut off from the battery.

## The PWR button

PWR sits above the USB connector and belongs to the power circuit. The
firmware cannot read it. On battery, hold it for 2 seconds to cut the power and for 1 second
to turn it on. It does not switch the board off while USB is connected, because USB keeps
the power circuit enabled. Hold it with USB connected and the board goes off when you
unplug the cable. BOOT works with and without USB.
