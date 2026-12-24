# Weather

[Back to the README](../README.md)

<img src="images/weather.png" width="180" alt="Weather">

The screen shows the city, date, conditions, temperature, humidity, wind speed and direction.
The city comes from the time zone. To choose another one, tap its name and search. The board
updates the weather every 15 minutes; the button in the upper right corner does it at once. Without
a connection you still see the last reading since the board started.

## Where the data comes from

Weather data by [Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0). City data
from [GeoNames](https://www.geonames.org/) (CC BY 4.0). The free service is for
non-commercial use. Whenever it is on Wi-Fi, the board asks Open-Meteo for the
weather every 15 minutes, even if you never open the app. It sends the
coordinates of the chosen city, or of the time zone's city, rounded to 0.01
degree. A search sends the text you type and the interface language. With UTC and
no chosen city it sends nothing.
