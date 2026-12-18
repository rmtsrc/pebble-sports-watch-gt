/*
 * Sports Watch GT configuration page.
 *
 * The page is opened as a data: URI, so it works offline and needs no
 * hosting.  It returns the settings via pebblejs://close#<json>.
 */

var rajdhani = require('./rajdhani_font');

var DEFAULTS = {
  Slot12: 1,
  Slot2: 6,
  Slot4: 2,
  Slot6: 3,
  Slot8: 4,
  Slot10: 5,
  ShowRing: 1,
  HatchHours: 1,
  SlotAbove: 0,
  SlotBelow: 14,
  QuietSlot12: 1,
  QuietSlotAbove: 0,
  TextColor: 0,
  AccentColor: 1,
  WeatherIconColor: 2,
  DateBlock: 0,
  Style: 0
};

var DATE_BLOCK_OPTIONS = [
  { value: 0, label: 'Day + date (THU 17)' },
  { value: 1, label: 'Month + year (DEC 26)' },
  { value: 2, label: 'Off' }
];

var STYLE_OPTIONS = [
  { value: 0, label: 'Digital - Big Hour' },
  { value: 1, label: 'Digital' },
  { value: 2, label: 'Analog' }
];

var COLORS = [
  { value: 0, label: 'White', hex: '#FFFFFF' },
  { value: 1, label: 'Red', hex: '#FF0000' },
  { value: 2, label: 'Yellow', hex: '#FFFF00' },
  { value: 3, label: 'Orange', hex: '#FF5500' },
  { value: 4, label: 'Green', hex: '#00FF00' },
  { value: 5, label: 'Cyan', hex: '#00FFFF' },
  { value: 6, label: 'Blue', hex: '#0000FF' },
  { value: 7, label: 'Purple', hex: '#AA00AA' },
  { value: 8, label: 'Light grey', hex: '#AAAAAA' }
];

var SLOTS = [
  { key: 'Slot12', angle: 0, name: '12 o’clock', hint: 'top' },
  { key: 'Slot2', angle: 60, name: '2 o’clock', hint: 'upper right' },
  { key: 'Slot4', angle: 120, name: '4 o’clock', hint: 'lower right' },
  { key: 'Slot6', angle: 180, name: '6 o’clock', hint: 'bottom' },
  { key: 'Slot8', angle: 240, name: '8 o’clock', hint: 'lower left' },
  { key: 'Slot10', angle: 300, name: '10 o’clock', hint: 'upper left' }
];

var CATEGORY_ORDER = ['Status', 'Time & Date', 'Weather', 'Health'];

var OPTIONS = [
  { value: 0, label: 'Empty', sample: '' },
  { value: 1, label: 'Battery', sample: 'BAT 82%', category: 'Status' },
  { value: 2, label: 'Steps', sample: 'STEP 1.2K', category: 'Health' },
  { value: 3, label: 'High/low + rain chance', sample: 'H24 L12 15%', category: 'Weather' },
  { value: 4, label: 'Wind', sample: 'SW 15KMH', category: 'Weather' },
  { value: 5, label: 'Next sun event', sample: 'SET 15:54', category: 'Weather' },
  { value: 6, label: 'Date', sample: 'SAT 12', category: 'Time & Date' },
  { value: 7, label: 'Day name', sample: 'SAT', category: 'Time & Date' },
  { value: 8, label: 'Temperature', sample: '4°C', category: 'Weather' },
  { value: 9, label: 'Conditions', sample: 'FOG', category: 'Weather' },
  { value: 10, label: 'Distance', sample: 'DIS 2.4KM', category: 'Health' },
  { value: 11, label: 'Calories', sample: 'CAL 320', category: 'Health' },
  { value: 12, label: 'Active minutes', sample: 'ACT 28M', category: 'Health' },
  { value: 13, label: 'Week number', sample: 'WK 50', category: 'Time & Date' },
  { value: 14, label: 'Weather + icon', sample: 'FOG 4°C', category: 'Weather' },
  { value: 15, label: 'Feels like', sample: 'FEEL 4°C', category: 'Weather' },
  { value: 16, label: 'UV index', sample: 'UV 5', category: 'Weather' },
  { value: 17, label: 'Humidity', sample: 'HUM 65%', category: 'Weather' },
  { value: 18, label: 'Phone battery', sample: 'PHN 82%', category: 'Status' },
  { value: 19, label: 'Next alarm', sample: 'ALM 07:30', category: 'Status' },
  { value: 20, label: 'Month name', sample: 'JANUARY', category: 'Time & Date' },
  { value: 21, label: 'Time', sample: '09:29', category: 'Time & Date' }
];

