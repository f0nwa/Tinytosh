const STORAGE_KEY = "tinytosh_ui_lang";

const RU = {
  "Tinytosh PC": "Tinytosh PC",
  "Loading...": "Загрузка…",
  "NOT CONNECTED": "НЕ ПОДКЛЮЧЁН",
  "CONNECTED": "ПОДКЛЮЧЁН",
  "TARGET DEVICE": "ЦЕЛЕВОЕ УСТРОЙСТВО",
  "Scanning...": "Поиск…",
  "Start on Boot": "Запускать при входе в систему",
  "Connect": "Подключить",
  "Connecting...": "Подключение…",
  "Disconnect": "Отключить",
  "No Ports Found": "Порты не найдены",
  "Waiting for connection...": "Ожидание подключения…",
  "Attempting connection...": "Попытка подключения…",
  "Connection established - waiting for configuration data...": "Подключение установлено — ожидание настроек…",
  "🔍 Scanning for devices...": "🔍 Поиск устройств…",
  "⏳ Connection lost, scanning...": "⏳ Связь потеряна, поиск…",
  "⚠️ Waiting for device data...": "⚠️ Ожидание данных устройства…",
  "❌ Device already paired": "❌ Устройство уже сопряжено",
  "AQI Index": "Индекс AQI",
  "No holiday data": "Нет данных о праздниках",
  "⏸️ Disconnected": "⏸️ Отключено",
  "🔌 Connected via USB": "🔌 Подключено по USB",
  "📶 Connected via WiFi": "📶 Подключено по Wi-Fi",
  "USB Device Logs": "Логи USB-устройства",
  "START": "СТАРТ",
  "PAUSE": "ПАУЗА",
  "STOP": "СТОП",
  "CLEAR": "ОЧИСТИТЬ",
  "Now Playing": "Сейчас играет",
  "STOPPED": "ОСТАНОВЛЕНО",
  "PLAYING": "ИГРАЕТ",
  "PAUSED": "ПАУЗА",
  "No Media": "Нет медиа",
  "Local PC Telemetry": "Телеметрия этого ПК",
  "Disk": "Диск",
  "Net": "Сеть",
  "Device configuration will be displayed after connection is established.": "Настройки устройства появятся после подключения.",
  "Hardware Setup": "Настройка железа",
  "I2C SDA Pin:": "Пин I2C SDA:",
  "I2C SCL Pin:": "Пин I2C SCL:",
  "Button Type:": "Тип кнопки:",
  "Touch Button": "Сенсорная кнопка",
  "Switch Button": "Физическая кнопка",
  "Button GPIO Pin:": "GPIO-пин кнопки:",
  "Reboot Tinytosh to apply any hardware pin changes.": "Перезагрузите Tinytosh, чтобы применить изменения пинов.",
  "Global Settings": "Общие настройки",
  "Language:": "Язык:",
  "Interface Language:": "Язык интерфейса:",
  "OLED Display Language:": "Язык экрана OLED:",
  "Interface language changes the Web Panel and TinytoshPC; OLED language changes text on the screen.": "Язык интерфейса меняет веб-панель и TinytoshPC, а язык OLED — надписи на экране.",
  "Color Theme:": "Цветовая тема:",
  "Customize the 4 base colors to recolor the entire app interface.": "Настройте 4 базовых цвета для перекраски всего интерфейса.",
  "App Background:": "Фон приложения:",
  "Surface / Panels:": "Поверхность / панели:",
  "Primary Accent (Highlights):": "Основной акцент:",
  "Main Text:": "Основной текст:",
  "Data Sync Interval (Mins):": "Интервал синхронизации (мин):",
  "Cycle Screens Automatically": "Автопереключение экранов",
  "If disabled, screens will only change when you press the button.": "Если выключено, экраны переключаются только кнопкой.",
  "Screen Cycle Interval (Secs):": "Интервал смены экрана (сек):",
  "Active Animations:": "Активные анимации:",
  "If 'None' is unchecked, select which animations to cycle through.": "Если «Нет» снято, выберите анимации для переходов.",
  "🚫 None": "🚫 Нет",
  "↔️ Slide Horizontal": "↔️ Сдвиг по горизонтали",
  "↕️ Slide Vertical": "↕️ Сдвиг по вертикали",
  "👾 Dissolve (Noise)": "👾 Растворение (шум)",
  "🎭 Curtain Open": "🎭 Шторка",
  "🎹 Venetian Blinds": "🎹 Жалюзи",
  "Time Format:": "Формат времени:",
  "24-Hour": "24-часовой",
  "12-Hour": "12-часовой",
  "Format affects both the OLED display and the Web Panel.": "Формат применяется и на OLED-экране, и в веб-панели.",
  "Detect Location Automatically (IP)": "Определять локацию по IP",
  "Uses your IP address to determine city, coordinates, and timezone.": "Определяет город, координаты и часовой пояс по IP-адресу.",
  "Manual Location Entry": "Ручной ввод локации",
  "City Name:": "Город:",
  "Latitude:": "Широта:",
  "Longitude:": "Долгота:",
  "Country:": "Страна:",
  "Timezone:": "Часовой пояс:",
  "Enable Night Mode": "Включить ночной режим",
  "Set a quiet schedule to pause animations, dim the screen, or save API calls.": "Задайте тихое расписание для затемнения экрана и экономии запросов.",
  "Night Schedule": "Ночное расписание",
  "Start Time:": "Начало:",
  "End Time:": "Окончание:",
  "Screen Action:": "Действие с экраном:",
  "No Visual Change": "Без изменений",
  "Dim Display": "Затемнить экран",
  "Turn Display Off": "Выключить экран",
  "Dim then Turn Off": "Затемнить, затем выключить",
  "Dim Start Time:": "Начало затемнения:",
  "Screen Display Order": "Порядок экранов",
  "Drag and drop to rearrange. Disabled screens are locked at the bottom.": "Перетащите для сортировки. Выключенные экраны закреплены внизу.",
  "Use the UP/DOWN arrows to rearrange. Disabled screens are locked at the bottom.": "Используйте стрелки ▲/▼ для сортировки. Выключенные экраны закреплены внизу.",
  "Time & Date": "Время и дата",
  "Calendar": "Календарь",
  "Weather": "Погода",
  "Air Quality": "Качество воздуха",
  "Daylight Info": "Световой день",
  "Moon Info": "Фаза Луны",
  "ISS Tracker": "Трекер МКС",
  "Flight Radar": "Радар полётов",
  "Population Info": "Население",
  "Stock Tracking": "Акции",
  "Crypto Tracking": "Криптовалюты",
  "Currency Exchange": "Курсы валют",
  "PC Monitor": "Монитор ПК",
  "PC Media": "Медиа ПК",
  "Printer Info": "3D-принтер",
  "Pixel Macintosh": "Пиксельный Macintosh",
  "Pop-up reactions (Wi-Fi & printer)": "Внеочередные реакции (Wi-Fi и принтер)",
  "Show brief 4-second reactions over other screens when Wi-Fi or Bambu printer status changes.": "Показывать короткую 4-секундную реакцию поверх других экранов при смене статуса Wi-Fi или принтера Bambu.",
  "Time Screen": "Экран времени",
  "Current Time": "Текущее время",
  "Current Date": "Текущая дата",
  "Timezone": "Часовой пояс",
  "Display Date Below Time": "Показывать дату под часами",
  "Calendar Screen": "Экран календаря",
  "Holidays Loaded": "Загружено праздников",
  "Start Week On:": "Начало недели:",
  "Monday": "Понедельник",
  "Sunday": "Воскресенье",
  "Show National Holidays": "Показывать праздники",
  "Minimalistic Mode (Hide grid)": "Минимализм (скрыть сетку)",
  "Weather Screen": "Экран погоды",
  "Temperature": "Температура",
  "Temperature Unit:": "Единицы температуры:",
  "Round Temperature Values": "Округлять температуру",
  "Layout:": "Макет:",
  "With Header (Location & Time)": "С шапкой (город и время)",
  "No Header (more data)": "Без шапки (больше данных)",
  "Feels Like": "Ощущается",
  "Humidity": "Влажность",
  "Wind": "Ветер",
  "Wind Speed": "Скорость ветра",
  "Precipitation": "Осадки",
  "Precipitation Chance": "Вероятность осадков",
  "Pressure": "Давление",
  "Visibility": "Видимость",
  "Extra Values (up to 6):": "Дополнительные параметры (до 6):",
  "Extra Values (up to 3):": "Дополнительные параметры (до 3):",
  "Nitrogen Dioxide": "Диоксид азота (NO2)",
  "Carbon Monoxide": "Угарный газ (CO)",
  "Carbon Dioxide": "Углекислый газ (CO2)",
  "Sulphur Dioxide": "Диоксид серы (SO2)",
  "Sun data by": "Данные о Солнце и Луне:",
  "☁️ Weather data will be available after sync": "☁️ Данные о погоде появятся после синхронизации",
  "🍃 Air quality data will be available after sync": "🍃 Данные о качестве воздуха появятся после синхронизации",
  "☀️ Daylight data will be available after sync": "☀️ Данные о световом дне появятся после синхронизации",
  "Moon data will be available after sync": "🌙 Данные о Луне появятся после синхронизации",
  "🌑 Moon data will be available after sync": "🌑 Данные о Луне появятся после синхронизации",
  "🛰️ ISS data will be available after sync": "🛰️ Данные МКС появятся после синхронизации",
  "🛩️ Flight data will be available after sync": "🛩️ Данные о полётах появятся после синхронизации",
  "🌍 Population data will be available after sync": "🌍 Данные о населении появятся после синхронизации",
  "📈 Stock data will be available after sync": "📈 Данные об акциях появятся после синхронизации",
  "💰 Crypto data will be available after sync": "💰 Данные о криптовалютах появятся после синхронизации",
  "💱 Currency data will be available after sync": "💱 Курсы валют появятся после синхронизации",
  "🖥️ PC data will be available after sync": "🖥️ Данные ПК появятся после синхронизации",
  "🎵 Media data will be available after sync and/or when media is played": "🎵 Данные о медиа появятся после синхронизации и запуска воспроизведения",
  "🖨️ Printer data will be available after connection is established": "🖨️ Данные принтера появятся после подключения",
  "e.g. 192.168.0.100": "напр. 192.168.0.100",
  "e.g. 00M...": "напр. 00M…",
  "e.g. 1234abcd": "напр. 1234abcd",
  "Custom Data Sync": "Свой интервал обновления",
  "Custom Data Sync Interval (Mins):": "Свой интервал обновления (мин):",
  "Air Quality Screen": "Экран качества воздуха",
  "AQI Standard:": "Стандарт AQI:",
  "European Standard": "Европейский стандарт",
  "US Standard": "Стандарт США",
  "EU: 0-100+ scale | US: 0-500 scale": "EU: шкала 0–100+ | US: шкала 0–500",
  "Ozone": "Озон",
  "Dust": "Пыль",
  "UV Index": "УФ-индекс",
  "Methane": "Метан",
  "Daylight Screen": "Экран светового дня",
  "Sunrise": "Восход",
  "Sunset": "Закат",
  "Solar Noon": "Полдень",
  "Day Length": "Длина дня",
  "Minimalistic Mode (Hide timeline)": "Минимализм (скрыть шкалу)",
  "Moon Screen": "Экран Луны",
  "Phase": "Фаза",
  "Illumination": "Освещённость",
  "Moonrise": "Восход Луны",
  "Moonset": "Заход Луны",
  "Minimalistic Mode (Moon phase only)": "Минимализм (только фаза)",
  "Minimalistic Mode (Hide stats & timeline)": "Минимализм (скрыть статистику и шкалу)",
  "ISS Tracker Screen": "Экран трекера МКС",
  "Currently Over": "Сейчас над",
  "Altitude": "Высота",
  "Speed": "Скорость",
  "Distance From You": "Расстояние от вас",
  "Display Mode:": "Режим отображения:",
  "Map (world map with orbit)": "Карта мира с орбитой",
  "Text (minimalistic)": "Текст (минимализм)",
  "Display Units:": "Единицы измерения:",
  "Kilometers (km, km/h)": "Километры (км, км/ч)",
  "Miles (mi, mph)": "Мили (ми, ми/ч)",
  "The position keeps moving along the predicted orbit between syncs.": "Положение продолжает двигаться по орбите между синхронизациями.",
  "Flight Radar Screen": "Экран радара полётов",
  "Aircraft Nearby": "Самолётов рядом",
  "Closest Aircraft": "Ближайший борт",
  "Radar Mode:": "Режим радара:",
  "Radar (multiple aircraft)": "Радар (несколько бортов)",
  "Aviation (kt / ft)": "Авиационные (уз / фт)",
  "Metric (km/h / m)": "Метрические (км/ч / м)",
  "Search Radius (nm):": "Радиус поиска (мор. мили):",
  "Primary Info (shown right under the radar icon):": "Основная строка (под иконкой):",
  "Secondary Info (shown below the primary line):": "Дополнительная строка:",
  "Hide empty screen": "Скрывать пустой экран",
  "Screen is excluded from rotation when no aircraft are found nearby.": "Экран пропускается, если рядом нет самолётов.",
  "Callsign": "Позывной",
  "Velocity": "Скорость",
  "Distance": "Дистанция",
  "Route": "Маршрут",
  "Track": "Трек",
  "Track (°)": "Курс (°)",
  "Type": "Тип",
  "None": "Нет",
  "Population Screen": "Экран населения",
  "World Growth": "Рост в мире",
  "Track World Population": "Население мира",
  "Track Country Population": "Население страны",
  "Stock Tracking Screen": "Экран акций",
  "PRICES": "ЦЕНЫ",
  "24H CHANGE": "ЗА 24 Ч",
  "Display Full Company Name": "Показывать полное название компании",
  "Track Stock:": "Акция:",
  "+ Add Stock / ETF": "+ Добавить акцию / ETF",
  "Crypto Tracking Screen": "Экран криптовалют",
  "Display Full Coin Name": "Показывать полное название монеты",
  "Track Crypto:": "Криптовалюта:",
  "+ Add Cryptocurrency": "+ Добавить криптовалюту",
  "Currency Exchange Screen": "Экран курсов валют",
  "BASE": "БАЗА",
  "EXCHANGE RATE": "КУРС",
  "Display Full Currency Name": "Показывать полное название валюты",
  "Base:": "База:",
  "Target:": "Цель:",
  "Mult:": "Множ.:",
  "+ Add Currency Pair": "+ Добавить валютную пару",
  "PC Monitoring Screen": "Экран монитора ПК",
  "CPU Usage": "Загрузка CPU",
  "RAM Usage": "Использование RAM",
  "Disk Usage": "Использование диска",
  "Download": "Загрузка сети",
  "Screen is excluded from rotation when there is no data.": "Экран пропускается, когда нет данных.",
  "PC Media Screen": "Экран медиа ПК",
  "Status": "Статус",
  "Author": "Исполнитель",
  "Album": "Альбом",
  "Bambu 3D Printer Screen": "Экран 3D-принтера Bambu",
  "Progress": "Прогресс",
  "Temperatures": "Температуры",
  "Fans": "Вентиляторы",
  "Printer IP Address:": "IP-адрес принтера:",
  "Printer Serial Number:": "Серийный номер принтера:",
  "Printer Access Code:": "Код доступа принтера:",
  "Screen is excluded from rotation when printer is offline.": "Экран пропускается, когда принтер офлайн.",
  "💾 Save & Apply All Settings": "💾 Сохранить и применить настройки",
  "⏳ Saving...": "⏳ Сохранение…",
  "✅ Saved Successfully!": "✅ Сохранено!",
  "❌ Failed to Save": "❌ Ошибка сохранения",
  "Backup & Restore Settings": "Резервная копия настроек",
  "Save all Tinytosh settings to a JSON file on your computer or restore them after a clean USB flash.": "Сохраните все настройки Tinytosh в JSON-файл на компьютер или восстановите их после чистой прошивки по USB.",
  "⬇️ Export Settings (JSON)": "⬇️ Экспортировать настройки (JSON)",
  "Restore from Backup (.json file):": "Восстановить из резервной копии (файл .json):",
  "⬆️ Import Settings & Reboot": "⬆️ Импортировать настройки и перезагрузить",
  "Exporting settings...": "Экспорт настроек…",
  "Backup downloaded.": "Резервная копия скачана.",
  "Export failed: ": "Ошибка экспорта: ",
  "Please select a .json file first.": "Сначала выберите файл .json.",
  "Importing settings...": "Импорт настроек…",
  "Invalid JSON file.": "Некорректный файл JSON.",
  "Settings imported! Rebooting...": "Настройки импортированы! Перезагрузка…",
  "Settings imported via USB!": "Настройки импортированы по USB!",
  "Import failed: ": "Ошибка импорта: ",
  "Firmware Update (OTA)": "Обновление прошивки (OTA)",
  "Current Version:": "Текущая версия:",
  "🔍 Check GitHub Updates": "🔍 Проверить обновления на GitHub",
  "⬇️ Install Update via Wi-Fi": "⬇️ Обновить по Wi-Fi",
  "Manual Update (.bin file):": "Ручное обновление (файл .bin):",
  "Upload app-en.bin or app-ru.bin (not Tinytosh.bin / Tinytosh-ru.bin for USB) to update over Wi-Fi.": "Загрузите app-ru.bin или app-en.bin (не Tinytosh-ru.bin / Tinytosh.bin для USB) для обновления по Wi-Fi.",
  "⬆️ Upload & Flash Firmware": "⬆️ Загрузить и прошить",
  "Checking for updates...": "Проверка обновлений…",
  "Check failed: ": "Ошибка проверки: ",
  "New version available: ": "Доступна новая версия: ",
  "Up to date: ": "Установлена актуальная версия: ",
  "latest": "последняя",
  "Downloading & flashing via Wi-Fi... Do not unplug!": "Скачивание и прошивка по Wi-Fi… Не отключайте питание!",
  "Update complete! Rebooting...": "Обновление завершено! Перезагрузка…",
  "Update failed: ": "Ошибка обновления: ",
  "Please select a .bin file first.": "Сначала выберите файл .bin.",
  "The firmware file does not fit in the OTA partition.": "Файл прошивки не помещается в раздел OTA.",
  "Uploading firmware...": "Загрузка прошивки…",
  "Update failed: network error": "Ошибка обновления: сбой сети",
  "Device Wi-Fi IP is unavailable (connect Tinytosh to Wi-Fi for OTA)": "IP-адрес устройства по Wi-Fi недоступен (подключите Tinytosh к Wi-Fi для OTA)",
  "No Data": "Нет данных",
  "Index": "индекс",
  "Good": "Хорошо",
  "Fair": "Норма",
  "Moderate": "Умеренно",
  "Poor": "Плохо",
  "Very Poor": "Очень плохо",
  "Extreme": "Опасно",
  "Sensitive": "Умеренно",
  "Unhealthy": "Вредно",
  "V. Unhealthy": "Очень вредно",
  "Hazardous": "Опасно",
  "New Moon": "Новолуние",
  "Waxing Crescent": "Растущий серп",
  "First Quarter": "Первая четверть",
  "Waxing Gibbous": "Растущая Луна",
  "Full Moon": "Полнолуние",
  "Waning Gibbous": "Убывающая Луна",
  "Last Quarter": "Последняя четверть",
  "Third Quarter": "Последняя четверть",
  "Waning Crescent": "Старый серп",
  "World Population": "Население мира",
  "Population": "Население",
  "Growth": "Рост",
  "Playing": "Играет",
  "Paused": "Пауза",
  "Stopped": "Остановлено",
  "Unknown": "Неизвестно",
  "Layer:": "Слой:",
  "Nozzle:": "Сопло:",
  "Bed:": "Стол:",
  "Part:": "Обдув:",
  "Aux:": "Доп.:",
  "IDLE": "ОЖИДАНИЕ",
  "RUNNING": "ПЕЧАТЬ",
  "PRINTING": "ПЕЧАТЬ",
  "FINISH": "ГОТОВО",
  "FINISHED": "ГОТОВО",
  "FAILED": "ОШИБКА",
  "OFFLINE": "ОФЛАЙН",
  " km/h": " км/ч",
  " hPa": " гПа",
  " km": " км",
  "KB/s": "КБ/с",
  "MB/s": "МБ/с",
  "m": "м",
  "TINYTOSH IP:": "IP TINYTOSH:"
};

