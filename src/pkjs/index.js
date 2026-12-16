var configPage = require('./config_page');

var SETTINGS_CACHE_KEY = 'sports_watch_gt_settings';

var CONFIG_SNAPSHOT_TIMEOUT_MS = 1200;

var pendingConfig = null;
var weatherSubscription = null;
var lastWeatherDict = null;

function clone(obj) {
  return JSON.parse(JSON.stringify(obj));
}

function loadSettings() {
  var settings = clone(configPage.DEFAULTS);
  try {
    var raw = localStorage.getItem(SETTINGS_CACHE_KEY);
    if (raw) {
      var saved = JSON.parse(raw);
      for (var key in saved) {
        if (Object.prototype.hasOwnProperty.call(saved, key)) {
          settings[key] = saved[key];
        }
      }
    }
  } catch (err) {
    console.log('Could not read cached settings: ' + err);
  }
  return settings;
}

function cacheSettings(settings, merge) {
  var out = merge ? loadSettings() : {};
  for (var key in settings) {
    if (Object.prototype.hasOwnProperty.call(settings, key)) {
      out[key] = settings[key];
    }
  }
  localStorage.setItem(SETTINGS_CACHE_KEY, JSON.stringify(out));
  return out;
}

function openConfig(settings) {
  var html = configPage.buildHtml(settings || loadSettings());
  var url = 'data:text/html;charset=utf-8,' + encodeURIComponent(html);
  Pebble.openURL(url);
}

function requestConfigSnapshot() {
  pendingConfig = { timer: setTimeout(function () {
    var pending = pendingConfig;
    pendingConfig = null;
    openConfig(loadSettings());
    if (pending) {
      clearTimeout(pending.timer);
    }
  }, CONFIG_SNAPSHOT_TIMEOUT_MS) };

  Pebble.sendAppMessage({ ConfigRequest: 1 }, function () {
    console.log('Asked watch for its settings');
  }, function () {
    console.log('Watch did not accept the settings request');
    if (pendingConfig) {
      clearTimeout(pendingConfig.timer);
      pendingConfig = null;
      openConfig(loadSettings());
    }
  });
}

// ------------------------------------------------------------------ weather
//
// Weather comes from the Pebble app's weather plugin (`weather/location`):
// the built-in weather source or whichever weather plugin the user prefers.
// This face never talks to a third-party weather service itself and holds no
// Internet permission. The plugin platform handles fetching and caching
// weather on the phone; the watch keeps its own persisted copy for offline
// launches and instant display.

function textOf(property) {
  if (!property) return null;
  if (property.shortText && typeof property.shortText.text === 'string') {
    return property.shortText.text;
  }
  if (property.longText && typeof property.longText.text === 'string') {
    return property.longText.text;
  }
  return null;
}

function numericOf(property) {
  if (!property) return null;
  if (property.numericValue &&
      typeof property.numericValue.value === 'number') {
    return {
      value: property.numericValue.value,
      unit: property.numericValue.unit || ''
    };
  }
  var text = textOf(property);
  if (text !== null) {
    var match = /-?\d+(?:\.\d+)?/.exec(text);
    if (match) {
      return { value: parseFloat(match[0]), unit: '' };
    }
  }
  return null;
}

function timestampOf(property) {
  if (property && property.timestamp &&
      typeof property.timestamp.value === 'number') {
    return property.timestamp.value;
  }
  return null;
}

function seriesTimestamps(property) {
  var series = property && property.series;
  if (!series || !series.timestamp ||
      !Array.isArray(series.timestamp.values)) {
    return [];
  }
  return series.timestamp.values;
}

function toCelsius(value, unit) {
  if (unit === '°F' || unit === 'F') {
    return (value - 32) * 5 / 9;
  }
  return value;
}

function toKph(value, unit) {
  switch (unit) {
    case 'm/s':
      return value * 3.6;
    case 'mph':
      return value * 1.609344;
    case 'knots':
    case 'kn':
      return value * 1.852;
    default:
      return value;
  }
}

// The plugin's condition codes, matching the WeatherCondition enum in
// src/c/weather.h. Unknown falls through to the generic WEATHER/cloud view.
var CONDITION_CODES = {
  unknown: 0,
  sun: 1,
  partly_cloudy: 2,
  cloudy: 3,
  light_rain: 4,
  heavy_rain: 5,
  light_snow: 6,
  heavy_snow: 7,
  rain_and_snow: 8
};

