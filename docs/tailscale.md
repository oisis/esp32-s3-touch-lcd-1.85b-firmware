# Tailscale

[Back to the README](../README.md)

> New in version 1.2.0. On a board we checked that the client starts and has enough
> memory. The login and the connection have not been tested on a board yet.

<img src="images/tailscale-login.png" width="180" alt="Login with a QR code"> <img src="images/tailscale.png" width="180" alt="Connected">

[Tailscale](https://tailscale.com/) joins your devices into a private network over the Internet.
The board can join your network as one of them. It is off until you switch it on.

For now the board only joins: it shows its address and your other devices, and answers a ping if
your access rules allow it. No app uses the network yet, and the board offers no service in it.

It needs about 68 KB of free internal memory. While an app such as Remote takes too much of it,
Tailscale does not start and the screen says so.

## Log in

1. Connect the board to [Wi-Fi](wifi.md).
2. Open Settings, Tailscale and turn the switch on.
3. Scan the QR code with your phone and log in. Whoever scans the code first adds the board to
   their own network, so do not share a picture of it.
4. In the Tailscale console disable key expiry for the board if you do not want to log in again
   when the key expires. The board cannot renew its key by itself.

If the screen goes off during the login, touch it: the same login goes on.

## Keep it safe

- The keys are stored unencrypted in the flash, like the Wi-Fi password. Somebody with the board
  or a copy of its flash can join your network as this device. Give the board a tag and
  [access rules](https://tailscale.com/kb/1018/acls) that allow only what it needs, above all if you disable key expiry.
- **Log out** deletes the login from the board, but the old keys stay readable in the flash and stay valid.
  Remove the board in the Tailscale console as well. Erase the whole flash before you give the
  board away: see [Privacy and security](privacy.md).
- The board enforces the access rules of your network. It has no remote control, no web server and
  no update over the network.
- Messages on the serial port can contain names and addresses of your devices. Remove them before
  you post a log.

## When it does not connect

| Message | What to do |
| --- | --- |
| Waiting for Wi-Fi | Connect the board to Wi-Fi. |
| Not enough memory. Close other apps. | Close Remote and other apps. The board tries again by itself. |
| Connected, relay unavailable | The relay server does not answer. Direct connections may still work; the board restarts the connection after a few minutes. |
| Refused. Check the Tailscale console. | The device was removed, or its key has expired. Log out and log in again. |

The board disconnects in [standby](standby.md) and connects again when you use it. It appears in
the network only while its screen is on.

This uses [MicroLink](https://components.espressif.com/components/camm2325/microlink), an
unofficial client. It is not made or endorsed by Tailscale. We found no support for Tailnet Lock
in it.