let currentLang = "en";

export function getSavedUiLanguage() {
  try {
    return localStorage.getItem(STORAGE_KEY) === "ru" ? "ru" : "en";
  } catch (_) {
    return "en";
  }
}

export function getCurrentUiLanguage() {
  return currentLang;
}

const MONTHS_RU = { Jan: "янв", Feb: "фев", Mar: "мар", Apr: "апр", May: "май", Jun: "июн", Jul: "июл", Aug: "авг", Sep: "сен", Oct: "окт", Nov: "ноя", Dec: "дек" };

export function t(enText) {
  if (currentLang !== "ru" || typeof enText !== "string") return enText;
  if (RU[enText]) return RU[enText];
  if (enText.startsWith("Last Update: ")) {
    const rest = enText.slice(13).replace(/\b(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)\b/g, (m) => MONTHS_RU[m] || m);
    return "Обновлено: " + rest;
  }
  if (enText.startsWith("🔒 Paired to ")) return "🔒 Подключён к " + enText.slice(13);
  if (enText.startsWith("🔒 PAIRED TO ")) {
    const name = enText.slice(13);
    return "🔒 ПОДКЛЮЧЁН К " + (name === "USB DEVICE" ? "USB-УСТРОЙСТВУ" : name);
  }
  if (enText.startsWith("TINYTOSH IP: ")) return "IP TINYTOSH: " + enText.slice(13);
  if (enText.startsWith("Serial: ")) return "USB: " + enText.slice(8);
  if (enText.startsWith("WiFi: ")) return "Wi-Fi: " + enText.slice(6);
  if (enText.startsWith("⚪ Connecting to USB (")) return "⚪ Подключение по USB (" + enText.slice(22);
  if (enText.startsWith("⚪ Connecting to Wi-Fi (")) return "⚪ Подключение по Wi-Fi (" + enText.slice(24);
  if (enText.startsWith("⚪ Connecting to ")) return "⚪ Подключение к " + t(enText.slice(17));
  if (enText.startsWith("⏳ Reconnecting (")) return "⏳ Переподключение (" + enText.slice(16);
  if (/^\d+h \d+m$/.test(enText)) return enText.replace("h", "ч").replace("m", "м");
  if (enText.endsWith(" km/h")) return enText.slice(0, -5) + " км/ч";
  if (enText.endsWith(" km")) return enText.slice(0, -3) + " км";
  if (enText.endsWith(" mph")) return enText.slice(0, -4) + " ми/ч";
  if (enText.endsWith(" mi")) return enText.slice(0, -3) + " ми";
  return enText;
}

