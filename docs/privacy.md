# Privacy and security

[Back to the README](../README.md)

The firmware needs no account and has no telemetry or voice service. It never starts an access point or a
web server.

## Network connections

With [Tailscale](tailscale.md) off, which is the default, the firmware contacts only these servers:

| Server | When | What it receives |
| --- | --- | --- |
| `time.google.com` | Every hour on Wi-Fi | A time request |
| `api.open-meteo.com` | Every 15 minutes on Wi-Fi | Rounded coordinates of the city |
| `geocoding-api.open-meteo.com` | When you search for a city | The text you type and the language |

Each of them also sees your public IP address, as any server does. Bluetooth is on
only while Remote is open.

With Tailscale on, the board also contacts the control server and the relay servers of Tailscale
and, if those do not answer, Google's `stun.l.google.com`, which tells the board its public
address. It opens UDP port 51820 for the encrypted connections of the other devices.

## What the board stores

The Wi-Fi password is stored unencrypted in the board's flash. **Forget** stops
the board from using it but does not physically erase it. The Bluetooth keys of
[Remote](remote.md) and the keys of
[Tailscale](tailscale.md) are stored in the same way. With a copy of the flash somebody could pose as your
remote, so remove **ESP32-S3 Remote** from your phone and computer when you no longer
have the board. Before giving the board away, erase the whole flash with
`python -m esptool --chip esp32s3 --port <PORT> erase-flash`. This also removes
the firmware and your wallpaper photo.

A dictation stays in RAM and is wiped when you leave the screen.
