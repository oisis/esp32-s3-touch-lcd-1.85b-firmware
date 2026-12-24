# Standby, BOOT and PWR

[Back to the README](../README.md)

> New in version 1.2.0. On a board we checked the eyes and the way into standby, but not yet the
> BOOT button, waking by movement or how long the battery lasts.

<img src="images/standby.gif" width="180" alt="Eyes closing and opening">

| BOOT | What it does |
| --- | --- |
| Short press | Standby. In standby it wakes the board. |
| Double press | Opens [dictation](dictation.md). |
| Hold for 5 seconds | Switches the board off. A press of BOOT starts it again. |

After 15 seconds without use a pair of eyes opens on the screen and blinks every 5 seconds.
After 60 seconds the eyes close and stay closed, and the board goes into standby with the
screen off. Touch the screen or press BOOT while the eyes are open and the view you left comes
back; that first touch or press does nothing else. To skip the wait, press BOOT while a view is
shown: the eyes close at once.

When you move the board in standby, the eyes open too. If nobody touches the
screen for 10 seconds, they close again. After that the board has to lie still for
10 seconds before a movement opens them, so that it does not wake all the time in a pocket.

Music, the Remote connection, Wi-Fi and the clock keep running in standby.
[Tailscale](tailscale.md) disconnects and comes back when you use the board again. A video stops
and Gravity is paused. While a video plays, while you dictate, and in Gravity and Display Test, the
board shows no eyes and does not go into standby by itself. The same goes for the page with the
Tailscale login code.

Switching off closes the apps and unmounts the SD card first. The board then sleeps,
but it is not cut off from the battery.

## The PWR button

PWR sits above the USB connector and belongs to the power circuit. The
firmware cannot read it. On battery, hold it for 2 seconds to cut the power and for 1 second
to turn it on. It does not switch the board off while USB is connected, because USB keeps
the power circuit enabled. Hold it with USB connected and the board goes off when you
unplug the cable. BOOT works with and without USB.