function optionsHtml(selectedValue) {
  var ungrouped = [];
  var groups = {};
  var i;
  for (i = 0; i < OPTIONS.length; i++) {
    var option = OPTIONS[i];
    if (option.category) {
      if (!groups[option.category]) {
        groups[option.category] = [];
      }
      groups[option.category].push(option);
    } else {
      ungrouped.push(option);
    }
  }
  function renderOption(option) {
    return '<option value="' + option.value + '"' +
      (Number(selectedValue) === option.value ? ' selected' : '') +
      '>' + option.label + '</option>';
  }
  var html = ungrouped.map(renderOption).join('');
  for (i = 0; i < CATEGORY_ORDER.length; i++) {
    var category = CATEGORY_ORDER[i];
    if (!groups[category] || !groups[category].length) {
      continue;
    }
    html += '<optgroup label="' + category + '">' +
      groups[category].map(renderOption).join('') + '</optgroup>';
  }
  return html;
}

function buildHtml(settings) {
  var merged = {};
  var key;
  for (key in DEFAULTS) {
    merged[key] = DEFAULTS[key];
  }
  for (key in settings) {
    if (Object.prototype.hasOwnProperty.call(settings, key)) {
      merged[key] = settings[key];
    }
  }

  var bigHourStyle = Number(merged.Style) === 0;
  var slotRows = SLOTS.map(function (slot) {
    var choices = optionsHtml(merged[slot.key]);
    var disabled = slot.key === 'Slot2' && bigHourStyle;
    return '<label class="slot' + (disabled ? ' slot-disabled' : '') +
      '" data-slot="' + slot.key + '">' +
      '<span class="slot-name">' + slot.name +
      '<small>' + slot.hint + '</small></span>' +
      '<select data-key="' + slot.key + '"' +
      (disabled ? ' disabled' : '') + '>' + choices + '</select>' +
      '</label>';
  }).join('');

  var styleChoices = STYLE_OPTIONS.map(function (option) {
    return '<option value="' + option.value + '"' +
      (Number(merged.Style) === option.value ? ' selected' : '') +
      '>' + option.label + '</option>';
  }).join('');
  var styleRow = '<label class="slot">' +
    '<span class="slot-name">Time style<small>watch face layout</small></span>' +
    '<select data-key="Style">' + styleChoices + '</select></label>';

  function centerRow(key, name, hint) {
    var choices = optionsHtml(merged[key]);
    return '<label class="slot">' +
      '<span class="slot-name">' + name + '<small>' + hint + '</small></span>' +
      '<select data-key="' + key + '">' + choices + '</select></label>';
  }

  var centerRows = centerRow('SlotAbove', 'Above the hour', 'top centre') +
    centerRow('SlotBelow', 'Below the time', 'under the time');
  var quietRows = centerRow('QuietSlot12', '12 o’clock', 'top') +
    centerRow('QuietSlotAbove', 'Above the hour', 'top centre');

  function colorRow(key, name, hint) {
    var choices = COLORS.map(function (option) {
      return '<option value="' + option.value + '"' +
        (Number(merged[key]) === option.value ? ' selected' : '') +
        '>' + option.label + '</option>';
    }).join('');
    return '<label class="slot">' +
      '<span class="slot-name"><span class="color-chip" data-chip="' + key +
      '"></span>' + name + '<small>' + hint + '</small></span>' +
      '<select data-key="' + key + '">' + choices + '</select></label>';
  }

  var colorRows = colorRow('TextColor', 'Text', 'hours and labels') +
    colorRow('AccentColor', 'Markers & date rule', 'ticks and rule') +
    colorRow('WeatherIconColor', 'Weather icon', 'weather glyph');

  var dateBlockChoices = DATE_BLOCK_OPTIONS.map(function (option) {
    return '<option value="' + option.value + '"' +
      (Number(merged.DateBlock) === option.value ? ' selected' : '') +
      '>' + option.label + '</option>';
  }).join('');
  var dateBlockRow = '<label class="slot">' +
    '<span class="slot-name">Text above the minutes' +
    '<small>date line and red rule</small></span>' +
    '<select data-key="DateBlock">' + dateBlockChoices + '</select></label>';

  var optionJson = JSON.stringify(OPTIONS);
  var colorsJson = JSON.stringify(COLORS);
  var mergedJson = JSON.stringify(merged);
  var rajdhaniRegular = rajdhani.regular;
  var rajdhaniBold = rajdhani.bold;

  return `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Sports Watch GT</title>
<style>
  @font-face {
    font-family: 'RajdhaniPreview';
    src: url(${rajdhaniRegular}) format('woff2');
    font-weight: 600;
    font-style: normal;
    font-display: block;
  }
  @font-face {
    font-family: 'RajdhaniPreview';
    src: url(${rajdhaniBold}) format('woff2');
    font-weight: 700;
    font-style: normal;
    font-display: block;
  }
  :root {
    --bg: #050505;
    --panel: #101012;
    --line: #26262b;
    --text: #f2f2f2;
    --muted: #8b8b93;
    --red: #ff2f3a;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0;
    background: radial-gradient(circle at 50% -10%, #1a1415 0, var(--bg) 55%);
    color: var(--text);
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
    -webkit-font-smoothing: antialiased;
  }
  .wrap { max-width: 720px; margin: 0 auto; padding: 22px 16px 48px; }
  header { text-align: center; margin-bottom: 18px; }
  h1 {
    margin: 0;
    font-size: 30px;
    letter-spacing: 6px;
    font-weight: 800;
    text-transform: uppercase;
  }
  h1 span { color: var(--red); }
  header p { margin: 6px 0 0; color: var(--muted); font-size: 13px; letter-spacing: 1px; }
  .preview {
    display: flex;
    justify-content: center;
    margin: 6px 0 22px;
  }
  .preview svg { width: 260px; height: 260px; }
  section {
    background: var(--panel);
    border: 1px solid var(--line);
    border-radius: 16px;
    padding: 16px;
    margin-bottom: 14px;
  }
  h2 {
    margin: 0 0 12px;
    font-size: 12px;
    letter-spacing: 2px;
    text-transform: uppercase;
    color: var(--muted);
  }
  .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
  .grid2 { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
  .slot-disabled { opacity: .5; }
  select:disabled { opacity: .7; cursor: not-allowed; }
  @media (max-width: 560px) { .grid, .grid2 { grid-template-columns: 1fr; } }
  .grid-note { color: var(--muted); font-size: 11px; line-height: 1.5; margin: 10px 2px 0; }
  .slot {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 10px;
    background: #0b0b0d;
    border: 1px solid var(--line);
    border-radius: 12px;
    padding: 10px 12px;
  }
  .slot-name { font-size: 13px; font-weight: 600; display: flex; flex-direction: column; }
  .slot-name small { color: var(--muted); font-weight: 400; font-size: 10px; letter-spacing: .5px; text-transform: uppercase; }
  .color-chip { display: inline-block; width: 12px; height: 12px; margin-right: 6px; border-radius: 50%; border: 1px solid #444; vertical-align: -1px; }
  select {
    background: #151519;
    color: var(--text);
    border: 1px solid #303038;
    border-radius: 8px;
    padding: 8px 10px;
    font-size: 13px;
    max-width: 190px;
    outline: none;
  }
  select:focus { border-color: var(--red); }
  .row { display: flex; align-items: center; justify-content: space-between; gap: 12px; padding: 8px 0; }
  .row + .row { border-top: 1px solid var(--line); }
  .row-label { font-size: 13px; font-weight: 600; }
  .row-label small { display: block; color: var(--muted); font-weight: 400; font-size: 11px; margin-top: 2px; }
  .switch { position: relative; width: 46px; height: 26px; flex: 0 0 auto; }
  .switch input { opacity: 0; width: 0; height: 0; }
  .switch span {
    position: absolute; inset: 0; background: #2a2a30; border-radius: 20px;
    transition: .15s; cursor: pointer;
  }
  .switch span:before {
    content: ""; position: absolute; width: 20px; height: 20px; left: 3px; top: 3px;
    background: #fff; border-radius: 50%; transition: .15s;
  }
  .switch input:checked + span { background: var(--red); }
  .switch input:checked + span:before { transform: translateX(20px); }
  .actions { display: flex; gap: 10px; margin-top: 8px; }
  button.save, button.reset {
    border-radius: 14px;
    padding: 16px;
    font-size: 14px;
    font-weight: 800;
    letter-spacing: 1px;
    text-transform: uppercase;
    cursor: pointer;
  }
  button.save {
    flex: 2;
    background: var(--red);
    color: #fff;
    border: 0;
    font-size: 16px;
  }
  button.reset {
    flex: 1;
    background: #151519;
    color: var(--text);
    border: 1px solid #303038;
    font-size: 12px;
  }
  button.save:active, button.reset:active { transform: scale(.99); }
  .note { color: var(--muted); font-size: 11px; line-height: 1.5; text-align: center; margin: 16px 8px 0; }
</style>
</head>
<body>
<div class="wrap">
  <header>
    <h1>Sports Watch <span>GT</span></h1>
    <p>PEBBLE ROUND 2</p>
  </header>

  <div class="preview" id="preview"></div>

  <section>
    <h2>Style</h2>
    ${styleRow}
  </section>

  <section>
    <h2>Bezel complications</h2>
    <div class="grid">${slotRows}</div>
    <p class="grid-note" id="bezel-note">${bigHourStyle ? 'The 2 o’clock gap is reserved for the weekday, date and minutes.' : 'The 2 o’clock complication is available in Digital and Analog styles.'}</p>
  </section>

  <section>
    <h2>Centre complications</h2>
    <div class="grid2">${centerRows}</div>
  </section>

  <section>
    <h2>Quiet Time complications</h2>
    <div class="grid2">${quietRows}</div>
  </section>

  <section>
    <h2>Date block</h2>
    ${dateBlockRow}
  </section>

  <section>
    <h2>Colours</h2>
    <div class="grid2">${colorRows}</div>
  </section>

  <section>
    <h2>Options</h2>
    <div class="row">
      <span class="row-label">Bezel ring<small>Thin guide line around the face</small></span>
      <label class="switch"><input type="checkbox" id="ring"><span></span></label>
    </div>
    <div class="row">
      <span class="row-label">Hatch the hours<small>Diagonal lines through digits or minute hand</small></span>
      <label class="switch"><input type="checkbox" id="hatch"><span></span></label>
    </div>
  </section>

  <div class="actions">
    <button class="save" id="save">Save settings</button>
    <button class="reset" id="reset" type="button">Reset to defaults</button>
  </div>
  <p class="note">Weather and sun times come from the Pebble app's weather
  source for your weather location. The next sun event switches between
  sunrise and sunset automatically.</p>
</div>
<script>
var OPTIONS = ${optionJson};
var COLORS = ${colorsJson};
var DEFAULTS = ${JSON.stringify(DEFAULTS)};
var SETTINGS = ${mergedJson};
var SLOTS = ${JSON.stringify(SLOTS)};

function byId(id) { return document.getElementById(id); }

function sampleFor(value) {
  for (var i = 0; i < OPTIONS.length; i++) {
    if (OPTIONS[i].value === Number(value)) { return OPTIONS[i].sample; }
  }
  return '';
}

function colorHex(value) {
  for (var i = 0; i < COLORS.length; i++) {
    if (COLORS[i].value === Number(value)) return COLORS[i].hex;
  }
  return '#FFFFFF';
}

function esc(text) {
  return String(text).replace(/&/g, '&amp;').replace(/</g, '&lt;')
    .replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

function readForm() {
  var out = {};
  for (var i = 0; i < SLOTS.length; i++) {
    var key = SLOTS[i].key;
    out[key] = Number(document.querySelector('select[data-key="' + key + '"]').value);
  }
  out.ShowRing = byId('ring').checked ? 1 : 0;
  out.HatchHours = byId('hatch').checked ? 1 : 0;
  out.SlotAbove = Number(document.querySelector('select[data-key="SlotAbove"]').value);
  out.SlotBelow = Number(document.querySelector('select[data-key="SlotBelow"]').value);
  out.Style = Number(document.querySelector('select[data-key="Style"]').value);
  out.QuietSlot12 = Number(document.querySelector('select[data-key="QuietSlot12"]').value);
  out.QuietSlotAbove = Number(document.querySelector('select[data-key="QuietSlotAbove"]').value);
  out.TextColor = Number(document.querySelector('select[data-key="TextColor"]').value);
  out.AccentColor = Number(document.querySelector('select[data-key="AccentColor"]').value);
  out.WeatherIconColor = Number(document.querySelector('select[data-key="WeatherIconColor"]').value);
  out.DateBlock = Number(document.querySelector('select[data-key="DateBlock"]').value);
  return out;
}

function renderPreview() {
  var s = readForm();
  var bits = [];
  var FONT = "'RajdhaniPreview', 'Arial Narrow', sans-serif";
  var textColor = colorHex(s.TextColor);
  var accentColor = colorHex(s.AccentColor);
  var iconColor = colorHex(s.WeatherIconColor);
  var style = Number(s.Style);
  var digital = style === 1;
  var analog = style === 2;

  function handPolygon(deg, length, shoulder, baseHalf, maxHalf) {
    var rad = deg * Math.PI / 180;
    var local = [
      [0, -baseHalf], [shoulder, -maxHalf], [length, 0],
      [shoulder, maxHalf], [0, baseHalf]
    ];
    return local.map(function (p) {
      var along = p[0];
      var lateral = p[1];
      var x = 130 + along * Math.sin(rad) + lateral * Math.cos(rad);
      var y = 130 - along * Math.cos(rad) + lateral * Math.sin(rad);
      return x.toFixed(2) + ',' + y.toFixed(2);
    }).join(' ');
  }
  var hourAngle = 9 * 30 + 29 * 0.5;
  var minuteAngle = 29 * 6;
  var hourPoly = analog ? handPolygon(hourAngle, 64, 38, 3, 7) : '';
  var hourBorderPoly = analog ? handPolygon(hourAngle, 65, 38, 4, 8) : '';
  var minutePoly = analog ? handPolygon(minuteAngle, 86, 58, 3, 6) : '';
  var minuteBorderPoly = analog ? handPolygon(minuteAngle, 87, 58, 4, 7) : '';

  function arcPoint(deg, radius) {
    var a = deg * Math.PI / 180;
    return { x: 130 + radius * Math.sin(a), y: 130 - radius * Math.cos(a) };
  }

  function polar(deg, radius) {
    var a = deg * Math.PI / 180;
    return { x: 130 + radius * Math.cos(a), y: 130 + radius * Math.sin(a) };
  }

  function arcPath(start, end, radius) {
    var a = arcPoint(start, radius);
    var b = arcPoint(end, radius);
    var large = (end - start) > 180 ? 1 : 0;
    return 'M' + a.x.toFixed(2) + ' ' + a.y.toFixed(2) +
      ' A' + radius + ' ' + radius + ' 0 ' + large + ' 1 ' +
      b.x.toFixed(2) + ' ' + b.y.toFixed(2);
  }

  function smallText(text, x, y, align, size) {
    bits.push('<text x="' + x + '" y="' + y + '" text-anchor="' + align +
      '" font-family="' + FONT + '" font-weight="600" font-size="' +
      (size || 18) + '" fill="' + textColor + '">' + esc(text) + '</text>');
  }

  function fogIcon(cx, cy) {
    bits.push('<g stroke="' + iconColor + '" stroke-width="3" stroke-linecap="round">' +
      '<line x1="' + (cx - 11) + '" y1="' + (cy - 6) + '" x2="' +
      (cx + 11) + '" y2="' + (cy - 6) + '"/>' +
      '<line x1="' + (cx - 8) + '" y1="' + cy + '" x2="' + (cx + 8) +
      '" y2="' + cy + '"/>' +
      '<line x1="' + (cx - 11) + '" y1="' + (cy + 6) + '" x2="' +
      (cx + 11) + '" y2="' + (cy + 6) + '"/>' +
      '<line x1="' + (cx - 5) + '" y1="' + (cy + 12) + '" x2="' +
      (cx + 5) + '" y2="' + (cy + 12) + '"/></g>');
  }

  function kerning(c) {
    var table = {
      ' ': .40, '%': .92, '+': .70, '-': .38, '.': .25,
      '0': .66, '1': .41, '2': .60, '3': .63, '4': .67, '5': .63,
      '6': .64, '7': .53, '8': .67, '9': .64, ':': .25,
      'A': .68, 'B': .68, 'C': .66, 'D': .68, 'E': .59, 'F': .56,
      'G': .67, 'H': .71, 'I': .33, 'J': .64, 'K': .68, 'L': .55,
      'M': .89, 'N': .73, 'O': .68, 'P': .66, 'R': .67, 'S': .67,
      'T': .55, 'U': .68, 'V': .64, 'W': 1.00, 'Y': .64, '^': .47
    };
    return table[c] === undefined ? .60 : table[c];
  }

  function bezelLabel(text, slotAngle) {
    var base = (slotAngle + 270) % 360;
    var sign = base < 180 ? -1 : 1;
    var perChar = 8.46; // 4.70 * PI / 100 radians, in degrees
    var maxSpan = 56;
    var total = 0;
    var chars = text.split('');
    var i;
    for (i = 0; i < chars.length; i++) total += perChar * kerning(chars[i]);
    var span = Math.min(total, maxSpan);
    var scale = total > maxSpan ? maxSpan / total : 1;
    var last = -span / 2;
    var out = '';
    for (i = 0; i < chars.length; i++) {
      var c = chars[i];
      var ra = perChar * kerning(c) * scale;
      last += ra;
      var center = last - ra / 2;
      var straight = slotAngle === 0 || slotAngle === 180;
      var angle = base + center * sign;
      var p = polar(angle, straight ? 116 : 118);
      var rot;
      if (straight) {
        var half = span / 2;
        var frac = half ? center / half : 0;
        var af = Math.abs(frac);
        var weight = af > .25 ? (af - .25) / .75 : 0;
        rot = center * sign * .9 * weight;
      } else {
        var d = ((angle % 360) + 360) % 360;
        rot = d >= 180 ? d - 270 : d - 90;
      }
      if (c === ' ') continue;
      out += '<text x="' + p.x.toFixed(2) + '" y="' + p.y.toFixed(2) +
        '" text-anchor="middle" dominant-baseline="central" ' +
        'font-family="' + FONT + '" font-weight="600" font-size="20" ' +
        'fill="' + textColor + '" transform="rotate(' + rot.toFixed(2) + ' ' +
        p.x.toFixed(2) + ' ' + p.y.toFixed(2) + ')">' + esc(c) + '</text>';
    }
    return out;
  }

  bits.push('<svg viewBox="0 0 260 260" xmlns="http://www.w3.org/2000/svg">');
  bits.push('<defs>' +
    '<pattern id="hatchFill" width="9" height="9" patternUnits="userSpaceOnUse" patternTransform="rotate(-45)">' +
    '<rect width="1" height="9" fill="#000"/></pattern>' +
    '<clipPath id="hatchClip"><rect x="68" y="78" width="68" height="94"/></clipPath>' +
    '<clipPath id="digitalHatchClip"><rect x="40" y="103" width="84" height="54"/></clipPath>' +
    '</defs>');
  bits.push('<circle cx="130" cy="130" r="129" fill="#000"/>');

  if (Number(s.ShowRing)) {
    var segs = [[334, 360], [0, 26], [94, 146], [154, 206], [214, 266], [274, 326]];
    if (style !== 0) {
      segs.push([34, 86]);
    }
    for (var k = 0; k < segs.length; k++) {
      bits.push('<path d="' + arcPath(segs[k][0], segs[k][1], 105) +
        '" fill="none" stroke="#5a5a5a" stroke-width="2"/>');
    }
  }
  for (var t = 1; t < 12; t += 2) {
    var a0 = arcPoint(t * 30, 112);
    var a1 = arcPoint(t * 30, 124);
    bits.push('<line x1="' + a0.x.toFixed(2) + '" y1="' + a0.y.toFixed(2) +
      '" x2="' + a1.x.toFixed(2) + '" y2="' + a1.y.toFixed(2) +
      '" stroke="' + accentColor + '" stroke-width="4" stroke-linecap="round"/>');
  }

  if (analog) {
    for (var hi = 0; hi < 12; hi += 2) {
      var hp = arcPoint(hi * 30, 100);
      bits.push('<circle cx="' + hp.x.toFixed(2) + '" cy="' + hp.y.toFixed(2) +
        '" r="2" fill="' + accentColor + '"/>');
    }
    for (var mi = 0; mi < 60; mi++) {
      var mp0 = arcPoint(mi * 6, 93);
      var mp1 = arcPoint(mi * 6, 97);
      bits.push('<line x1="' + mp0.x.toFixed(2) + '" y1="' + mp0.y.toFixed(2) +
        '" x2="' + mp1.x.toFixed(2) + '" y2="' + mp1.y.toFixed(2) +
        '" stroke="' + textColor + '" stroke-width="' +
        (mi % 5 === 0 ? 2 : 1) + '"/>');
    }
  }

  for (var j = 0; j < SLOTS.length; j++) {
    if (SLOTS[j].key === 'Slot2' && style === 0) continue;
    var label = sampleFor(s[SLOTS[j].key]);
    if (label) bits.push(bezelLabel(label, SLOTS[j].angle));
  }

  if (digital) {
    bits.push('<text x="130" y="156" text-anchor="middle" font-family="' +
      FONT + '" font-weight="600" font-size="80" fill="' + textColor +
      '">09:29</text>');
    if (Number(s.HatchHours)) {
      bits.push('<text x="130" y="156" text-anchor="middle" font-family="' +
        FONT + '" font-weight="600" font-size="80" fill="url(#hatchFill)" ' +
        'clip-path="url(#digitalHatchClip)">09:29</text>');
    }
  } else if (analog) {
    bits.push('<polygon points="' + hourBorderPoly + '" fill="#000"/>');
    bits.push('<polygon points="' + hourPoly + '" fill="' + textColor + '"/>');
    bits.push('<polygon points="' + minuteBorderPoly + '" fill="#000"/>');
    bits.push('<polygon points="' + minutePoly + '" fill="' + textColor + '"/>');
    if (Number(s.HatchHours)) {
      bits.push('<polygon points="' + minutePoly + '" fill="url(#hatchFill)"/>');
    }
    bits.push('<circle cx="130" cy="130" r="3" fill="' + accentColor + '"/>');
  } else {
    bits.push('<text x="130" y="162" text-anchor="middle" font-family="' +
      FONT + '" font-weight="600" font-size="115" fill="' + textColor + '">09</text>');
    if (Number(s.HatchHours)) {
      bits.push('<text x="130" y="162" text-anchor="middle" font-family="' +
        FONT + '" font-weight="600" font-size="115" fill="url(#hatchFill)" ' +
        'clip-path="url(#hatchClip)">09</text>');
    }

    bits.push('<text x="232" y="108" text-anchor="end" font-family="' + FONT +
      '" font-weight="700" font-size="44" fill="' + textColor + '">29</text>');
    var dateBlock = Number(s.DateBlock);
    if (dateBlock !== 2) {
      var dateText = dateBlock === 1 ? 'DEC 26' : 'SAT 12';
      bits.push('<text x="231" y="64" text-anchor="end" font-family="' + FONT +
        '" font-weight="600" font-size="18" fill="' + textColor + '">' +
        dateText + '</text>');
      bits.push('<line x1="182" y1="71" x2="232" y2="71" stroke="' + accentColor + '" stroke-width="3"/>');
    }
  }

  var unitLine = Number(SETTINGS.UnitsTemp) ? 'FOG 39°F' : 'FOG 4°C';
  var above = Number(s.SlotAbove);
  if (above) {
    if (above === 14) {
      smallText(unitLine, 130, 74, 'middle');
      fogIcon(130, 46);
    } else {
      var aboveText = sampleFor(above);
      if (aboveText) smallText(aboveText, 130, 64, 'middle');
    }
  }

  var below = Number(s.SlotBelow);
  if (below) {
    if (below === 14) {
      smallText(unitLine, 130, 191, 'middle');
      fogIcon(130, 213);
    } else {
      var belowText = sampleFor(below);
      if (belowText) smallText(belowText, 130, 191, 'middle');
    }
  }

  bits.push('</svg>');
  byId('preview').innerHTML = bits.join('');
  document.querySelectorAll('.color-chip').forEach(function (chip) {
    chip.style.background = colorHex(s[chip.getAttribute('data-chip')]);
  });
}
function updateStyleControls() {
  var styleEl = document.querySelector('select[data-key="Style"]');
  var bigHour = styleEl && Number(styleEl.value) === 0;
  var slot2 = document.querySelector('select[data-key="Slot2"]');
  if (slot2) slot2.disabled = bigHour;
  var row = document.querySelector('[data-slot="Slot2"]');
  if (row) row.classList.toggle('slot-disabled', bigHour);
  var note = byId('bezel-note');
  if (note) {
    note.textContent = bigHour ?
      'The 2 o’clock gap is reserved for the weekday, date and minutes.' :
      'The 2 o’clock complication is available in Digital and Analog styles.';
  }
}
document.querySelectorAll('select').forEach(function (el) {
  el.addEventListener('change', function () {
    updateStyleControls();
    renderPreview();
  });
});
byId('ring').addEventListener('change', renderPreview);
byId('hatch').addEventListener('change', renderPreview);

byId('ring').checked = !!Number(SETTINGS.ShowRing);
byId('hatch').checked = !!Number(SETTINGS.HatchHours);
updateStyleControls();
renderPreview();
if (document.fonts && document.fonts.ready) {
  document.fonts.ready.then(renderPreview);
}

function closeWith(payload) {
  var target = 'pebblejs://close#';
  try {
    var match = /(?:^|[?&])return_to=([^&]*)/.exec(window.location.search || '');
    if (match && match[1]) {
      target = decodeURIComponent(match[1]);
    }
  } catch (err) {
    target = 'pebblejs://close#';
  }
  location.href = target + encodeURIComponent(JSON.stringify(payload));
}

function resetToDefaults() {
  document.querySelectorAll('select[data-key]').forEach(function (el) {
    var key = el.getAttribute('data-key');
    if (Object.prototype.hasOwnProperty.call(DEFAULTS, key)) {
      el.value = String(DEFAULTS[key]);
    }
  });
  byId('ring').checked = !!Number(DEFAULTS.ShowRing);
  byId('hatch').checked = !!Number(DEFAULTS.HatchHours);
  updateStyleControls();
  renderPreview();
}

byId('reset').addEventListener('click', resetToDefaults);

byId('save').addEventListener('click', function () {
  closeWith(readForm());
});
</script>
</body>
</html>`;
}

module.exports = {
  buildHtml: buildHtml,
  DEFAULTS: DEFAULTS
};
