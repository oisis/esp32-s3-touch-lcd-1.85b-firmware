# Wi-Fi

[Back to the README](../README.md)

Open Settings, Wi-Fi, choose a network and type the password on the screen. The board uses
2.4 GHz networks. The firmware never starts an
access point or a web server.

If the saved network does not answer, the board tries five times, 12 seconds apart,
and then switches Wi-Fi off to save the battery. The same happens when a connection
is lost and does not come back within a minute. It does not switch Wi-Fi on again by
itself: open Settings, Wi-Fi, or restart the board. Without a saved network Wi-Fi is
on only while you look for one.

[Privacy and security](privacy.md) says how the password is stored.
