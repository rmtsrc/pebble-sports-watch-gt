# Sports Watch GT

A Pebble Round 2 (`gabbro`) watchface based on the Connect IQ
watchface [Infocal](https://apps.garmin.com/en-US/apps/c97c4e34-55e4-4601-b5c2-45763bc481a2) by [Dam Vu Duy](https://github.com/RyanDam/Infocal).

![Sports Watch GT](screenshots/default.png)

<sub>24-hour, Celsius, default complications</sub>

![Sports Watch GT in 12-hour Fahrenheit mode](screenshots/12h-fahrenheit.png)

<sub>12-hour, Fahrenheit, single-digit hour</sub>

The face keeps Infocal's signature look — huge hatched hour digits, small
minutes under a red rule, a slim guide ring and curved complications around
the bezel — while adapting it to the 260 × 260 colour Pebble Round 2 display.

## Features

- **Big hatched hours** in the centre, drawn with the original Rajdhani
  typeface. A leading zero is shown in 24-hour mode; 12-hour mode uses a
  single digit (no leading zero) and follows the watch's time-format setting.
  The hatching is Infocal's own triangular glyph from the original font sheet.
- **Bold Rajdhani minutes** to the right under a red rule, with the
  three-letter weekday and day of the month above it.
- **Phone connection indicator** — a small accent-coloured dot appears
  centred in the gap between the guide ring and the hours when the watch
  loses its link to the phone. It disappears again when the phone reconnects.
- **Quiet Time aware** — while the watch's Quiet Time is active, only the
  time and weekday/date are shown. The guide ring, hour markers, other
  complications and weather are hidden, and their data is not refreshed.
  This cuts redraws and health/battery lookups, reducing battery use while
  Quiet Time is active.
- **Current conditions** under the time by default: condition text,
  temperature, and a drawn weather icon. This centre block can be replaced
  with any other complication.
- **Optional complication above the hour** (empty by default).
- **Five curved, configurable complications** around the bezel. The 2 o'clock
  gap is used by the weekday/date/minutes block, matching Infocal's digital
  layout.
- **Weather + next sun event** from the Pebble app's weather plugin via
  PebbleKit JS, with no third-party API or internet permission needed by the
  face. Feels-like temperature, UV index and humidity are available as
  complications too. The sun complication automatically switches between the
  next sunrise and the next sunset.
- **Units follow the Pebble app**: temperature, distance and wind units use
  the user's system unit settings. Phone battery is available as a
  complication, and the watch's next enabled alarm can be shown too.
- **Settings page** for choosing each complication, customising the date
  block above the minutes (weekday + date, short month + two-digit year, or
  off to hide the text and red rule), toggling the guide ring and hour
  hatching, and choosing text, marker/date rule and weather-icon colours from
  the Pebble OS accent palette. Defaults are white text, red markers/rule and
  yellow weather icon.
- The bezel labels use Rajdhani SemiBold glyphs pre-rendered at 3° rotation
  steps from -90° to +90° — mirroring Infocal's per-angle font pages — and
  packed into small 2-bit anti-aliased atlases, so they are drawn unrotated
  instead of being rotated pixel-by-pixel at draw time. Every label, including
  12 and 6 o'clock, follows the bezel curve with each glyph rotated to the
  tangent at its position. The guide ring opens by about 15 px at each red
  marker and is omitted entirely between 1 and 3 o'clock, matching Infocal's
  digital layout.

The heart-rate history arc from the original watchface is omitted because the
Pebble Round 2 has no heart-rate sensor.

## Available complications

Empty, Battery, Steps, High/low + rain chance,
Wind, Next sun event, Date, Day name, Month name, Temperature, Conditions,
Distance, Calories, Active minutes, Week number, Weather (conditions + icon),
Feels like, UV index, Humidity, Phone battery, and Next alarm. Month name uses
the full month name. In the settings page the complications are grouped into
Status, Time & Date, Weather and Health categories.

## Build and run

The project targets the `gabbro` platform and has no external dependencies.

```sh
cd sports-watch-gt
pebble build
pebble install --emulator gabbro
```

Open the settings page in the emulator with:

```sh
pebble emu-app-config --emulator gabbro
```

The settings page is generated locally in PebbleKit JS as a `data:` URI, so
it works without hosting anything. When `pebble emu-app-config` serves it
through the emulator's localhost URL, the page uses the supplied
`return_to` callback so **Save settings** works in a normal browser.

Weather and sun times require the Pebble mobile app 2.0.0 or later and a
weather location set in the Pebble app (Settings → Weather). The face asks
for the `Location` permission because the `weather/location` plugin source
requires it; it does not use the phone's GPS or request internet access.
To choose where the weather comes from, change the weather provider in the
Pebble app's weather settings. Unit preferences and phone battery come from
the Pebble app's built-in Preferences and Phone plugins.

## Settings page

<img src="screenshots/settings-preview.jpg" alt="Settings page" width="400">

The preview uses the same Rajdhani faces and the same layout as the watchface,
including the ring gaps, bold minutes and the above/below centre blocks.
**Reset to defaults** restores every control to the original layout; press
**Save settings** afterwards to apply it to the watch.

## How the data gets to the watch

- PebbleKit JS subscribes to the Pebble app's `weather/location` source, so
  the phone app's built-in weather plugin (or whichever weather plugin the
  user prefers) supplies the data. The face itself has no Internet permission
  and never contacts a weather service.