function translateNodeText(el, lang) {
  const walker = document.createTreeWalker(el, NodeFilter.SHOW_TEXT, null);
  let node;
  while ((node = walker.nextNode())) {
    const raw = node.nodeValue;
    const trimmed = raw.trim();
    if (!trimmed) continue;
    if (!node._enRaw) {
      if (RU[trimmed]) node._enRaw = raw;
      else continue;
    }
    if (lang === "ru") {
      const origTrimmed = node._enRaw.trim();
      const lead = node._enRaw.match(/^\s*/)[0];
      const trail = node._enRaw.match(/\s*$/)[0];
      node.nodeValue = lead + (RU[origTrimmed] || origTrimmed) + trail;
    } else {
      node.nodeValue = node._enRaw;
    }
  }
}

export function translateElement(root) {
  if (!root) return;
  const selectors = "h3, legend, label, p, button, option, .tile-label, .status-badge, .no-data-tile, .sortable-item";
  root.querySelectorAll(selectors).forEach((el) => translateNodeText(el, currentLang));
  root.querySelectorAll("input[placeholder]").forEach((inp) => {
    if (!inp.dataset.enPh) inp.dataset.enPh = inp.placeholder;
    inp.placeholder = currentLang === "ru" ? (RU[inp.dataset.enPh] || inp.dataset.enPh) : inp.dataset.enPh;
  });
}

export function applyUiLanguage(lang, options = {}) {
  const normalized = lang === "ru" ? "ru" : "en";
  currentLang = normalized;
  document.documentElement.lang = normalized;
  try {
    localStorage.setItem(STORAGE_KEY, normalized);
  } catch (_) {}

  const selectors = "h3, legend, label, p, button, option, .tile-label, .status-badge, .no-data-tile, .sortable-item";
  document.querySelectorAll(selectors).forEach((el) => translateNodeText(el, normalized));
  document.querySelectorAll("input[placeholder]").forEach((inp) => {
    if (!inp.dataset.enPh) inp.dataset.enPh = inp.placeholder;
    inp.placeholder = normalized === "ru" ? (RU[inp.dataset.enPh] || inp.dataset.enPh) : inp.dataset.enPh;
  });

  const sel = document.getElementById("ui_lang");
  if (sel && sel.value !== normalized) sel.value = normalized;

  document.querySelectorAll(".lang-btn").forEach((btn) => {
    btn.classList.toggle("active", btn.dataset.lang === normalized);
  });

  if (options.syncTray !== false && window.__TAURI__?.core?.invoke) {
    window.__TAURI__.core.invoke("set_tray_language", { lang: normalized }).catch(() => {});
  }
}