function nextFutureTimestamp(values, nowSec) {
  for (var i = 0; i < values.length; i++) {
    var value = values[i];
    if (typeof value === 'number' && value > nowSec) {
      return value;
    }
  }
  return -1;
}

function nextSunTimestamp(todayProperty, dailyProperty, nowSec) {
  var next = nextFutureTimestamp(seriesTimestamps(dailyProperty), nowSec);
  if (next > 0) {
    return next;
  }
  var today = timestampOf(todayProperty);
  if (today === null) {
    return -1;
  }
  // Daily series unavailable: roll today's event into the future. A DST
  // change can shift this by an hour until the next plugin update.
  while (today <= nowSec) {
    today += 86400;
  }
  return today;
}

function conditionOf(properties) {
  var code = textOf(properties.condition_code);
  if (code) {
    var key = code.trim().toLowerCase();
    if (Object.prototype.hasOwnProperty.call(CONDITION_CODES, key)) {
      return CONDITION_CODES[key];
    }
  }
  // Fallback for a provider that only supplies readable condition text.
  var text = (textOf(properties.condition) || '').toLowerCase();
  if (text) {
    if (text.indexOf('sleet') >= 0 || text.indexOf('rain and snow') >= 0 ||
        text.indexOf('rain-and-snow') >= 0) {
      return CONDITION_CODES.rain_and_snow;
    }
    if (text.indexOf('thunder') >= 0) {
      return CONDITION_CODES.heavy_rain;
    }
    if (text.indexOf('snow') >= 0) {
      return CONDITION_CODES.light_snow;
    }
    if (text.indexOf('rain') >= 0 || text.indexOf('drizzle') >= 0 ||
        text.indexOf('shower') >= 0) {
      return CONDITION_CODES.light_rain;
    }
    if (text.indexOf('partly') >= 0 || text.indexOf('scattered') >= 0) {
      return CONDITION_CODES.partly_cloudy;
    }
    if (text.indexOf('clear') >= 0 || text.indexOf('sun') >= 0 ||
        text.indexOf('fair') >= 0) {
      return CONDITION_CODES.sun;
    }
    if (text.indexOf('cloud') >= 0 || text.indexOf('overcast') >= 0 ||
        text.indexOf('fog') >= 0) {
      return CONDITION_CODES.cloudy;
    }
  }
  return CONDITION_CODES.unknown;
}

function buildWeatherDict(properties) {
  var nowSec = Math.floor(Date.now() / 1000);

  var temp = numericOf(properties.temperature);
  if (!temp) {
    return null;
  }
  var high = numericOf(properties.high) || temp;
  var low = numericOf(properties.low) || temp;

  var condition = conditionOf(properties);

  var precip = numericOf(properties.precipitation);
  var wind = numericOf(properties.wind_speed);
  var windDeg = numericOf(properties.wind_direction);

  var dailyRise = seriesTimestamps(properties.daily_sunrise);
  var dailySet = seriesTimestamps(properties.daily_sunset);
  var sunriseToday = timestampOf(properties.sunrise);
  if (sunriseToday === null && dailyRise.length > 0) {
    sunriseToday = dailyRise[0];
  }
  var sunsetToday = timestampOf(properties.sunset);
  if (sunsetToday === null && dailySet.length > 0) {
    sunsetToday = dailySet[0];
  }

  var isDay = 1;
  if (typeof sunriseToday === 'number' && typeof sunsetToday === 'number') {
    isDay = (nowSec >= sunriseToday && nowSec < sunsetToday) ? 1 : 0;
  } else if (dailyRise.length === 0 && dailySet.length === 0) {
    // No sun data at all (e.g. polar day/night): treat as daytime.
    isDay = 1;
  }

  var nextSunrise = nextSunTimestamp(properties.sunrise,
    properties.daily_sunrise, nowSec);
  var nextSunset = nextSunTimestamp(properties.sunset,
    properties.daily_sunset, nowSec);

  return {
    WeatherTemp: Math.round(toCelsius(temp.value, temp.unit)),
    WeatherHigh: Math.round(toCelsius(high.value, high.unit)),
    WeatherLow: Math.round(toCelsius(low.value, low.unit)),
    WeatherCode: condition,
    WeatherIsDay: isDay,
    WeatherPrecip: precip ? Math.max(0, Math.round(precip.value)) : 0,
    WeatherWindKph: wind ? Math.round(toKph(wind.value, wind.unit)) : 0,
    WeatherWindDeg: windDeg ? Math.round(windDeg.value) : 0,
    WeatherSunrise: nextSunrise > 0 ? Math.floor(nextSunrise / 60) : -1,
    WeatherSunset: nextSunset > 0 ? Math.floor(nextSunset / 60) : -1,
    WeatherValid: 1
  };
}