- The phone JS converts temperature/high/low/feels-like to °C, wind to km/h,
  maps the plugin's condition codes onto the face's icon codes, passes UV
  index and humidity, derives day/night from today's sunrise and sunset, and
  finds the next future sunrise and sunset from the plugin's sun timestamps.
  Those go to the watch over AppMessage.
- PebbleKit JS also subscribes to `preferences/units`, which supplies the
  user's temperature, distance and wind-speed units, and to
  `phone/phone_state`, which supplies the phone battery level.
- The next sun event is sent as Unix minutes (UTC) and displayed in the
  watch's local time; the sun complication switches from sunset to the next
  sunrise automatically once sunset has passed.
- The phone side keeps no weather cache of its own: the Pebble app's plugin
  updates the subscription, and the watch stores the last payload in
  persistent storage so the face still has data after a restart or without a
  phone connection while an update is pending.
- Tap **Save settings** in the config page to send the complication choices
  back to the watch over AppMessage.

## Low-power redraws

Pebble redraws the whole window whenever any layer is marked dirty, so the
face uses a single full-screen layer and caches the mostly-static part of it:

- The ring, bezel labels, hatch, hours, date and the above/below complications
  are rendered once into an 8-bit static frame cache. A normal minute tick
  just blits that cached frame and draws the minute digits; it does not reload
  the bezel atlases or re-render the other elements.
- The cache is rebuilt only on the minute tick when the hour, the date, Quiet
  Time or a visible complication value changed, or immediately when settings
  are saved from the config page.

Complication strings are cached, so incoming weather or health data that does
not change the visible text leaves the face untouched. Weather, phone battery,
Bluetooth connection, Quiet Time and focus changes all just mark the face as
pending; they are coalesced into the next minute tick so automatic repaints
happen at most once per minute. During Quiet Time complication data is not
read or rebuilt, and hidden complication updates do not schedule a repaint.
Health metrics are queried at most once every five minutes, battery state is
delivered by the battery service callback instead of being polled, and
identical weather or phone-battery messages do not write to persistent
storage. There are no per-second or motion wakeups; the tick timer is
subscribed to minutes only.

## Project layout

```
src/c/
  main.c            app, services, AppMessage, persistence
  face.c            watchface layout and bezel rendering
  font.c/.h  Rajdhani fonts, pre-rotated bezel atlases, hatch bitmap
  bezel_font_data.h generated bezel glyph metrics/resources
  complications.c   complication value formatting
  weather.c/.h      weather/sun state and formatting
  phone.c/.h        persisted phone battery state
  icons.c/.h        drawn weather icons
  settings.c/.h     persisted settings, unit preferences and defaults
src/pkjs/
  index.js          weather plugin subscription, configuration page plumbing
  config_page.js    generated settings page
resources/fonts/source/
  Rajdhani-SemiBold.ttf  the Rajdhani face used by Infocal
  OFL.txt                SIL Open Font License
resources/images/
  bz_a*.png         pre-rotated bezel glyph atlases (61 angles)
  hatch.png         Infocal's hatch glyph
tools/
  gen_bitmap_fonts.py  regenerates the bezel atlases and the hatch bitmap
```

Regenerate the bezel atlases after changing the source sheet or size:

```sh
# uses freetype-py from the Pebble SDK's Python environment
python3 tools/gen_bitmap_fonts.py
```

## Weather icons

The face draws icons for the weather plugin's condition codes:

<img src="screenshots/weather-icons.png" alt="Weather icons" width="400">

**Unknown conditions** — cloud

## Credits

- [**Infocal**](https://github.com/RyanDam/Infocal) by Dam Vu Duy — the original watchface and visual
  language this project is based on (MIT).
- [**Rajdhani**](https://fonts.google.com/specimen/Rajdhani) by Indian Type Foundry — the typeface used for the clock and
  bezel labels (SIL Open Font License, see
  `resources/fonts/source/OFL.txt`).
- [**TimeStylePebble**](https://github.com/freakified/TimeStylePebble) and **pebble-mss** — Pebble patterns for settings,
  AppMessage weather and complication handling.
- Weather and sun data from the Pebble app's weather plugin (the built-in
  provider, or any installed weather plugin the user prefers).

## License

MIT. See [LICENSE](LICENSE).
