var configPage = require('./config_page');

var DEBUG = false;

function debugLog() {
  if (!DEBUG || typeof console === 'undefined' || !console.log) {
    return;
  }
  console.log.apply(console, arguments);
}

var SETTINGS_CACHE_KEY = 'sports_watch_gt_settings';

var CONFIG_SNAPSHOT_TIMEOUT_MS = 1200;

var pendingConfig = null;
var weatherSubscription = null;
var unitsSubscription = null;
var phoneSubscription = null;
var weatherNeeded = false;
var unitsNeeded = false;
var phoneNeeded = false;
var lastWeatherDict = null;
var lastUnitsDict = null;
var lastPhoneDict = null;

// AppMessage only allows one outbound message at a time. Serialize sends so
// plugin sources that emit together do not collide with APP_MSG_BUSY.
var messageQueue = [];
var messageInFlight = false;

function sendAppMessage(dict, onSuccess, onFailure) {
  messageQueue.push({ dict: dict, onSuccess: onSuccess, onFailure: onFailure });
  pumpMessageQueue();
}

function pumpMessageQueue() {
  if (messageInFlight || !messageQueue.length) {
    return;
  }
  var item = messageQueue.shift();
  messageInFlight = true;
  Pebble.sendAppMessage(item.dict, function () {
    messageInFlight = false;
    if (item.onSuccess) {
      item.onSuccess();
    }
    pumpMessageQueue();
  }, function (err) {
    messageInFlight = false;
    if (item.onFailure) {
      item.onFailure(err);
    }
    pumpMessageQueue();
  });
}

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
    debugLog('Could not read cached settings: ' + err);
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
  var view = clone(settings || loadSettings());
  if (lastUnitsDict) {
    view.UnitsTemp = lastUnitsDict.UnitsTemp;
    view.UnitsDistance = lastUnitsDict.UnitsDistance;
    view.UnitsWind = lastUnitsDict.UnitsWind;
  }
  var html = configPage.buildHtml(view);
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

  sendAppMessage({ ConfigRequest: 1 }, function () {
    debugLog('Asked watch for its settings');
  }, function () {
    debugLog('Watch did not accept the settings request');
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
  var feels = numericOf(properties.feels_like);
  var uv = numericOf(properties.uv_index);
  var humidity = numericOf(properties.humidity);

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
    WeatherFeels: feels ? Math.round(toCelsius(feels.value, feels.unit)) : -1000,
    WeatherUv: uv ? Math.max(0, Math.round(uv.value)) : -1,
    WeatherHumidity: humidity ? Math.max(0, Math.min(100, Math.round(humidity.value))) : -1,
    WeatherSunrise: nextSunrise > 0 ? Math.floor(nextSunrise / 60) : -1,
    WeatherSunset: nextSunset > 0 ? Math.floor(nextSunset / 60) : -1,
    WeatherValid: 1
  };
}

function onWeatherData(envelope) {
  if (!weatherNeeded) {
    return;
  }
  var instances = envelope && envelope.instances;
  var location = instances && instances[0];
  if (!location) {
    debugLog('Weather plugin returned no locations');
    return;
  }
  var dict = buildWeatherDict(location.properties || {});
  if (!dict) {
    debugLog('Weather plugin returned no temperature');
    return;
  }
  debugLog('Weather: ' + JSON.stringify(dict));

  sendAppMessage(dict, function () {
    lastWeatherDict = dict;
  }, function () {
    debugLog('Weather AppMessage send failed');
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
      'temperature', 'high', 'low', 'condition_code',
      'precipitation', 'feels_like', 'uv_index', 'humidity',
      'wind_speed', 'wind_direction', 'sunrise', 'sunset',
      'daily_sunrise', 'daily_sunset'
    ],
    onData: onWeatherData,
    onError: function (err) {
      debugLog('Weather plugin error: ' + (err && err.code) + ' ' +
        (err && err.message));
    }
  });
}

function unsubscribeWeather() {
  if (!weatherSubscription) {
    return;
  }
  try {
    weatherSubscription.unsubscribe();
  } catch (err) {
    debugLog('Weather unsubscribe failed: ' + err);
  }
  weatherSubscription = null;
}