function onWeatherData(envelope) {
  var instances = envelope && envelope.instances;
  var location = instances && instances[0];
  if (!location) {
    console.log('Weather plugin returned no locations');
    return;
  }
  var dict = buildWeatherDict(location.properties || {});
  if (!dict) {
    console.log('Weather plugin returned no temperature');
    return;
  }
  console.log('Weather: ' + JSON.stringify(dict));

  Pebble.sendAppMessage(dict, function () {
    lastWeatherDict = dict;
  }, function () {
    console.log('Weather AppMessage send failed');
  });
}

function subscribeWeather() {
  if (weatherSubscription) {
    return;
  }
  weatherSubscription = Pebble.subscribeToSource({
    category: 'weather',
    item: 'location',
    properties: [
      'temperature', 'high', 'low', 'condition_code', 'precipitation',
      'wind_speed', 'wind_direction', 'sunrise', 'sunset',
      'daily_sunrise', 'daily_sunset'
    ],
    onData: onWeatherData,
    onError: function (err) {
      console.log('Weather plugin error: ' + (err && err.code) + ' ' +
        (err && err.message));
    }
  });
}

function resendWeather() {
  if (!lastWeatherDict) {
    return;
  }
  Pebble.sendAppMessage(lastWeatherDict, function () {}, function () {
    console.log('Could not resend latest weather');
  });
}

// ------------------------------------------------------------------- events

Pebble.addEventListener('ready', function () {
  console.log('Sports Watch GT JS ready');
  subscribeWeather();
});

Pebble.addEventListener('appmessage', function (e) {
  var payload = e.payload || {};

  if (payload.ConfigVersion || typeof payload.Slot12 !== 'undefined') {
    console.log('Config snapshot from watch: ' + JSON.stringify(payload));
    cacheSettings(payload, true);
    if (pendingConfig) {
      clearTimeout(pendingConfig.timer);
      pendingConfig = null;
      openConfig(loadSettings());
    }
    return;
  }

  if (payload.WeatherRequest) {
    resendWeather();
  }
});

Pebble.addEventListener('showConfiguration', function () {
  if (localStorage.getItem(SETTINGS_CACHE_KEY)) {
    openConfig(loadSettings());
  } else {
    requestConfigSnapshot();
  }
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e.response) {
    console.log('Configuration cancelled');
    return;
  }

  var data;
  try {
    data = JSON.parse(decodeURIComponent(e.response));
  } catch (err) {
    console.log('Could not parse configuration: ' + err);
    return;
  }

  var dict = {
    Slot12: Number(data.Slot12),
    Slot2: data.Slot2 ? Number(data.Slot2) : 0,
    Slot4: Number(data.Slot4),
    Slot6: Number(data.Slot6),
    Slot8: Number(data.Slot8),
    Slot10: Number(data.Slot10),
    UseCelsius: Number(data.UseCelsius) ? 1 : 0,
    ShowRing: Number(data.ShowRing) ? 1 : 0,
    HatchHours: Number(data.HatchHours) ? 1 : 0,
    SlotAbove: Number(data.SlotAbove) || 0,
    SlotBelow: typeof data.SlotBelow === 'undefined' ? 14 : Number(data.SlotBelow),
    TextColor: typeof data.TextColor === 'undefined' ? 0 : Number(data.TextColor),
    AccentColor: typeof data.AccentColor === 'undefined' ? 1 : Number(data.AccentColor),
    WeatherIconColor: typeof data.WeatherIconColor === 'undefined' ? 2 : Number(data.WeatherIconColor)
  };

  cacheSettings(dict, true);

  Pebble.sendAppMessage(dict, function () {
    console.log('Settings sent to watch');
  }, function () {
    console.log('Watch did not accept the settings');
  });
});
