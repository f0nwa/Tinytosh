#ifndef WEB_APP_JS_H
#define WEB_APP_JS_H

#include <pgmspace.h>

static const char WEB_APP_JS[] PROGMEM = R"rawliteral(
let formDirty = false;
let initialListsHydrated = false;
function updateVisibility(){
  var pairs = [['autoDetect','manualFields',true], ['nightMode','nightFields',false], ['showTime', 'timeContent',false], ['showCalendar', 'calendarContent',false], ['showWeather','weatherContent',false], ['showDaylight','daylightContent',false], ['showMoon','moonContent',false], ['showIss','issContent',false], ['showFlight','flightContent',false], ['showPopulation','popContent',false], ['showPc','pcContent',false], ['showCrypto','cryptoContent',false], ['showCurrency','currencyContent',false], ['showStock','stockContent',false], ['showAQI','aqiContent',false], ['showMedia','mediaContent',false], ['showBambu','bambuContent',false], ['showPixelMac','pixelMacContent',false], ['customWeatherSyncChk','customWeatherSyncFields',false], ['customAqiSyncChk','customAqiSyncFields',false], ['customStockSyncChk','customStockSyncFields',false], ['customCryptoSyncChk','customCryptoSyncFields',false], ['customCurrencySyncChk','customCurrencySyncFields',false], ['customIssSyncChk','customIssSyncFields',false], ['customFlightSyncChk','customFlightSyncFields',false]];
  pairs.forEach(p => {
    var ch = document.getElementById(p[0]); if(!ch) return;
    var target = document.getElementById(p[1]);
    var shouldHide = p[2] ? ch.checked : !ch.checked;
    target.className = shouldHide ? 'collapsible hidden' : 'collapsible';
    target.querySelectorAll('input, select').forEach(el => el.disabled = shouldHide);
  });
  var ac = document.getElementById('autoCycle');
  var si = document.getElementById('screenIntInput');
  if(ac && si) si.disabled = !ac.checked;
  updateFlightSecondaryVisibility();
  updateValueLimits('weather', 6);
  updateValueLimits('aqi', 6);
}
function updateFlightSecondaryVisibility(){
  var radarChk = document.getElementById('flightModeRadar');
  if(!radarChk) return;
  var shouldHide = !radarChk.checked;
  ['flightPrimaryGroup', 'flightSecondaryGroup'].forEach(id => {
    var group = document.getElementById(id);
    if(!group) return;
    group.className = shouldHide ? 'collapsible hidden' : 'collapsible';
    group.querySelectorAll('input').forEach(el => el.disabled = shouldHide);
  });
}
function updatePinSelects() {
  const selects = document.querySelectorAll('.hw-pin');
  const vals = Array.from(selects).map(s => s.value);
  selects.forEach(sel => {
    Array.from(sel.options).forEach(opt => {
      opt.disabled = vals.includes(opt.value) && opt.value !== sel.value;
    });
  });
}
document.querySelectorAll('.hw-pin').forEach(s => s.addEventListener('change', updatePinSelects));
updatePinSelects();
function updateValueLimits(prefix, maxNoHeader) {
  const headerRadio = document.querySelector('[name="'+prefix+'_show_header"]:checked');
  const max = (headerRadio && headerRadio.value === '1') ? 3 : maxNoHeader;
  const boxes = document.querySelectorAll('.'+prefix+'-val-chk');
  const checked = Array.from(boxes).filter(cb => cb.checked);
  if (checked.length > max) checked.slice(max).forEach(cb => cb.checked = false);
  const checkedCount = Array.from(boxes).filter(cb => cb.checked).length;
  boxes.forEach(cb => { cb.disabled = !cb.checked && checkedCount >= max; });
}
function updateNightAction() {
  var action = document.getElementById('nightActionSelect').value;
  var dimCont = document.getElementById('dimStartContainer');
  if (action === '3') { dimCont.style.display = 'block'; } else { dimCont.style.display = 'none'; }
}
document.getElementById('nightActionSelect').addEventListener('change', updateNightAction);
updateNightAction();
window.updateRowControls = function(containerId, maxLimit) { const container = document.getElementById(containerId); if(!container) return; const rows = container.children; const addBtn = container.nextElementSibling; if(addBtn && addBtn.tagName === 'BUTTON') { addBtn.style.display = rows.length >= maxLimit ? 'none' : 'block'; } const removeBtns = container.querySelectorAll('.btn-remove'); removeBtns.forEach(btn => { btn.style.display = rows.length <= 1 ? 'none' : 'flex'; }); };
window.removeRow = function(btn, containerId) { btn.parentElement.remove(); formDirty = true; updateRowControls(containerId, 5); };
window.addStockRow = function(val = null) { const container = document.getElementById('stock-list-container'); if (!container || container.children.length >= 5) return; const div = document.createElement('div'); div.className = 'multi-row'; const opts = (window.TINYTOSH_BOOT && window.TINYTOSH_BOOT.stockOpts) || ''; div.innerHTML = `<div class='input-wrapper'><label class='mt-0'>Track Stock:</label><select name='stock_symbols[]'>${opts}</select></div><button type='button' class='btn-remove' onclick="removeRow(this, 'stock-list-container')">-</button>`; container.appendChild(div); if (val) div.querySelector('select').value = val; formDirty = true; updateRowControls('stock-list-container', 5); if (window.applyUiLanguage) window.applyUiLanguage(window.currentUiLang); };
window.addCryptoRow = function(val = null) { const container = document.getElementById('crypto-list-container'); if (!container || container.children.length >= 5) return; const div = document.createElement('div'); div.className = 'multi-row'; const opts = (window.TINYTOSH_BOOT && window.TINYTOSH_BOOT.cryptoOpts) || ''; div.innerHTML = `<div class='input-wrapper'><label class='mt-0'>Track Crypto:</label><select name='crypto_ids[]'>${opts}</select></div><button type='button' class='btn-remove' onclick="removeRow(this, 'crypto-list-container')">-</button>`; container.appendChild(div); if (val) div.querySelector('select').value = val; formDirty = true; updateRowControls('crypto-list-container', 5); if (window.applyUiLanguage) window.applyUiLanguage(window.currentUiLang); };
window.addCurrencyRow = function(bVal = null, tVal = null, mVal = null) { const container = document.getElementById('currency-list-container'); if (!container || container.children.length >= 5) return; const div = document.createElement('div'); div.className = 'multi-row'; const cOpts = (window.TINYTOSH_BOOT && window.TINYTOSH_BOOT.currencyOpts) || ''; div.innerHTML = `<div class='input-wrapper'><label class='mt-0'>Base:</label><select name='currency_bases[]'>${cOpts}</select></div><div class='input-wrapper'><label class='mt-0'>Target:</label><select name='currency_targets[]'>${cOpts}</select></div><div class='input-wrapper'><label class='mt-0'>Mult:</label><select name='currency_multipliers[]'><option value='1'>1</option><option value='10'>10</option><option value='100'>100</option><option value='1000'>1000</option></select></div><button type='button' class='btn-remove' onclick="removeRow(this, 'currency-list-container')">-</button>`; container.appendChild(div); if (bVal) div.querySelector("select[name='currency_bases[]']").value = bVal; if (tVal) div.querySelector("select[name='currency_targets[]']").value = tVal; if (mVal) div.querySelector("select[name='currency_multipliers[]']").value = mVal; formDirty = true; updateRowControls('currency-list-container', 5); if (window.applyUiLanguage) window.applyUiLanguage(window.currentUiLang); };
['autoDetect', 'nightMode', 'showTime', 'showCalendar', 'showWeather', 'showDaylight', 'showMoon', 'showIss', 'showFlight', 'showPopulation', 'showPc', 'showCrypto', 'showCurrency', 'showStock', 'showAQI', 'showMedia', 'showBambu', 'showPixelMac', 'autoCycle', 'customWeatherSyncChk', 'customAqiSyncChk', 'customStockSyncChk', 'customCryptoSyncChk', 'customCurrencySyncChk', 'customIssSyncChk', 'customFlightSyncChk', 'flightModeRadar', 'flightModeClosest'].forEach(id => { var el=document.getElementById(id); if(el) el.addEventListener('change', updateVisibility); });
updateVisibility();
const countryGreetings = {
  'BY': 'Жыве Беларусь ⚪🔴⚪', 'UA': 'Слава Україні 🇺🇦', 'RU': 'Россия Будет Свободной ⚪🔵⚪',
  'GB': 'Cheers, Britain 🇬🇧', 'US': 'Howdy, America 🇺🇸', 'PL': 'Dzień dobry, Polsko 🇵🇱',
  'CA': 'Hello, Canada 🇨🇦', 'AU': 'G\'day, Australia 🇦🇺', 'FR': 'Bonjour, France 🇫🇷',
  'DE': 'Hallo, Deutschland 🇩🇪', 'IT': 'Viva l\'Italia 🇮🇹', 'ES': 'Viva España 🇪🇸',
  'JP': 'Konnichiwa, Japan 🇯🇵', 'BR': 'Olá, Brasil 🇧🇷', 'IN': 'Namaste, India 🇮🇳',
  'MX': 'Viva México 🇲🇽', 'ZA': 'Sawubona, South Africa 🇿🇦', 'NZ': 'Kia Ora, New Zealand 🇳🇿',
  'IE': 'Dia dhuit, Ireland 🇮🇪', 'CH': 'Grüezi, Switzerland 🇨🇭', 'NL': 'Hallo, Nederland 🇳🇱',
  'KR': 'Annyeonghaseyo, Korea 🇰🇷', 'GR': 'Yassou, Greece 🇬🇷'
};
function updateLiveHeader() {
  const cInput = document.querySelector('input[name="city"]');
  const cSel = document.querySelector('select[name="country_code"]');
  const tSel = document.querySelector('select[name="timezone"]');
  const city = (cInput && cInput.value) ? cInput.value : '--';
  const cName = (cSel && cSel.selectedIndex >= 0) ? cSel.options[cSel.selectedIndex].text : '--';
  const cCode = cSel ? cSel.value : null;
  const tz = (tSel && tSel.value) ? tSel.value : '--';
  const locInfo = document.getElementById('location-info');
  if (locInfo && city !== '--') locInfo.innerText = '📍 ' + city + ', ' + cName + ' (' + tz + ')';
  const greetingElement = document.getElementById('greetings-text');
  if (greetingElement) {
    if (cCode && countryGreetings[cCode]) { greetingElement.innerText = countryGreetings[cCode]; greetingElement.style.display = 'block'; }
    else { greetingElement.style.display = 'none'; }
  }
}
document.querySelector('input[name="city"]').addEventListener('input', updateLiveHeader);
document.querySelector('select[name="country_code"]').addEventListener('change', updateLiveHeader);
document.querySelector('select[name="timezone"]').addEventListener('change', updateLiveHeader);
function toggleNone() {
  const noneBox = document.getElementById('animNone');
  const others = document.querySelectorAll('.anim-chk');
  others.forEach(cb => {
    cb.disabled = noneBox.checked;
    if(noneBox.checked) cb.checked = false;
    cb.parentElement.style.opacity = noneBox.checked ? '0.5' : '1';
  });
}
function checkPopSafetyNet() {
  const wld = document.getElementById('popWldChk');
  const ctr = document.getElementById('popCtrChk');
  if (wld && ctr && !wld.checked && !ctr.checked) wld.checked = true;
  if (wld) document.querySelectorAll('.pop-wld-tile').forEach(el => el.classList.toggle('hidden', !wld.checked));
  if (ctr) document.querySelectorAll('.pop-ctr-tile').forEach(el => el.classList.toggle('hidden', !ctr.checked));
}
const wldCb = document.getElementById('popWldChk');
const ctrCb = document.getElementById('popCtrChk');
if(wldCb) wldCb.addEventListener('change', checkPopSafetyNet);
if(ctrCb) ctrCb.addEventListener('change', checkPopSafetyNet);
checkPopSafetyNet();
function checkSafetyNet() {
  if(!document.getElementById('animNone').checked) {
    let count = 0;
    document.querySelectorAll('.anim-chk').forEach(cb => { if(cb.checked) count++; });
    if(count === 0) {
      document.getElementById('animNone').checked = true;
      toggleNone();
    }
  }
}
const nb = document.getElementById('animNone');
if(nb) nb.addEventListener('change', toggleNone);
document.querySelectorAll('.anim-chk').forEach(cb => { cb.addEventListener('change', checkSafetyNet); });
toggleNone();
const list = document.getElementById('sortable-list');
const orderInput = document.getElementById('screenOrderInput');
function applyLiveTheme() { const root = document.documentElement; root.style.setProperty('--base-bg', document.getElementById('theme_bg').value); root.style.setProperty('--base-surface', document.getElementById('theme_card').value); root.style.setProperty('--base-primary', document.getElementById('theme_accent').value); root.style.setProperty('--base-text', document.getElementById('theme_text').value); }
['theme_bg', 'theme_card', 'theme_accent', 'theme_text'].forEach(id => { const el = document.getElementById(id); if (el) el.addEventListener('input', applyLiveTheme); });
function syncScreenOrder() {
  const items = [...list.querySelectorAll('.sortable-item')];
  let enabled = [], disabled = [];
  items.forEach(item => {
    const targetId = item.getAttribute('data-target');
    const cb = document.getElementById(targetId);
    if (cb && cb.checked) { item.classList.remove('disabled'); item.setAttribute('draggable', 'true'); enabled.push(item); }
    else { item.classList.add('disabled'); item.removeAttribute('draggable'); disabled.push(item); }
  });
  list.innerHTML = '';
  enabled.forEach(el => list.appendChild(el)); disabled.forEach(el => list.appendChild(el));
  updateOrderValue();
}
function reorderPhysicalPanels(orderCsv) {
  const container = document.getElementById('dynamic-panels-container');
  if (!container || !orderCsv) return;
  const orderArr = orderCsv.split(',');
  orderArr.forEach(id => { const panel = document.getElementById('panel-' + id); if (panel) container.appendChild(panel); });
}
function updateOrderValue() {
  const items = [...list.querySelectorAll('.sortable-item')];
  orderInput.value = items.map(item => item.getAttribute('data-id')).join(',');
  reorderPhysicalPanels(orderInput.value);
}
const panelCheckboxes = ['showTime', 'showCalendar', 'showWeather', 'showAQI', 'showDaylight', 'showMoon', 'showIss', 'showFlight', 'showPopulation', 'showCrypto', 'showCurrency', 'showStock', 'showPc', 'showMedia', 'showBambu', 'showPixelMac'];
panelCheckboxes.forEach(id => { const el = document.getElementById(id); if (el) el.addEventListener('change', syncScreenOrder); });
function getDragAfterEl(y) {
  return [...list.querySelectorAll('.sortable-item:not(.dragging):not(.disabled)')].reduce((closest, child) => {
    const box = child.getBoundingClientRect();
    const offset = y - box.top - box.height / 2;
    if (offset < 0 && offset > closest.offset) return { offset: offset, element: child };
    else return closest;
  }, { offset: Number.NEGATIVE_INFINITY }).element;
}
function moveItem(y) {
  const draggable = document.querySelector('.dragging');
  if (!draggable) return;
  const afterEl = getDragAfterEl(y);
  if (afterEl == null) {
    const firstDis = list.querySelector('.disabled');
    if (firstDis) list.insertBefore(draggable, firstDis);
    else list.appendChild(draggable);
  } else { list.insertBefore(draggable, afterEl); }
}
list.addEventListener('dragstart', e => { if (e.target.classList.contains('disabled')) { e.preventDefault(); return; } e.target.classList.add('dragging'); });
list.addEventListener('dragend', e => { e.target.classList.remove('dragging'); updateOrderValue(); formDirty = true; });
list.addEventListener('dragover', e => { e.preventDefault(); moveItem(e.clientY); });
list.addEventListener('touchstart', e => {
  const item = e.target.closest('.sortable-item');
  if (!item || item.classList.contains('disabled')) return;
  item.classList.add('dragging');
}, {passive: false});
list.addEventListener('touchmove', e => {
  if (!document.querySelector('.dragging')) return;
  e.preventDefault(); moveItem(e.touches[0].clientY);
}, {passive: false});
list.addEventListener('touchend', e => {
  const dragging = document.querySelector('.dragging');
  if (dragging) { dragging.classList.remove('dragging'); updateOrderValue(); formDirty = true; }
});
syncScreenOrder();
const CONFIG_FIELD_MAP = {
  sda_pin: ['hardware','sda_pin'], scl_pin: ['hardware','scl_pin'], button_pin: ['hardware','button_pin'], button_type: ['hardware','button_type'],
  refresh_min: ['general','refresh_min'], time_format: ['general','time_format'], auto_detect: ['general','auto_detect'], ui_lang: ['general','ui_lang'], display_lang: ['general','display_lang'],
  latitude: ['general','latitude'], longitude: ['general','longitude'], country: ['general','country'], country_code: ['general','country_code'],
  city: ['general','city'], timezone: ['general','timezone'], date_display: ['general','date_display'],
  theme_bg: ['theme','bg'], theme_card: ['theme','card'], theme_accent: ['theme','accent'], theme_text: ['theme','text'],
  night_mode: ['night','mode'], night_start: ['night','start'], night_end: ['night','end'], night_action: ['night','action'], night_dim_start: ['night','dim_start'],
  auto_cycle: ['screens','auto_cycle'], screen_int: ['screens','interval_sec'], anim_mask: ['screens','anim_mask'], screen_order: ['screens','order'],
  show_time: ['screens','show_time'], show_calendar: ['screens','show_calendar'], show_weather: ['screens','show_weather'], show_aqi: ['screens','show_aqi'],
  show_daylight: ['screens','show_daylight'], show_moon: ['screens','show_moon'], show_iss: ['screens','show_iss'], show_flight: ['screens','show_flight'], show_population: ['screens','show_population'], show_pc: ['screens','show_pc'],
  show_media: ['screens','show_media'], show_stock: ['screens','show_stock'], show_crypto: ['screens','show_crypto'], show_currency: ['screens','show_currency'],
  show_bambu: ['screens','show_bambu'], show_pixel_mac: ['screens','show_pixel_mac'], pixel_mac_reactions: ['screens','pixel_mac_reactions'],
  hide_empty_pc: ['screens','hide_empty_pc'], hide_empty_media: ['screens','hide_empty_media'], hide_empty_bambu: ['screens','hide_empty_bambu'], hide_empty_flight: ['screens','hide_empty_flight'],
  cal_start: ['calendar','start_day'], cal_hol: ['calendar','show_holidays'], cal_min: ['calendar','minimal'],
  temp_unit: ['weather','temp_unit'], round_temps: ['weather','round_temps'], weather_show_header: ['weather','show_header'], custom_weather_int_min: ['weather','custom_sync_min'], weather_values: ['weather','values'],
  aqi_type: ['aqi','type'], aqi_show_header: ['aqi','show_header'], custom_aqi_int_min: ['aqi','custom_sync_min'], aqi_values: ['aqi','values'],
  daylight_min: ['daylight','minimal'],
  moon_min: ['moon','minimal'],
  iss_mode: ['iss','mode'], iss_units: ['iss','units'], custom_iss_int_min: ['iss','custom_sync_min'],
  flight_mode: ['flight','mode'], flight_radius_nm: ['flight','radius_nm'], flight_units: ['flight','units'], flight_primary_info: ['flight','primary_info'], flight_secondary_info: ['flight','secondary_info'], custom_flight_int_min: ['flight','custom_sync_min'],
  pop_show_world: ['population','show_world'], pop_show_country: ['population','show_country'],
  stock_fn: ['stocks','fn'], custom_stock_int_min: ['stocks','custom_sync_min'], stock_symbols: ['stocks','symbols'],
  crypto_fn: ['crypto','fn'], custom_crypto_int_min: ['crypto','custom_sync_min'], crypto_ids: ['crypto','ids'],
  currency_fn: ['currency','fn'], custom_currency_int_min: ['currency','custom_sync_min'], currency_bases: ['currency','bases'], currency_targets: ['currency','targets'], currency_multipliers: ['currency','multipliers'],
  bambu_ip: ['printer','ip'], bambu_sn: ['printer','sn'], bambu_code: ['printer','code'],
};
document.querySelector('form').addEventListener('submit', function(e) {
  e.preventDefault();
  let mask = 0; document.querySelectorAll('.anim-chk').forEach(cb => { if(cb.checked) mask += parseInt(cb.value); });
  const formData = new FormData(e.target);
  const jsonObj = {};
  const NUMERIC_FIELDS = new Set(['sda_pin','scl_pin','button_pin','refresh_min','screen_int','night_action','flight_radius_nm','latitude','longitude','anim_mask','weather_show_header','aqi_show_header','custom_weather_int_min','custom_aqi_int_min','custom_stock_int_min','custom_crypto_int_min','custom_currency_int_min','custom_iss_int_min','custom_flight_int_min']);
  formData.forEach((value, key) => {
    if (value === 'on') jsonObj[key] = 1;
    else if (NUMERIC_FIELDS.has(key) && value.trim() !== '' && !isNaN(value)) jsonObj[key] = Number(value);
    else jsonObj[key] = value;
  });
  e.target.querySelectorAll('input[type="checkbox"]').forEach(cb => { jsonObj[cb.name] = cb.checked ? 1 : 0; });
  const stockRows = Array.from(e.target.querySelectorAll('select[name="stock_symbols[]"]')).map(s => s.value);
  const cryptoRows = Array.from(e.target.querySelectorAll('select[name="crypto_ids[]"]')).map(s => Number(s.value));
  const currBases = Array.from(e.target.querySelectorAll('select[name="currency_bases[]"]')).map(s => s.value);
  const currTargets = Array.from(e.target.querySelectorAll('select[name="currency_targets[]"]')).map(s => s.value);
  const currMults = Array.from(e.target.querySelectorAll('select[name="currency_multipliers[]"]')).map(s => Number(s.value));
  if (initialListsHydrated || stockRows.length > 0) jsonObj['stock_symbols'] = stockRows;
  if (initialListsHydrated || cryptoRows.length > 0) jsonObj['crypto_ids'] = cryptoRows;
  if (initialListsHydrated || currBases.length > 0) { jsonObj['currency_bases'] = currBases; jsonObj['currency_targets'] = currTargets; jsonObj['currency_multipliers'] = currMults; }
  jsonObj['weather_values'] = Array.from(e.target.querySelectorAll('.weather-val-chk:checked')).map(cb => cb.dataset.key);
  jsonObj['aqi_values'] = Array.from(e.target.querySelectorAll('.aqi-val-chk:checked')).map(cb => cb.dataset.key);
  const customSyncPairs = [['customWeatherSyncChk','customWeatherSyncInt','custom_weather_int_min'], ['customAqiSyncChk','customAqiSyncInt','custom_aqi_int_min'], ['customStockSyncChk','customStockSyncInt','custom_stock_int_min'], ['customCryptoSyncChk','customCryptoSyncInt','custom_crypto_int_min'], ['customCurrencySyncChk','customCurrencySyncInt','custom_currency_int_min'], ['customIssSyncChk','customIssSyncInt','custom_iss_int_min'], ['customFlightSyncChk','customFlightSyncInt','custom_flight_int_min']];
  customSyncPairs.forEach(([chkId, intId, key]) => { const chk = document.getElementById(chkId); const intEl = document.getElementById(intId); jsonObj[key] = (chk && chk.checked && intEl) ? Number(intEl.value) : -1; });
  jsonObj['anim_mask'] = mask;
  jsonObj['screen_order'] = document.getElementById('screenOrderInput').value;
  if (typeof jsonObj['city'] === 'string') {
    jsonObj['city'] = jsonObj['city'].trim();
  }
  const btn = document.querySelector('button[type="submit"]');
  const trBtn = (s) => window.t ? window.t(s) : s;
  btn.innerText = trBtn('⏳ Saving...');
  btn.style.opacity = '0.7';
  btn.disabled = true;
  const grouped = {};
  Object.keys(jsonObj).forEach(k => { const m = CONFIG_FIELD_MAP[k]; if (m) { if (!grouped[m[0]]) grouped[m[0]] = {}; grouped[m[0]][m[1]] = jsonObj[k]; } });
  fetch('/save', { method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(grouped) })
    .then(r => {
      if (r.ok) {
        btn.innerText = trBtn('✅ Saved Successfully!');
        btn.style.backgroundColor = 'var(--text-main)';
        formDirty = false;
        setTimeout(() => updateData(true), 1000);
      } else { throw new Error('Backend Error'); }
    })
    .catch(e => {
      btn.innerText = trBtn('❌ Failed to Save');
      btn.style.backgroundColor = 'var(--text-main)';
    })
    .finally(() => {
      setTimeout(() => {
        btn.innerText = '💾 Save & Apply All Settings';
        if (window.applyUiLanguage) { const ul = document.getElementById('ui_lang'); window.applyUiLanguage(ul ? ul.value : 'en'); }
        btn.style.backgroundColor = 'var(--primary-main)';
        btn.style.opacity = '1';
        btn.disabled = false;
      }, 3000);
    });
});
formDirty = false;
document.querySelector('form').addEventListener('input', () => formDirty = true);
document.querySelector('form').addEventListener('change', () => formDirty = true);
let otaBusy = false;
const SYNC_TOGGLES = { location:'autoDetect', 1:'showCalendar', 2:'showWeather', 3:'showAQI', 4:'showDaylight', 5:'showMoon', 6:'showIss', 7:'showFlight', 8:'showPopulation', 9:'showStock', 10:'showCrypto', 11:'showCurrency' };
let syncStatus = {}, syncReceivedAt = 0;
function isRuLang() { return (window.currentUiLang || (window.TINYTOSH_BOOT && window.TINYTOSH_BOOT.uiLang) || document.documentElement.lang) === 'ru'; }
function fmtSyncAgo(s) {
  const ru = isRuLang();
  if (s < 60) return ru ? (s + ' с назад') : (s + ' s ago');
  if (s < 3600) return ru ? (Math.floor(s / 60) + ' мин назад') : (Math.floor(s / 60) + ' min ago');
  return ru ? (Math.floor(s / 3600) + ' ч назад') : (Math.floor(s / 3600) + ' h ago');
}
function fmtSyncCountdown(s) { return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0'); }
function fmtSyncError(code) {
  const ru = isRuLang();
  if (typeof code === 'number' && code > 0) return 'HTTP ' + code;
  if (typeof code === 'number' && code < 0) return ru ? 'Ошибка сети' : 'Network error';
  return ru ? 'Ошибка API' : 'API error';
}
function renderSync() {
  const ru = isRuLang();
  const elapsed = Math.floor((Date.now() - syncReceivedAt) / 1000);
  Object.keys(SYNC_TOGGLES).forEach(key => {
    const badge = document.getElementById('sync-badge-' + key);
    if (!badge) return;
    const toggle = document.getElementById(SYNC_TOGGLES[key]);
    const s = syncStatus[key];
    const visible = !!(s && toggle && toggle.checked);
    let text = '';
    if (visible && s.state === 'ok') {
      text = (ru ? 'ОК · ' : 'OK · ') + fmtSyncAgo((s.ago || 0) + elapsed);
    } else if (visible && (s.state === 'error' || s.state === 'retrying')) {
      text = fmtSyncError(s.code);
      if (s.limit) text += ' · ' + s.failures + '/' + s.limit;
      else if (s.failures > 1) text += ' · ×' + s.failures;
      if (s.retry_in !== undefined) {
        const left = s.retry_in - elapsed;
        text += left > 0 ? ((ru ? ' · повтор ' : ' · retry in ') + fmtSyncCountdown(left)) : (ru ? ' · повтор…' : ' · retrying…');
      }
    } else if (visible) {
      text = ru ? 'Ожидание синхронизации' : 'Waiting for sync';
    }
    badge.className = 'sync-badge ' + (visible ? s.state : 'hidden');
    badge.innerHTML = "<span class='sync-dot'></span>";
    badge.appendChild(document.createTextNode(text));
  });
}
setInterval(renderSync, 1000);

function updateData(includeConfig = false) { if (otaBusy) return; const needCfg = Boolean(includeConfig || !initialListsHydrated); fetch(needCfg ? '/update' : '/update?mode=status').then(r => r.json()).then(d => {
  if (d.sync) { syncStatus = d.sync; syncReceivedAt = Date.now(); renderSync(); }
  const escHtml = (v) => String(v === undefined || v === null ? '' : v).replace(/[&<>"']/g, m => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[m]));
  const set = (id, val, html=false) => { const el = document.getElementById(id); if(el) { if(html) el.innerHTML = val; else el.innerText = val; return true; } return false; };
  const hide = (id, state) => { const el = document.getElementById(id); if(el) el.classList.toggle('hidden', state); };
  const setVal = (name, val) => { const el = document.querySelector('[name="'+name+'"]'); if(el && document.activeElement !== el) el.value = val; };
  const setCb = (id, val, byName=false) => { const el = byName ? document.querySelector('[name="'+id+'"]') : document.getElementById(id); if(el) el.checked = (val === 1 || val === true || val === '1'); };
  const setRadio = (name, val) => { const el = document.querySelector('[name="'+name+'"][value="'+val+'"]'); if(el) el.checked = true; };
  if (d.config !== undefined && !initialListsHydrated) {
    const prevDirty = formDirty;
    const c = d.config;
    const stCont = document.getElementById('stock-list-container'); if (stCont && stCont.children.length === 0) { (c.stocks.symbols && c.stocks.symbols.length > 0 ? c.stocks.symbols : ['AAPL']).forEach(s => window.addStockRow(s)); }
    const crCont = document.getElementById('crypto-list-container'); if (crCont && crCont.children.length === 0) { (c.crypto.ids && c.crypto.ids.length > 0 ? c.crypto.ids : [90]).forEach(cId => window.addCryptoRow(cId)); }
    const cuCont = document.getElementById('currency-list-container'); if (cuCont && cuCont.children.length === 0) { if (c.currency.bases && c.currency.bases.length > 0) { for(let i=0; i<c.currency.bases.length; i++) window.addCurrencyRow(c.currency.bases[i], c.currency.targets[i], c.currency.multipliers[i]); } else { window.addCurrencyRow('usd', 'eur', 1); } }
    formDirty = prevDirty;
    initialListsHydrated = true;
  }
  if (d.config !== undefined && !formDirty) {
    const c = d.config;
    setVal('theme_bg', c.theme.bg || '#000000'); setVal('theme_card', c.theme.card || '#111111'); setVal('theme_accent', c.theme.accent || '#ffffff'); setVal('theme_text', c.theme.text || '#ffffff'); applyLiveTheme();
    setVal('sda_pin', c.hardware.sda_pin);
    setVal('scl_pin', c.hardware.scl_pin);
    setVal('button_pin', c.hardware.button_pin);
    setRadio('button_type', c.hardware.button_type);
    updatePinSelects();
    setVal('refresh_min', c.general.refresh_min);
    setVal('ui_lang', c.general.ui_lang || 'en');
    setVal('display_lang', c.general.display_lang || 'en');
    if (window.applyUiLanguage) window.applyUiLanguage(c.general.ui_lang || 'en');
    setCb('autoCycle', c.screens.auto_cycle);
    setVal('screen_int', c.screens.interval_sec);
    setRadio('time_format', c.general.time_format);
    setCb('autoDetect', c.general.auto_detect);
    setVal('latitude', c.general.latitude);
    setVal('longitude', c.general.longitude);
    setVal('country', c.general.country);
    setVal('country_code', c.general.country_code);
    setVal('city', c.general.city);
    setVal('timezone', c.general.timezone);
    setCb('nightMode', c.night.mode);
    setVal('night_start', c.night.start);
    setVal('night_end', c.night.end);
    setVal('night_action', c.night.action);
    setVal('night_dim_start', c.night.dim_start);
    updateNightAction();
    setCb('showTime', c.screens.show_time);
    setCb('date_display', c.general.date_display, true);
    setCb('showCalendar', c.screens.show_calendar);
    setRadio('cal_start', c.calendar.start_day);
    setCb('cal_hol', c.calendar.show_holidays, true);
    setCb('cal_min', c.calendar.minimal, true);
    setCb('showWeather', c.screens.show_weather);
    setRadio('temp_unit', c.weather.temp_unit);
    setCb('round_temps', c.weather.round_temps, true);
    setRadio('weather_show_header', c.weather.show_header ? 1 : 0);
    document.querySelectorAll('.weather-val-chk').forEach(cb => { cb.checked = (c.weather.values || []).includes(cb.dataset.key); });
    updateValueLimits('weather', 6);
    setCb('customWeatherSyncChk', c.weather.custom_sync_min > 0 ? 1 : 0);
    setVal('custom_weather_int_min', c.weather.custom_sync_min > 0 ? c.weather.custom_sync_min : c.general.refresh_min);
    setCb('showAQI', c.screens.show_aqi);
    setRadio('aqi_type', c.aqi.type);
    setRadio('aqi_show_header', c.aqi.show_header ? 1 : 0);
    document.querySelectorAll('.aqi-val-chk').forEach(cb => { cb.checked = (c.aqi.values || []).includes(cb.dataset.key); });
    updateValueLimits('aqi', 6);
    setCb('customAqiSyncChk', c.aqi.custom_sync_min > 0 ? 1 : 0);
    setVal('custom_aqi_int_min', c.aqi.custom_sync_min > 0 ? c.aqi.custom_sync_min : c.general.refresh_min);
    setCb('showDaylight', c.screens.show_daylight);
    setCb('daylight_min', c.daylight.minimal, true);
    setCb('showMoon', c.screens.show_moon);
    setCb('moon_min', c.moon.minimal, true);
    setCb('showIss', c.screens.show_iss);
    setRadio('iss_mode', c.iss.mode);
    setRadio('iss_units', c.iss.units);
    setCb('customIssSyncChk', c.iss.custom_sync_min > 0 ? 1 : 0);
    setVal('custom_iss_int_min', c.iss.custom_sync_min > 0 ? c.iss.custom_sync_min : c.general.refresh_min);
    setCb('showFlight', c.screens.show_flight);
    setRadio('flight_mode', c.flight.mode);
    setVal('flight_radius_nm', c.flight.radius_nm);
    setRadio('flight_units', c.flight.units);
    setRadio('flight_primary_info', c.flight.primary_info);
    setRadio('flight_secondary_info', c.flight.secondary_info);
    setCb('customFlightSyncChk', c.flight.custom_sync_min > 0 ? 1 : 0);
    setVal('custom_flight_int_min', c.flight.custom_sync_min > 0 ? c.flight.custom_sync_min : c.general.refresh_min);
    setCb('showPopulation', c.screens.show_population);
    setCb('pop_show_world', c.population.show_world, true);
    setCb('pop_show_country', c.population.show_country, true);
    setCb('showPc', c.screens.show_pc);
    setCb('showStock', c.screens.show_stock); setCb('stock_fn', c.stocks.fn, true);
    setCb('customStockSyncChk', c.stocks.custom_sync_min > 0 ? 1 : 0);
    setVal('custom_stock_int_min', c.stocks.custom_sync_min > 0 ? c.stocks.custom_sync_min : c.general.refresh_min);
    const stCont = document.getElementById('stock-list-container'); if (stCont) { stCont.innerHTML = ''; (c.stocks.symbols && c.stocks.symbols.length > 0 ? c.stocks.symbols : ['AAPL']).forEach(s => window.addStockRow(s)); }
    setCb('showCrypto', c.screens.show_crypto); setCb('crypto_fn', c.crypto.fn, true);
    setCb('customCryptoSyncChk', c.crypto.custom_sync_min > 0 ? 1 : 0);
    setVal('custom_crypto_int_min', c.crypto.custom_sync_min > 0 ? c.crypto.custom_sync_min : c.general.refresh_min);
    const crCont = document.getElementById('crypto-list-container'); if (crCont) { crCont.innerHTML = ''; (c.crypto.ids && c.crypto.ids.length > 0 ? c.crypto.ids : [90]).forEach(cId => window.addCryptoRow(cId)); }
    setCb('showCurrency', c.screens.show_currency); setCb('currency_fn', c.currency.fn, true);
    setCb('customCurrencySyncChk', c.currency.custom_sync_min > 0 ? 1 : 0);
    setVal('custom_currency_int_min', c.currency.custom_sync_min > 0 ? c.currency.custom_sync_min : c.general.refresh_min);
    const cuCont = document.getElementById('currency-list-container'); if (cuCont) { cuCont.innerHTML = ''; if (c.currency.bases && c.currency.bases.length > 0) { for(let i=0; i<c.currency.bases.length; i++) window.addCurrencyRow(c.currency.bases[i], c.currency.targets[i], c.currency.multipliers[i]); } else { window.addCurrencyRow('usd', 'eur', 1); } }
    setCb('showMedia', c.screens.show_media);
    setCb('showBambu', c.screens.show_bambu);
    setCb('showPixelMac', c.screens.show_pixel_mac);
    setCb('pixelMacReactions', c.screens.pixel_mac_reactions !== undefined ? c.screens.pixel_mac_reactions : 1);
    setVal('bambu_ip', c.printer.ip);
    setVal('bambu_sn', c.printer.sn);
    setVal('bambu_code', c.printer.code);
    setCb('hide_empty_pc', c.screens.hide_empty_pc, true);
    setCb('hide_empty_media', c.screens.hide_empty_media, true);
    setCb('hide_empty_bambu', c.screens.hide_empty_bambu, true);
    setCb('hide_empty_flight', c.screens.hide_empty_flight, true);
    const mask = c.screens.anim_mask;
    document.querySelectorAll('.anim-chk').forEach(cb => { cb.checked = (mask & parseInt(cb.value)) !== 0; });
    const noneBox = document.getElementById('animNone');
    if (noneBox) { noneBox.checked = (mask === 0); toggleNone(); }
    if (c.screens.order && !document.querySelector('.dragging')) {
      const orderArr = c.screens.order.split(',');
      const list = document.getElementById('sortable-list');
      if (list) {
        const items = [...list.querySelectorAll('.sortable-item')];
        orderArr.forEach(id => { const item = items.find(el => el.getAttribute('data-id') === id); if(item) list.appendChild(item); });
        updateOrderValue();
      }
    }
    updateVisibility();
    syncScreenOrder();
    formDirty = false;
  }
  const st = d.status || {};
  set('time-display', st.general && st.general.time);
  set('preview-time', st.general && st.general.time);
  set('preview-date', st.general && st.general.date);
  set('preview-tz', d.config && d.config.general.timezone);
  if (st.calendar && st.calendar.count !== undefined) { const trCal = (s) => window.t ? window.t(s) : s; set('preview-hol', st.calendar.count > 0 ? st.calendar.count : trCal('No holiday data')); }
  updateLiveHeader();
  const weatherFieldMap = { feels: 'apparent_temperature', humidity: 'humidity', wind: 'wind_speed', precipitation: 'precipitation_probability', pressure: 'pressure', visibility: 'visibility' };
  if (st.weather && st.weather.temp !== undefined && st.weather.temp !== 'nan') {
    const tempUnit = d.config ? d.config.weather.temp_unit : 'C';
    if (!set('value-temp', st.weather.temp + ' °' + tempUnit)) { location.reload(); return; }
    hide('weather-no-data', true); hide('weather-grid', false);
    const tr = (s) => window.t ? window.t(s) : s;
    const weatherUnitMap = { feels: ' °'+tempUnit, humidity: '%', wind: tr(' km/h'), precipitation: '%', pressure: tr(' hPa'), visibility: tr(' km') };
    Object.keys(weatherFieldMap).forEach(k => { const raw = st.weather[weatherFieldMap[k]]; if (raw !== undefined && raw !== 'nan') set('value-'+k, raw + weatherUnitMap[k]); });
    set('weather-upd', tr('Last Update: ' + st.weather.update_time));
  } else { hide('weather-no-data', false); hide('weather-grid', true); }
  const tr = (s) => window.t ? window.t(s) : s;
  const aqiUnitMap = { pm25: ' <small>µg</small>', pm10: ' <small>µg</small>', no2: ' <small>µg</small>', co: ' <small>µg</small>', co2: ' <small>ppm</small>', so2: ' <small>µg</small>', o3: ' <small>µg</small>', dust: ' <small>µg</small>', uv: '', ch4: ' <small>ppb</small>' };
  if (st.aqi && st.aqi.index !== undefined && st.aqi.index !== 'nan') {
    if (!set('value-aqi', st.aqi.index)) { location.reload(); return; }
    hide('aqi-no-data', true); hide('aqi-grid', false);
    const aqiLabel = document.querySelector('#value-aqi + .tile-label'); if(aqiLabel) aqiLabel.innerText = tr(st.aqi.status) + ' ' + tr('Index');
    Object.keys(aqiUnitMap).forEach(k => { const raw = st.aqi[k]; if (raw !== undefined && raw !== 'nan') set('value-'+k, raw + aqiUnitMap[k], true); });
    set('aqi-upd', tr('Last Update: ' + st.weather.update_time));
  } else { hide('aqi-no-data', false); hide('aqi-grid', true); }
  if (st.daylight && st.daylight.sunrise !== undefined) {
    hide('daylight-no-data', true); hide('daylight-grid', false);
    set('val-sunrise', st.daylight.sunrise);
    set('val-sunset', st.daylight.sunset);
    set('val-noon', st.daylight.solar_noon);
    set('val-length', tr(st.daylight.day_length));
  } else { hide('daylight-no-data', false); hide('daylight-grid', true); }
  if (st.moon && st.moon.phase !== undefined) {
    hide('moon-no-data', true); hide('moon-grid', false);
    set('val-moon-phase', tr(st.moon.phase));
    set('val-moon-illum', st.moon.illum + '%');
    set('val-moon-rise', st.moon.rise);
    set('val-moon-set', st.moon.set);
  } else { hide('moon-no-data', false); hide('moon-grid', true); }
  if (st.iss && st.iss.over !== undefined) {
    hide('iss-no-data', true); hide('iss-grid', false);
    set('val-iss-over', st.iss.over || '--');
    set('val-iss-alt', tr(st.iss.altitude));
    set('val-iss-speed', tr(st.iss.velocity));
    set('val-iss-dist', tr(st.iss.distance));
  } else { hide('iss-no-data', false); hide('iss-grid', true); }
  if (st.population && (st.population.world_live !== undefined || st.population.country_live !== undefined)) {
    hide('pop-no-data', true); hide('pop-grid', false);
    const formatNum = (str) => { return str.replace(/\B(?=(\d{3})+(?!\d))/g, ','); };
    if (st.population.world_live !== undefined) {
      set('val-pop-wld', formatNum(st.population.world_live));
      set('val-pop-wld-gr', (parseFloat(st.population.world_growth) > 0 ? '+' : '') + st.population.world_growth + '%');
      set('lbl-pop-wld', tr('World Population'));
    }
    if (st.population.country_live !== undefined) {
      set('val-pop-ctr', formatNum(st.population.country_live));
      set('val-pop-ctr-gr', (parseFloat(st.population.country_growth) > 0 ? '+' : '') + st.population.country_growth + '%');
      const cCode = (d.config && d.config.general.country_code) ? d.config.general.country_code.toUpperCase() : 'CTR';
      set('lbl-pop-ctr', cCode + ' ' + tr('Population'));
      set('lbl-pop-ctr-gr', cCode + ' ' + tr('Growth'));
    }
  } else { hide('pop-no-data', false); hide('pop-grid', true); }
  if (st.stocks && st.stocks.data && st.stocks.data.length > 0) {
    hide('stock-no-data', true); hide('stock-grid', false); let p='', c='';
    st.stocks.data.forEach(s => { p += escHtml(s.symbol) + ': $' + escHtml(s.price) + '<br>'; c += (parseFloat(s.change) >= 0 ? '+' : '') + escHtml(s.change) + '%<br>'; });
    set('stock-price', p, true); set('stock-change', c, true); set('stock-upd', tr('Last Update: ' + st.weather.update_time));
  } else { hide('stock-no-data', false); hide('stock-grid', true); }
  if (st.crypto && st.crypto.data && st.crypto.data.length > 0) {
    hide('crypto-no-data', true); hide('crypto-grid', false); let p='', c='';
    st.crypto.data.forEach(s => { p += escHtml(s.symbol) + ': $' + escHtml(s.price) + '<br>'; c += (parseFloat(s.change) >= 0 ? '+' : '') + escHtml(s.change) + '%<br>'; });
    set('crypto-price', p, true); set('crypto-change', c, true); set('crypto-upd', tr('Last Update: ' + st.weather.update_time));
  } else { hide('crypto-no-data', false); hide('crypto-grid', true); }
  if (st.currency && st.currency.data && st.currency.data.length > 0) {
    hide('currency-no-data', true); hide('currency-grid', false); let b='', t='';
    st.currency.data.forEach(s => { b += escHtml(s.base_text) + '<br>'; t += escHtml(s.target_text) + '<br>'; });
    set('currency-base-val', b, true); set('currency-target-val', t, true); set('currency-upd', tr('Last Update: ' + st.weather.update_time));
  } else { hide('currency-no-data', false); hide('currency-grid', true); }
  if (st.pc && st.pc.cpu !== undefined && st.pc.cpu !== '0.00' && st.pc.cpu !== '0') {
    if (!set('pc-cpu', Math.round(parseFloat(st.pc.cpu)) + '%')) { location.reload(); return; }
    hide('pc-no-data', true); hide('pc-grid', false);
    set('pc-net', Math.round(parseFloat(st.pc.net)) + tr(' KB/s'));
    set('pc-ram', Math.round(parseFloat(st.pc.ram)) + '%');
    set('pc-disk', Math.round(parseFloat(st.pc.disk)) + '%');
  } else { hide('pc-no-data', false); hide('pc-grid', true); }
  if (st.media && st.media.name && st.media.name !== '' && st.media.author && st.media.author !== '') {
    hide('media-no-data', true); hide('media-grid', false);
    let s = st.media.status || 'stopped';
    set('web-media-status', tr(s.charAt(0).toUpperCase() + s.slice(1)));
    set('web-media-name', st.media.name);
    set('web-media-author', st.media.author);
    set('web-media-album', st.media.album || tr('Unknown'));
  } else { hide('media-no-data', false); hide('media-grid', true); }
  if (st.printer !== undefined) {
    hide('bambu-no-data', true); hide('bambu-grid', false);
    set('bambu-status', tr(st.printer.status));
    set('bambu-prog', st.printer.progress + '% | ' + st.printer.time + tr('m') + '<br><span style="font-size:0.9rem">' + tr('Layer:') + ' ' + st.printer.layer + '/' + st.printer.total_layers + '</span>', true);
    set('bambu-temps', tr('Nozzle:') + ' ' + parseFloat(st.printer.nozzle).toFixed(1) + '/' + parseFloat(st.printer.nozzle_target).toFixed(1) + '<br>' + tr('Bed:') + ' ' + parseFloat(st.printer.bed).toFixed(1) + '/' + parseFloat(st.printer.bed_target).toFixed(1), true);
    set('bambu-fans', tr('Part:') + ' ' + st.printer.fan_part + ' | ' + tr('Aux:') + ' ' + st.printer.fan_aux);
  } else { hide('bambu-no-data', false); hide('bambu-grid', true); }
  if (st.flight !== undefined) {
    hide('flight-no-data', true); hide('flight-grid', false);
    set('flight-count', st.flight.count);
    var flClosest = st.flight.callsign ? escHtml(st.flight.callsign) : '--';
    if (st.flight.route !== undefined) { flClosest += "<br><span style='font-size:0.8rem'>" + escHtml(st.flight.route) + '</span>'; }
    set('flight-closest', flClosest, true);
  } else { hide('flight-no-data', false); hide('flight-grid', true); }
  if (st.pc && st.pc.status !== undefined) set('pc-link-status', window.t ? window.t(st.pc.status) : st.pc.status);
}).catch(e => console.log('Sync error:', e)); }
document.querySelectorAll('.lang-btn').forEach(btn => btn.addEventListener('click', () => { const lang = btn.dataset.lang; window.currentUiLang = lang; if (window.applyUiLanguage) window.applyUiLanguage(lang); renderSync(); fetch('/lang', { method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify({ ui_lang: lang }) }).then(() => updateData(true)).catch(()=>{}); }));
const uiLangSel = document.getElementById('ui_lang'); if (uiLangSel) uiLangSel.addEventListener('change', () => { if (window.applyUiLanguage) window.applyUiLanguage(uiLangSel.value); });
let otaGithubUrl = '';
const otaCheckBtn = document.getElementById('ota-check-btn');
const otaGhBtn = document.getElementById('ota-github-btn');
const otaUpBtn = document.getElementById('ota-upload-btn');
const otaStatus = document.getElementById('ota-status');
const otaFile = document.getElementById('ota-file');
const otaProgress = document.getElementById('ota-progress-bar');
const otaProgressWrap = document.getElementById('ota-progress-wrap');
const otaText = text => window.t ? window.t(text) : text;
function setOtaBusy(busy) {
  otaBusy = busy;
  for (const control of [
    otaCheckBtn, otaGhBtn, otaUpBtn, otaFile,
    document.getElementById('ota-rollback-btn'),
    document.getElementById('cfg-import-btn'),
    document.getElementById('cfg-export-btn'),
    document.getElementById('cfg-import-file'),
    document.querySelector('form button[type="submit"]')
  ]) {
    if (control) control.disabled = busy;
  }
  document.querySelectorAll('.lang-btn').forEach(b => { b.disabled = busy; });
}
async function fetchOta(path, options, timeoutMs) {
  const signal = typeof AbortSignal !== 'undefined' && typeof AbortSignal.timeout === 'function'
    ? AbortSignal.timeout(timeoutMs) : undefined;
  const response = await fetch(path, { ...options, signal, cache: 'no-store' });
  const data = await response.json();
  if (!response.ok || data.error) throw new Error(data.error || ('HTTP ' + response.status));
  return data;
}
function otaRebooting() {
  otaStatus.textContent = otaText('Update complete! Rebooting...');
  setTimeout(() => location.reload(), 6000);
}
otaCheckBtn.addEventListener('click', async () => {
  if (otaBusy) return;
  setOtaBusy(true);
  otaGithubUrl = '';
  otaGhBtn.classList.add('hidden');
  otaStatus.textContent = otaText('Checking for updates...');
  try {
    const info = await fetchOta('/ota/check', {}, 70000);
    if (info.update_available) {
      otaGithubUrl = document.getElementById('display_lang').value === 'ru' ? info.ru_url : info.en_url;
    }
    otaGhBtn.classList.toggle('hidden', !otaGithubUrl);
    otaStatus.textContent = info.update_available
      ? otaText('New version available: ') + 'v' + info.latest
      : otaText('Up to date: ') + 'v' + info.current + ' (' + otaText('latest') + ': v' + info.latest + ')';
  } catch (error) {
    otaStatus.textContent = otaText('Check failed: ') + error.message;
  } finally {
    setOtaBusy(false);
  }
});
otaGhBtn.addEventListener('click', async () => {
  if (otaBusy || !otaGithubUrl) return;
  setOtaBusy(true);
  otaStatus.textContent = otaText('Downloading & flashing via Wi-Fi... Do not unplug!');
  try {
    await fetchOta('/ota/github', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ url: otaGithubUrl })
    }, 240000);
    otaRebooting();
  } catch (error) {
    otaStatus.textContent = otaText('Update failed: ') + error.message;
    setOtaBusy(false);
  }
});
otaUpBtn.addEventListener('click', () => {
  if (otaBusy) return;
  const file = otaFile.files[0];
  if (!file || !file.size) {
    otaStatus.textContent = otaText('Please select a .bin file first.');
    return;
  }
  if (file.size > Number(otaFile.dataset.maxSize)) {
    otaStatus.textContent = otaText('The firmware file does not fit in the OTA partition.');
    return;
  }
  setOtaBusy(true);
  otaProgressWrap.classList.remove('hidden');
  otaProgress.style.width = '0%';
  otaStatus.textContent = otaText('Uploading firmware...');
  const xhr = new XMLHttpRequest();
  const failed = detail => {
    otaStatus.textContent = otaText('Update failed: ') + detail;
    setOtaBusy(false);
  };
  xhr.timeout = 240000;
  xhr.upload.onprogress = event => {
    if (event.lengthComputable) {
      otaProgress.style.width = Math.round(event.loaded / event.total * 100) + '%';
    }
  };
  xhr.onload = () => {
    try {
      const result = JSON.parse(xhr.responseText);
      if (xhr.status === 200 && result.ok) {
        otaProgress.style.width = '100%';
        otaRebooting();
        return;
      }
      failed(result.error || xhr.status);
    } catch (_) {
      failed(xhr.status);
    }
  };
  xhr.onerror = xhr.ontimeout = xhr.onabort = () => {
    otaStatus.textContent = otaText('Update failed: network error');
    setOtaBusy(false);
  };
  xhr.open('POST', '/ota/upload');
  xhr.setRequestHeader('Content-Type', 'application/octet-stream');
  xhr.send(file);
});
const otaRollbackBtn = document.getElementById('ota-rollback-btn');
if (otaRollbackBtn) {
  otaRollbackBtn.addEventListener('click', async () => {
    if (otaBusy) return;
    if (!confirm(otaText('Switch back to the previous firmware slot and reboot?'))) return;
    setOtaBusy(true);
    otaStatus.textContent = otaText('Switching firmware slot...');
    try {
      await fetchOta('/ota/rollback', { method: 'POST' }, 15000);
      otaRebooting();
    } catch (error) {
      otaStatus.textContent = otaText('Rollback failed: ') + error.message;
      setOtaBusy(false);
    }
  });
}
const cfgExpBtn = document.getElementById('cfg-export-btn'); const cfgImpBtn = document.getElementById('cfg-import-btn'); const cfgSt = document.getElementById('cfg-backup-status');
if (cfgExpBtn) cfgExpBtn.addEventListener('click', () => { const tr = s => window.t ? window.t(s) : s; window.location.href = '/config/export'; if (cfgSt) cfgSt.innerText = tr('Backup downloaded.'); });
if (cfgImpBtn) cfgImpBtn.addEventListener('click', () => { const tr = s => window.t ? window.t(s) : s; const inp = document.getElementById('cfg-import-file'); if (!inp || !inp.files || !inp.files[0]) { cfgSt.innerText = tr('Please select a .json file first.'); return; } cfgImpBtn.disabled = true; cfgSt.innerText = tr('Importing settings...'); inp.files[0].text().then(txt => { try { JSON.parse(txt); } catch (_) { throw new Error(tr('Invalid JSON file.')); } return fetch('/config/import', { method: 'POST', headers: {'Content-Type': 'application/json'}, body: txt }); }).then(r => r.json().catch(() => ({ ok: false, error: 'HTTP ' + r.status })).then(d => ({ ok: r.ok && d.ok, error: d.error || ('HTTP ' + r.status) }))).then(res => { if (res.ok) { formDirty = false; cfgSt.innerText = tr('Settings imported! Rebooting...'); setTimeout(() => location.reload(), 5000); } else { cfgSt.innerText = tr('Import failed: ') + res.error; cfgImpBtn.disabled = false; } }).catch(e => { cfgSt.innerText = tr('Import failed: ') + (e.message || e); cfgImpBtn.disabled = false; }); });
if (window.applyUiLanguage && window.TINYTOSH_BOOT) window.applyUiLanguage(window.TINYTOSH_BOOT.uiLang || 'en');
setInterval(() => updateData(false), 15000); updateData(true);
)rawliteral";

#endif