function resendWeather() {
  if (!lastWeatherDict) {
    return;
  }
  sendAppMessage(lastWeatherDict, function () {}, function () {
    debugLog('Could not resend latest weather');
  });
}

// ------------------------------------------------------------ phone settings
//
// The Pebble app's Preferences plugin supplies the user's units, and its
// Phone plugin supplies the phone battery. Automatic units in the watch use
// the values sent here; manual metric/imperial settings ignore them.

function buildUnitsDict(properties) {
  var temp = (textOf(properties.temperature) || '').trim();
  var distance = (textOf(properties.distance) || '').trim();
  var wind = (textOf(properties.wind_speed) || '').trim().toLowerCase();
  var windUnit = 0;
  if (wind === 'mph') {
    windUnit = 1;
  } else if (wind === 'm/s') {
    windUnit = 2;
  } else if (wind === 'knots' || wind === 'kn') {
    windUnit = 3;
  }
  return {
    UnitsTemp: (temp === '°F' || temp === 'F') ? 1 : 0,
    UnitsDistance: distance === 'mi' ? 1 : 0,
    UnitsWind: windUnit
  };
}

function onUnitsData(envelope) {
  if (!unitsNeeded) {
    return;
  }
  var instances = envelope && envelope.instances;
  var units = instances && instances[0];
  if (!units) {
    return;
  }
  var dict = buildUnitsDict(units.properties || {});
  lastUnitsDict = dict;
  sendAppMessage(dict, function () {}, function () {
    debugLog('Units AppMessage send failed');
  });
}

function subscribeUnits() {
  if (unitsSubscription) {
    return;
  }
  unitsSubscription = Pebble.subscribeToSource({
    category: 'preferences',
    item: 'units',
    onData: onUnitsData,
    onError: function (err) {
      debugLog('Units plugin error: ' + (err && err.code) + ' ' +
        (err && err.message));
    }
  });
}

function unsubscribeUnits() {
  if (!unitsSubscription) {
    return;
  }
  try {
    unitsSubscription.unsubscribe();
  } catch (err) {
    debugLog('Units unsubscribe failed: ' + err);
  }
  unitsSubscription = null;
}

function onPhoneData(envelope) {
  if (!phoneNeeded) {
    return;
  }
  var instances = envelope && envelope.instances;
  var phone = instances && instances[0];
  if (!phone) {
    return;
  }
  var battery = numericOf(phone.properties && phone.properties.battery_level);
  var value = battery ? Math.round(battery.value) : -1;
  if (value > 100) {
    value = 100;
  }
  var dict = { PhoneBattery: value };
  lastPhoneDict = dict;
  sendAppMessage(dict, function () {}, function () {
    debugLog('Phone battery AppMessage send failed');
  });
}

function subscribePhone() {
  if (phoneSubscription) {
    return;
  }
  phoneSubscription = Pebble.subscribeToSource({
    category: 'phone',
    item: 'phone_state',
    properties: ['battery_level'],
    onData: onPhoneData,
    onError: function (err) {
      debugLog('Phone plugin error: ' + (err && err.code) + ' ' +
        (err && err.message));
    }
  });
}

function unsubscribePhone() {
  if (!phoneSubscription) {
    return;
  }
  try {
    phoneSubscription.unsubscribe();
  } catch (err) {
    debugLog('Phone unsubscribe failed: ' + err);
  }
  phoneSubscription = null;
}

function resendUnits() {
  if (!lastUnitsDict) {
    return;
  }
  sendAppMessage(lastUnitsDict, function () {}, function () {
    debugLog('Could not resend phone units');
  });
}

function resendPhone() {
  if (!lastPhoneDict) {
    return;
  }
  sendAppMessage(lastPhoneDict, function () {}, function () {
    debugLog('Could not resend phone battery');
  });
}

