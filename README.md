# Sports Watch GT

A Pebble Round 2 (`gabbro`) watchface based on the Connect IQ watchface
[Infocal](https://apps.garmin.com/en-US/apps/c97c4e34-55e4-4601-b5c2-45763bc481a2)
by [Dam Vu Duy](https://github.com/RyanDam/Infocal).

<table>
  <tr>
    <td align="center"><img src="screenshots/default.png" alt="Sports Watch GT" width="260"><br><sub>24-hour, Celsius, default complications</sub></td>
    <td align="center"><img src="screenshots/12h-fahrenheit.png" alt="Sports Watch GT in 12-hour Fahrenheit mode" width="260"><br><sub>12-hour, Fahrenheit, single-digit hour</sub></td>
    <td align="center"><img src="screenshots/quiet-time.png" alt="Sports Watch GT in Quiet Time" width="260"><br><sub>Quiet Time: time, date and 12 o’clock battery</sub></td>
  </tr>
</table>

## Features

- **Stylized hatched hours and bold minutes** following the watch's 12-/24-hour
  time format.
- **Customisable date block** above the minutes: weekday + date, short month +
  two-digit year, or off (hides the text and red rule).
- **Five curved bezel complications**, an optional complication above the
  hour, and a replaceable centre block under the time. The 2 o'clock gap is
  reserved for the date/minutes block.
- **Quiet Time layout**: while Quiet Time is active, only the time, date and
  two dedicated complications are shown: the 12 o'clock top slot and above the
  hour. Both are configurable in settings (defaults: battery at 12 o'clock and
  empty above); all other complications remain blank, and normal settings
  return when Quiet Time ends.
- **Weather, sun times, units, phone battery, and alarms** from the Pebble
  app's plugin sources. No Internet permission or third-party API is used.
- **Settings page** with grouped complication choices, Quiet Time complication
  choices, date-block format, guide ring and hour hatching toggles, and
  text/marker/weather-icon colours.

## Available complications

Empty, Battery, Steps, High/low + rain chance, Wind, Next sun event, Date,
Day name, Month name, Temperature, Conditions, Distance, Calories, Active
minutes, Week number, Weather (conditions + icon), Feels like, UV index,
Humidity, Phone battery, and Next alarm.

Month name uses full month names. Complication choices are grouped into
Status, Time & Date, Weather, and Health categories.

## Build and run

```sh
pebble build
pebble install --emulator gabbro
pebble emu-app-config --emulator gabbro
```

Weather and sun times require Pebble mobile app 2.0.0 or later with a weather
location set in Pebble app → Settings → Weather. The `Location` permission is
required by the `weather/location` plugin source; the face does not use GPS or
request Internet access. Units and phone battery come from the Pebble app's
Preferences and Phone plugins.

## Settings

<img src="screenshots/settings-preview.jpg" alt="Settings page" width="380">

The config page is generated locally as a `data:` URI, so it works offline.
**Reset to defaults** restores the default layout; press **Save settings** to
apply changes to the watch.

## Power and data

- Quiet time minimizes the number of complications to reduce power usage
  over night.
- The face renders its static content into a single 8-bit frame cache. A
  normal minute tick only blits the cache and redraws the minute digits; the
  cache is rebuilt only when the hour, date, Quiet Time state, or a visible
  complication value changes, or immediately after saving settings.
- Hidden complications are not drawn or subscribed. Health metrics are queried
  at most every five minutes only when a health complication is visible. The
  battery listener is active only while `Battery` is visible in the current
  layout (normal settings, or the Quiet Time slots).
- PebbleKit JS subscribes to Pebble app weather, phone-battery, and units
  sources only while a visible complication needs them, unsubscribing when
  hidden. The watch stores the last weather payload so it still renders after
  a restart.
- There are no per-second or motion wakeups; the tick timer is minute-only.

## Weather icons

<img src="screenshots/weather-icons.png" alt="Weather icons" width="380">

Unknown conditions use the cloud icon.

## Development

Bezel labels use generated pre-rotated glyph atlases and the hatch glyph
comes from Infocal's source sheet. Regenerate them after changing the source
sheet or size:

```sh
# uses freetype-py from the Pebble SDK's Python environment
python3 tools/gen_bitmap_fonts.py
```

## Credits

Based on [Infocal](https://github.com/RyanDam/Infocal) by Dam Vu Duy (MIT).
Typeface: [Rajdhani](https://fonts.google.com/specimen/Rajdhani) by Indian Type
Foundry (SIL Open Font License, see `resources/fonts/source/OFL.txt`).
Pebble patterns from [TimeStylePebble](https://github.com/freakified/TimeStylePebble)
and pebble-mss. Weather and sun data come from the Pebble app's weather plugin.

## License

MIT. See [LICENSE](LICENSE).
