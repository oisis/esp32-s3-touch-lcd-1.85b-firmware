# Language, time zone and clock

[Back to the README](../README.md)

## Language

The interface is in English (default), German, Spanish, French, Polish or
Brazilian Portuguese. Choose it in Settings, Language. The board saves the choice
and restarts. These documents use the English names of apps, buttons and messages.
Native speakers have not checked the German, Spanish, French and Portuguese
texts yet; corrections are welcome. [Build from source](building.md#translations-and-fonts)
says how to correct them.

## Time zone

A new board shows the time in UTC. Open Settings, Language and tap the
**Time zone** button, pick a city and tap **Save**. The board saves the city and
restarts. Daylight saving time follows the rules of that city. City names are in
English in every language.

The city also sets the Wi-Fi country. Where ESP-IDF has no code for the country,
and with UTC, the board uses the world-safe setting `01`. It then only listens
on channels 12 and 13 while searching.

## Clock

At start the board sets its clock from the battery-backed RTC. On Wi-Fi it asks
Google Public NTP (`time.google.com`) every hour and corrects both. The RTC keeps
UTC; the screens show the time of the city chosen above.

The details view of [Watch](watch.md) names the time source: **RTC**, **SYNCED** after a network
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