// The watch reports which complication data sources are visible. Hidden
// sources are unsubscribed so the phone plugin platform does not keep pushing
// updates for values the face is not displaying.
function syncSubscriptions(payload) {
  var wasWeather = !!weatherSubscription;
  var wasUnits = !!unitsSubscription;
  var wasPhone = !!phoneSubscription;
  weatherNeeded = Number(payload.NeedWeather) !== 0;
  unitsNeeded = Number(payload.NeedUnits) !== 0;
  phoneNeeded = Number(payload.NeedPhone) !== 0;
  debugLog('Subscriptions: weather=' + (weatherNeeded ? 1 : 0) +
    ' units=' + (unitsNeeded ? 1 : 0) + ' phone=' + (phoneNeeded ? 1 : 0));

  if (weatherNeeded) {
    subscribeWeather();
  } else {
    unsubscribeWeather();
  }
  if (unitsNeeded) {
    subscribeUnits();
  } else {
    unsubscribeUnits();
  }
  if (phoneNeeded) {
    subscribePhone();
  } else {
    unsubscribePhone();
  }

  // Only resend cached data for sources that were already subscribed. Newly
  // subscribed sources emit their current value from the plugin source.
  if (Number(payload.WeatherRequest)) {
    if (weatherNeeded && wasWeather) {
      resendWeather();
    }
    if (unitsNeeded && wasUnits) {
      resendUnits();
    }
    if (phoneNeeded && wasPhone) {
      resendPhone();
    }
  }
}

function resendActiveSubscriptions() {
  if (weatherNeeded) {
    resendWeather();
  }
  if (unitsNeeded) {
    resendUnits();
  }
  if (phoneNeeded) {
    resendPhone();
  }
}

// ------------------------------------------------------------------- events

Pebble.addEventListener('ready', function () {
  debugLog('Sports Watch GT JS ready');
  sendAppMessage({ SubscriptionRequest: 1 }, function () {}, function () {
    debugLog('Watch did not report subscription needs');
  });
});

Pebble.addEventListener('appmessage', function (e) {
  var payload = e.payload || {};

  if (payload.ConfigVersion || typeof payload.Slot12 !== 'undefined') {
    debugLog('Config snapshot from watch: ' + JSON.stringify(payload));
    cacheSettings(payload, true);
    if (pendingConfig) {
      clearTimeout(pendingConfig.timer);
      pendingConfig = null;
      openConfig(loadSettings());
    }
    return;
  }

  if (typeof payload.NeedWeather !== 'undefined' ||
      typeof payload.NeedUnits !== 'undefined' ||
      typeof payload.NeedPhone !== 'undefined') {
    syncSubscriptions(payload);
    return;
  }

  if (payload.WeatherRequest) {
    resendActiveSubscriptions();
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
    debugLog('Configuration cancelled');
    return;
  }

  var data;
  try {
    data = JSON.parse(decodeURIComponent(e.response));
  } catch (err) {
    debugLog('Could not parse configuration: ' + err);
    return;
  }

  var dict = {
    Slot12: Number(data.Slot12),
    Slot2: typeof data.Slot2 === 'undefined' ? 6 : Number(data.Slot2),
    Slot4: Number(data.Slot4),
    Slot6: Number(data.Slot6),
    Slot8: Number(data.Slot8),
    Slot10: Number(data.Slot10),
    ShowRing: Number(data.ShowRing) ? 1 : 0,
    HatchHours: Number(data.HatchHours) ? 1 : 0,
    SlotAbove: Number(data.SlotAbove) || 0,
    SlotBelow: typeof data.SlotBelow === 'undefined' ? 14 : Number(data.SlotBelow),
    QuietSlot12: typeof data.QuietSlot12 === 'undefined' ? 1 : Number(data.QuietSlot12),
    QuietSlotAbove: typeof data.QuietSlotAbove === 'undefined' ? 0 : Number(data.QuietSlotAbove),
    TextColor: typeof data.TextColor === 'undefined' ? 0 : Number(data.TextColor),
    AccentColor: typeof data.AccentColor === 'undefined' ? 1 : Number(data.AccentColor),
    WeatherIconColor: typeof data.WeatherIconColor === 'undefined' ? 2 : Number(data.WeatherIconColor),
    DateBlock: typeof data.DateBlock === 'undefined' ? 0 : Number(data.DateBlock),
    Style: typeof data.Style === 'undefined' ? 0 : Number(data.Style)
  };

  cacheSettings(dict, true);

  sendAppMessage(dict, function () {
    debugLog('Settings sent to watch');
  }, function () {
    debugLog('Watch did not accept the settings');
  });
});
