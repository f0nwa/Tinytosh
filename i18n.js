(function () {
  const STORAGE_KEY = "tinytosh_site_lang";

  const RU_EXACT = {
    "Tinytosh Setup | Guide": "Tinytosh | Руководство и установщик",
    "Available Screens & Services": "Доступные экраны и сервисы",
    "🕹️ Not ready to build one yet?": "🕹️ Пока не готовы собирать устройство?",
    "Try Tinytosh right in your browser first — no wiring, no printing, no assembly.": "Попробуйте Tinytosh прямо в браузере — без пайки, печати и сборки.",
    "▶️ Try the Simulator": "▶️ Открыть симулятор",
    "Step 1: Hardware & Wiring": "Шаг 1. Комплектующие и подключение",
    "Components Required": "Необходимые детали",
    "Find Online": "Найти онлайн",
    "🛠️ Assembly in 5 Steps": "🛠️ Сборка за 5 шагов",
    "🖨️ 3D Printed Case": "🖨️ Корпус для 3D-печати",
    "Download STL/3MF": "Скачать STL/3MF",
    "📸 Assembly Images": "📸 Фотографии сборки",
    "1. The 3D printed case parts": "1. Детали напечатанного корпуса",
    "2. Case parts designed for snap-fit": "2. Защёлкивающееся соединение корпуса",
    "3. Option A: Wired with jumpers": "3. Вариант А: подключение перемычками",
    "4. Option B: Soldered connection with button": "4. Вариант Б: пайка с кнопкой",
    "5. Installing components (Jumpers)": "5. Установка деталей (перемычки)",
    "6. Installing components (Soldered + Button)": "6. Установка деталей (пайка + кнопка)",
    "7. Final Result": "7. Итоговый результат",
    "8. Rear view with USB-C connected": "8. Вид сзади с подключённым USB-C",
    "Step 2: Flash Firmware": "Шаг 2. Прошивка устройства",
    "Web Installer": "Веб-установщик",
    "Connect & Flash Device": "Подключить и прошить",
    "Manual Installation": "Ручная установка",
    "⚠️ Compilation Requirement": "⚠️ Требования для сборки",
    "📦 Source Code": "📦 Исходный код",
    "Get the latest code from the GitHub repository.": "Скачайте актуальный код из репозитория GitHub.",
    "Download on GitHub": "Скачать на GitHub",
    "Step 3: Initial WiFi Setup": "Шаг 3. Первичная настройка Wi-Fi",
    "Connect to Device:": "Подключитесь к устройству:",
    "Configure Credentials:": "Укажите данные Wi-Fi:",
    "Configure WiFi": "Configure WiFi",
    "Catch the IP & Name:": "Запомните IP и имя:",
    "Step 4: Web Panel Configuration": "Шаг 4. Настройка веб-панели",
    "Step 5: PC Software": "Шаг 5. Приложение для ПК",
    "Key Features": "Ключевые возможности",
    "Fetching latest version...": "Загрузка последней версии…",
    "⚠️ A Note on Security Warnings": "⚠️ О предупреждениях безопасности",
    "Windows Users:": "Пользователям Windows:",
    "macOS Users:": "Пользователям macOS:",
    "Linux Users:": "Пользователям Linux:",
    "Step 6: Enjoy & Innovate": "Шаг 6. Пользуйтесь и дорабатывайте",
    "Congratulations!": "Поздравляем!",
    "Make it Yours": "Сделайте его своим",
    "💡 Have an idea?": "💡 Есть идея?",
    "View Source on GitHub": "Исходный код на GitHub",
    "Internet Clock:": "Интернет-часы:",
    "Calendar:": "Календарь:",
    "Weather Station:": "Погодная станция:",
    "Air Quality:": "Качество воздуха:",
    "Daylight Info:": "Световой день:",
    "Moon Info:": "Фаза Луны:",
    "ISS Tracker:": "Трекер МКС:",
    "Flight Radar:": "Радар полётов:",
    "Population Info:": "Население:",
    "Stock Tracker:": "Акции:",
    "Crypto Tracker:": "Криптовалюты:",
    "Currency Tracker:": "Курсы валют:",
    "PC Hardware Monitor:": "Монитор ПК:",
    "PC Media:": "Медиа ПК:",
    "Bambu 3D Printer:": "3D-принтер Bambu:",
    "Print the Case:": "Напечатайте корпус:",
    "Prepare Hardware:": "Подготовьте компоненты:",
    "Slide in Display:": "Вставьте дисплей:",
    "Insert Electronics:": "Установите электронику:",
    "Touch Button Tip:": "Совет по сенсорной кнопке:",
    "Design Note:": "Заметка о конструкции:",
    "Connect:": "Подключите питание:",
    "Troubleshooting:": "Если плата перезагружается:",
    "Native Hardware & Media Monitoring:": "Нативный мониторинг железа и медиа:",
    "Wireless Telemetry & Auto-Connect:": "Беспроводная телеметрия и автоподключение:",
    "Smart Connection Fallback:": "Умное переключение USB ↔ Wi-Fi:",
    "Live USB Device Logs Terminal:": "Терминал логов USB в реальном времени:",
    "Hardware Pairing Lock:": "Привязка к активному ПК:",
    "Smart Auto-Hide:": "Умное автоскрытие:",
    "Unified Configuration Sync:": "Единая синхронизация настроек:",
    "Dynamic UI & Complete Control:": "Динамический интерфейс и полный контроль:",
    "Real-time Dashboard:": "Панель в реальном времени:",
    "Manual Control:": "Ручное управление:",
    "System Tray & Boot:": "Системный трей и автозапуск:",
    "Modify the Code:": "Меняйте код:",
    "Build New Modules:": "Добавляйте модули:",
    "Share Your Work:": "Делитесь сборкой:",
    "Auto-syncs time and date based on your location.": "Автоматическая синхронизация времени и даты по вашему часовому поясу.",
    "Displays the current date, monthly grid, and national holidays.": "Текущая дата, сетка месяца и государственные праздники.",
    "Live Temperature, Humidity, and Forecasts (via Open-Meteo).": "Температура, влажность и показатели погоды (через Open-Meteo).",
    "Monitor local AQI levels (US & EU Standards).": "Мониторинг локального индекса AQI (стандарты US и EU).",
    "Tracks sunrise, sunset, solar noon, and day length.": "Восход, закат, солнечный полдень и длительность дня.",
    "Tracks the current lunar phase, illumination, and moonrise/moonset times.": "Текущая фаза Луны, освещённость, время восхода и захода.",
    "Follow the International Space Station live on a world map with its orbit path, or as a minimalistic text dashboard.": "Положение МКС на карте мира с орбитой или в компактном текстовом режиме.",
    "Track nearby aircraft by callsign, altitude, speed, and route, either as a live multi-aircraft radar or a single closest-aircraft dashboard.": "Отслеживание ближайших самолётов по позывному, высоте, скорости и маршруту.",
    "A live, second-by-second population ticker for the world and your country.": "Живой счётчик населения мира и вашей страны.",
    "Track market data for up to 5 global assets and ETFs at once.": "Отслеживание до 5 мировых акций и ETF.",
    "Track up to 5 top global cryptos with price and trend indicators.": "Отслеживание до 5 криптовалют с ценой и трендом.",
    "Track exchange rates for up to 5 fiat currency pairs with custom multipliers.": "Курсы до 5 валютных пар с настраиваемыми множителями.",
    "Connects via USB or Wirelessly to your computer to show CPU Load, RAM, and Network Speeds!": "Подключается к ПК по USB или Wi-Fi и показывает нагрузку CPU, RAM и скорость сети.",
    "Displays currently playing track, artist, album, and playback status from your connected computer.": "Показывает текущий трек, исполнителя, альбом и статус воспроизведения с ПК.",
    "Local network telemetry for your Bambu Lab printer (progress, temperatures, fans, and print status).": "Локальная телеметрия 3D-принтера Bambu Lab (прогресс, температуры, вентиляторы, статус).",
    "Hack the source, tweak fonts, or adjust animation speeds.": "Меняйте исходники, шрифты и скорость анимаций.",
    "Create your screen, design new animation, or add customization.": "Создавайте свои экраны, анимации и настройки.",
    "Show off your build, remix the case, or contribute new features.": "Делитесь сборкой, дорабатывайте корпус или предлагайте новые функции."
  };

  const RU_HTML_BY_SELECTOR = {
    ".intro":
      "Встречайте <strong>Tinytosh</strong> — открытый настольный <strong>мини-дисплей</strong> в стиле ретро-Macintosh. Работает как самостоятельный умный экран или монитор ПК в реальном времени и использует <strong>бесплатные публичные API</strong> без ключей, аккаунтов и регистрации.",
    ".assembly-intro":
      "Напечатанный на 3D-принтере корпус собирается <strong>без винтов и инструментов</strong>:",
    ".linux-footer":
      "🐧 <strong>Пользователям Linux:</strong> всё просто работает из коробки.",
    ".page-footer":
      'Tinytosh — открытый DIY-проект. Все данные загружаются из бесплатных API.<br><a href="https://github.com/VladimirGitsarev/Tinytosh" class="footer-link">Исходный код на GitHub</a>'
  };

  function translateTextNodes(root, lang) {
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT, null);
    let node;
    while ((node = walker.nextNode())) {
      const raw = node.nodeValue;
      const trimmed = raw.trim();
      if (!trimmed) continue;
      if (!node._enRaw) {
        if (RU_EXACT[trimmed]) node._enRaw = raw;
        else continue;
      }
      if (lang === "ru") {
        const origTrimmed = node._enRaw.trim();
        const lead = node._enRaw.match(/^\s*/)[0];
        const trail = node._enRaw.match(/\s*$/)[0];
        node.nodeValue = lead + (RU_EXACT[origTrimmed] || origTrimmed) + trail;
      } else {
        node.nodeValue = node._enRaw;
      }
    }
  }

  function applySiteLanguage(lang) {
    const normalized = lang === "ru" ? "ru" : "en";
    document.documentElement.lang = normalized;
    document.title = normalized === "ru" ? RU_EXACT["Tinytosh Setup | Guide"] : "Tinytosh Setup | Guide";

    try {
      localStorage.setItem(STORAGE_KEY, normalized);
    } catch (_) {}

    Object.keys(RU_HTML_BY_SELECTOR).forEach((sel) => {
      const el = document.querySelector(sel);
      if (!el) return;
      if (!el.dataset.enHtml) el.dataset.enHtml = el.innerHTML;
      el.innerHTML = normalized === "ru" ? RU_HTML_BY_SELECTOR[sel] : el.dataset.enHtml;
    });

    translateTextNodes(document.body, normalized);

    document.querySelectorAll(".site-lang-btn").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.lang === normalized);
    });

    const installer = document.querySelector("esp-web-install-button");
    if (installer) {
      installer.setAttribute("manifest", normalized === "ru" ? "manifest-ru.json" : "manifest.json");
    }
  }

  function detectInitialLang() {
    const params = new URLSearchParams(window.location.search);
    const fromUrl = params.get("lang");
    if (fromUrl === "ru" || fromUrl === "en") return fromUrl;
    try {
      const saved = localStorage.getItem(STORAGE_KEY);
      if (saved === "ru" || saved === "en") return saved;
    } catch (_) {}
    return "en";
  }

  document.addEventListener("DOMContentLoaded", () => {
    document.querySelectorAll(".site-lang-btn").forEach((btn) => {
      btn.addEventListener("click", () => applySiteLanguage(btn.dataset.lang));
    });
    applySiteLanguage(detectInitialLang());
  });
})();
