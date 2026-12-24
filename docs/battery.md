# Battery

[Back to the README](../README.md)

<img src="images/battery.png" width="180" alt="Battery">

Battery is in the Diagnostics group. It shows the charge level, whether the battery charges, the
voltage, the current and the capacity. Switch between Overview and Details.

Connect the battery before USB. Readings without a battery, or after connecting
it to a running board, can be inaccurate. The temperature is that of the gauge,
not of the room.

## Saving power

To save the battery the processor slows down when it has little to do. The motion sensor
and the audio chips are off while no app needs them, except that standby uses the motion
sensor at a low rate. In standby on battery power the processor also sleeps between short
checks. On USB power it does not.

Wi-Fi switches itself off when [no network answers](wifi.md), and the screen goes dark in
[standby](standby.md).
