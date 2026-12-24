# Remote

[Back to the README](../README.md)

<img src="images/remote.png" width="180" alt="Remote">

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
