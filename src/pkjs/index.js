var configPage = require('./config_page');
var SunCalc = require('./suncalc');

var SETTINGS_CACHE_KEY = 'sports_watch_gt_settings';
var LOCATION_CACHE_KEY = 'sports_watch_gt_location';
var LAST_WEATHER_DATA_KEY = 'sports_watch_gt_weather';

var MIN_FETCH_INTERVAL_MS = 10 * 60 * 1000;
var WEATHER_REFRESH_MS = 20 * 60 * 1000;
var CONFIG_SNAPSHOT_TIMEOUT_MS = 1200;

var pendingConfig = null;
var failures = 0;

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

function loadLocation() {
  try {
    var raw = localStorage.getItem(LOCATION_CACHE_KEY);
    return raw ? JSON.parse(raw) : null;
  } catch (err) {
    return null;
  }
}

function storeLocation(lat, lon) {
  localStorage.setItem(LOCATION_CACHE_KEY, JSON.stringify({ lat: lat, lon: lon }));
}

function getLocation(callback) {
  var cached = loadLocation();

  function useCached() {
    if (cached) {
      callback(cached);
    } else {
      console.log('No location available for weather');
    }
  }

  if (!navigator.geolocation) {
    useCached();
    return;
  }

  navigator.geolocation.getCurrentPosition(function (pos) {
    var lat = pos.coords.latitude;
    var lon = pos.coords.longitude;
    storeLocation(lat, lon);
    callback({ lat: lat, lon: lon });
  }, function (err) {
    console.log('Location lookup failed: ' + err.message);
    useCached();
  }, { timeout: 15000, maximumAge: 10 * 60 * 1000, enableHighAccuracy: false });
}

function sunMinutes(date) {
  if (!date || isNaN(date.getTime())) {
    return -1;
  }
  return date.getHours() * 60 + date.getMinutes();
}

function loadCachedWeather() {
  try {
    var raw = localStorage.getItem(LAST_WEATHER_DATA_KEY);
    return raw ? JSON.parse(raw) : null;
  } catch (err) {
    return null;
  }
}

function cacheWeather(dict) {
  localStorage.setItem(LAST_WEATHER_DATA_KEY,
    JSON.stringify({ at: Date.now(), dict: dict }));
}

function sendWeatherToWatch(dict, onSuccess, onFailure) {
  Pebble.sendAppMessage(dict, onSuccess, onFailure);
}

function replayCachedWeather() {
  var cached = loadCachedWeather();
  if (!cached || !cached.dict) {
    return false;
  }
  sendWeatherToWatch(cached.dict, function () {
    failures = 0;
  }, function () {
    console.log('Could not replay cached weather');
  });
  return true;
}

function fetchWeather(lat, lon) {
  var url = 'https://api.open-meteo.com/v1/forecast' +
    '?latitude=' + lat + '&longitude=' + lon +
    '&current_weather=true' +
    '&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max,weathercode' +
    '&forecast_days=1' +
    '&timezone=auto' +
    '&temperature_unit=celsius' +
    '&wind_speed_unit=kmh';

  var xhr = new XMLHttpRequest();
  xhr.onload = function () {
    if (this.status < 200 || this.status >= 300) {
      onWeatherFailure('HTTP ' + this.status);
      return;
    }
    var json;
    try {
      json = JSON.parse(this.responseText);
    } catch (err) {
      onWeatherFailure('bad JSON');
      return;
    }
    if (!json || !json.current_weather || !json.daily) {
      onWeatherFailure('missing data');
      return;
    }

    var current = json.current_weather;
    var daily = json.daily;
    var sun = SunCalc.getTimes(new Date(), lat, lon);
    var sunrise = sunMinutes(sun.sunrise);
    var sunset = sunMinutes(sun.sunset);
    var isDay = current.is_day;
    if (typeof isDay === 'undefined') {
      var now = new Date();
      var nowMin = now.getHours() * 60 + now.getMinutes();
      isDay = (sunrise >= 0 && sunset >= 0 && nowMin >= sunrise && nowMin < sunset) ? 1 : 0;
    }

    var precip = 0;
    if (daily.precipitation_probability_max &&
        typeof daily.precipitation_probability_max[0] === 'number') {
      precip = Math.round(daily.precipitation_probability_max[0]);
    }

    var dict = {
      WeatherTemp: Math.round(current.temperature),
      WeatherHigh: Math.round(daily.temperature_2m_max[0]),
      WeatherLow: Math.round(daily.temperature_2m_min[0]),
      WeatherCode: Math.round(current.weathercode),
      WeatherIsDay: isDay ? 1 : 0,
      WeatherPrecip: precip,
      WeatherWindKph: Math.round(current.windspeed),
      WeatherWindDeg: Math.round(current.winddirection),
      WeatherSunrise: sunrise,
      WeatherSunset: sunset,
      WeatherValid: 1
    };

    console.log('Weather: ' + JSON.stringify(dict));

    Pebble.sendAppMessage(dict, function () {
      failures = 0;
      cacheWeather(dict);
    }, function () {
      onWeatherFailure('AppMessage send failed');
    });
  };
  xhr.onerror = function () {
    onWeatherFailure('network error');
  };
  xhr.open('GET', url);
  xhr.send();
}

function onWeatherFailure(what) {
  console.log('Weather update failed: ' + what);
  if (failures < 2) {
    failures++;
    setTimeout(function () {
      updateWeather(true);
    }, 15000);
  } else {
    failures = 0;
  }
}

function updateWeather(force) {
  var cached = loadCachedWeather();
  var last = cached && cached.at ? cached.at : 0;

  if (!force && last && Date.now() - last < MIN_FETCH_INTERVAL_MS) {
    console.log('Weather is still fresh, replaying it');
    replayCachedWeather();
    return;
  }

  getLocation(function (pos) {
    fetchWeather(pos.lat, pos.lon);
  });
}

// ------------------------------------------------------------------- events

Pebble.addEventListener('ready', function () {
  console.log('Sports Watch GT JS ready');
  updateWeather(false);

  setInterval(function () {
    updateWeather(true);
  }, WEATHER_REFRESH_MS);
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
    updateWeather(false);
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
