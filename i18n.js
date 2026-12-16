(function () {
  const STORAGE_KEY = "tinytosh_site_lang";
  let currentLang = "en";
  let ruDictPromise = null;
  let enTitle = null;
  let ewtTranslatorInstalled = false;

  function detectTargetLang() {
    const params = new URLSearchParams(window.location.search);
    const fromUrl = params.get("lang");
    if (fromUrl === "ru" || fromUrl === "en") {
      try { localStorage.setItem(STORAGE_KEY, fromUrl); } catch (_) {}
      return fromUrl;
    }

    try {
      const saved = localStorage.getItem(STORAGE_KEY);
      if (saved === "ru" || saved === "en") return saved;
    } catch (_) {}

    const langs = navigator.languages && navigator.languages.length
      ? navigator.languages
      : [navigator.language || "en"];
    const prefersRu = langs.some((l) => typeof l === "string" && l.toLowerCase().startsWith("ru"));
    return prefersRu ? "ru" : "en";
  }

  function loadRuDict() {
    if (!ruDictPromise) {
      ruDictPromise = fetch("site-ru.json")
        .then((res) => {
          if (!res.ok) throw new Error("Failed to load site-ru.json: " + res.status);
          return res.json();
        })
        .catch((err) => {
          console.error(err);
          ruDictPromise = null;
          return null;
        });
    }
    return ruDictPromise;
  }

  function syncLangButtons(lang) {
    document.querySelectorAll(".site-lang-btn").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.lang === lang);
    });
  }

  function updateManifest(lang) {
    const btn = document.querySelector("esp-web-install-button");
    if (!btn) return;
    const manifest = lang === "ru" ? "manifest-ru.json" : "manifest.json";
    if (btn.getAttribute("manifest") !== manifest) {
      btn.setAttribute("manifest", manifest);
    }
  }

  function updateUrlParam(lang) {
    try {
      const url = new URL(window.location.href);
      url.searchParams.set("lang", lang);
      window.history.replaceState(null, "", url.pathname + url.search + url.hash);
    } catch (_) {}
  }

  async function applySiteLanguage(lang, opts = {}) {
    const normalized = lang === "ru" ? "ru" : "en";
    if (enTitle === null) enTitle = document.title;

    let dict = null;
    if (normalized === "ru") {
      dict = await loadRuDict();
      if (!dict) return;
    }

    currentLang = normalized;
    document.documentElement.lang = normalized;
    document.title = normalized === "ru" && dict.__title__ ? dict.__title__ : enTitle;

    document.querySelectorAll("[data-i18n]").forEach((el) => {
      const key = el.dataset.i18n;
      if (el.dataset.enText === undefined) el.dataset.enText = el.textContent;
      el.textContent = normalized === "ru" && dict[key] !== undefined ? dict[key] : el.dataset.enText;
    });

    document.querySelectorAll("[data-i18n-html]").forEach((el) => {
      const key = el.dataset.i18nHtml;
      if (el.dataset.enHtml === undefined) el.dataset.enHtml = el.innerHTML;
      el.innerHTML = normalized === "ru" && dict[key] !== undefined ? dict[key] : el.dataset.enHtml;
    });

    document.querySelectorAll("[data-i18n-alt]").forEach((el) => {
      const key = el.dataset.i18nAlt;
      if (el.dataset.enAlt === undefined) el.dataset.enAlt = el.getAttribute("alt") || "";
      el.setAttribute("alt", normalized === "ru" && dict[key] !== undefined ? dict[key] : el.dataset.enAlt);
    });

    document.querySelectorAll("[data-i18n-href]").forEach((el) => {
      const key = el.dataset.i18nHref;
      if (el.dataset.enHref === undefined) el.dataset.enHref = el.getAttribute("href") || "";
      el.setAttribute("href", normalized === "ru" && dict[key] !== undefined ? dict[key] : el.dataset.enHref);
    });

    updateManifest(normalized);
    syncLangButtons(normalized);

    if (normalized === "ru" && !ewtTranslatorInstalled) {
      installEspWebToolsRuTranslator();
      ewtTranslatorInstalled = true;
    }

    if (opts.updateUrl) {
      updateUrlParam(normalized);
    }

    window.dispatchEvent(new CustomEvent("tinytosh:langchange", { detail: { lang: normalized } }));
  }

  const initialLang = detectTargetLang();
  document.documentElement.lang = initialLang;
  if (initialLang === "ru") {
    loadRuDict();
  }

  document.addEventListener("DOMContentLoaded", () => {
    document.querySelectorAll(".site-lang-btn").forEach((btn) => {
      btn.addEventListener("click", () => {
        const chosen = btn.dataset.lang === "ru" ? "ru" : "en";
        try { localStorage.setItem(STORAGE_KEY, chosen); } catch (_) {}
        if (chosen !== currentLang) {
          applySiteLanguage(chosen, { updateUrl: true });
        }
      });
    });

    syncLangButtons(initialLang);
    if (initialLang === "ru") {
      applySiteLanguage("ru");
    } else {
      updateManifest("en");
    }
  });

  function installEspWebToolsRuTranslator() {
    const EWT_RU = {
      "Install": "Установить",
      "INSTALL": "УСТАНОВИТЬ",
      "Cancel": "Отмена",
      "CANCEL": "ОТМЕНА",
      "Back": "Назад",
      "BACK": "НАЗАД",
      "Next": "Далее",
      "NEXT": "ДАЛЕЕ",
      "Retry": "Повторить",
      "RETRY": "ПОВТОРИТЬ",
      "Try Again": "Попробовать снова",
      "Close": "Закрыть",
      "CLOSE": "ЗАКРЫТЬ",
      "Skip": "Пропустить",
      "SKIP": "ПРОПУСТИТЬ",
      "Continue": "Продолжить",
      "CONTINUE": "ПРОДОЛЖИТЬ",
      "Connect": "Подключить",
      "CONNECT": "ПОДКЛЮЧИТЬ",
      "Error": "Ошибка",
      "Logs & Console": "Логи и консоль",
      "Reset Device": "Перезагрузить плату",
      "Visit Device": "Открыть устройство",
      "Add to Home Assistant": "Добавить в Home Assistant",
      "Fund Development": "Поддержать разработку",
      "Change Wi-Fi": "Сменить Wi-Fi",
      "Connect to Wi-Fi": "Подключить к Wi-Fi",
      "Configure Wi-Fi": "Настройка Wi-Fi",
      "Trying to connect": "Подключение к сети…",
      "Scanning for networks": "Поиск сетей Wi-Fi…",
      "Unable to connect": "Не удалось подключиться",
      "Timeout": "Превышено время ожидания",
      "Connect your device to the network to start using it.": "Подключите устройство к сети Wi-Fi, чтобы начать работу.",
      "Network": "Сеть",
      "Network Name": "Имя сети (SSID)",
      "Password": "Пароль",
      "Join other…": "Другая сеть…",
      "Device connected to the network!": "Устройство подключено к сети!",
      "The connected device has Wi-Fi turned off, so it can't be configured right now.": "На устройстве выключен Wi-Fi, поэтому настроить его сейчас нельзя.",
      "Enable the device's Wi-Fi, then try again.": "Включите Wi-Fi на устройстве и повторите попытку.",
      "Download Logs": "Скачать логи",
      "Clear": "Очистить",
      "Erase device": "Очистить память устройства",
      "Erase User Data": "Стереть пользовательские данные",
      "Confirm Installation": "Подтверждение прошивки",
      "Connected to": "Подключено к",
      "Your device is running": "На устройстве установлена",
      "Do you want to": "Вы хотите",
      "install": "установить",
      "update to": "обновить до",
      "Do you want to erase the device before installing": "Очистить память устройства перед установкой",
      "? All data on the device will be lost.": "? Все данные на устройстве будут удалены.",
      "Do you want to reset your device and erase all user data from your device?": "Сбросить устройство и удалить все пользовательские данные?",
      "All data on the device will be erased.": "Все данные на устройстве будут стёрты.",
      "This will erase all existing data on your device.": "Все текущие данные на устройстве будут удалены.",
      "Preparing installation": "Подготовка к прошивке…",
      "Erasing": "Очистка памяти…",
      "Installing": "Прошивка устройства…",
      "Wrapping up": "Завершение прошивки…",
      "This will take": "Это займёт",
      "a minute": "минуту",
      "2 minutes": "2 минуты",
      "Keep this page visible for fastest installation.": "Не сворачивайте эту вкладку, чтобы прошивка прошла быстрее.",
      "Installation complete!": "Прошивка завершена!",
      "Installation failed": "Ошибка прошивки",
      "No port selected": "Порт не выбран",
      "No port selected.": "Порт не выбран.",
      "If you didn't select a port because you didn't see your device listed, try the following steps:": "Если вы не выбрали порт, потому что устройства нет в списке, проверьте следующее:",
      "Make sure that the device is connected to this computer (the one that runs the browser that shows this website)": "Убедитесь, что устройство подключено к этому компьютеру (на котором открыт браузер с этой страницей).",
      "Make sure that the device is plugged into this phone or tablet. Most phones need a USB OTG adapter or a USB-C cable to connect to a device.": "Убедитесь, что устройство подключено к этому телефону или планшету. Для большинства телефонов нужен переходник USB OTG или кабель USB-C.",
      "Most devices have a tiny light when it is powered on. If yours has one, make sure it is on.": "На большинстве плат при подаче питания загорается небольшой светодиод — проверьте, что он светится.",
      "Make sure that the USB cable you use can be used for data and is not a power-only cable.": "Убедитесь, что используется USB-кабель с передачей данных, а не только для зарядки.",
      "If you are using a Linux flavor, make sure that your user is part of the": "В Linux убедитесь, что ваш пользователь добавлен в группу",
      "group so it has permission to access the device.": "чтобы у него был доступ к устройству.",
      "You may need to log out & back in or reboot to activate the new group access.": "Возможно, потребуется выйти из системы и войти снова или перезагрузить компьютер.",
      "No drivers are needed on Android. If your device still isn't listed, its USB chip may not be supported on Android yet. Try again from a computer instead.": "На Android драйверы не нужны. Если устройства всё равно нет в списке, его USB-чип может не поддерживаться на Android — попробуйте с компьютера.",
      "Make sure you have the right drivers installed. Below are the drivers for common chips used in ESP devices:": "Проверьте, что установлены нужные драйверы. Ниже ссылки для популярных USB-чипов ESP:",
      "CP2102 drivers:": "Драйверы CP2102:",
      "CH342, CH343, CH9102 drivers:": "Драйверы CH342, CH343, CH9102:",
      "CH340, CH341 drivers:": "Драйверы CH340, CH341:",
      "Windows & Mac": "Windows и Mac",
      "(download via blue button with": "(скачать по синей кнопке со значком",
      "icon)": ")",
      "Failed to open serial port.": "Не удалось открыть последовательный порт.",
      "Serial port is not readable/writable. Close any other application using it and try again.": "Последовательный порт недоступен для чтения/записи. Закройте другие программы, использующие порт, и попробуйте снова.",
      "Serial port is not ready. Close any other application using it and try again.": "Последовательный порт не готов. Закройте другие программы, использующие порт, и попробуйте снова.",
      "Failed to download manifest": "Не удалось загрузить манифест прошивки.",
      "Failed to initialize. Try resetting your device or holding the BOOT button while clicking INSTALL.": "Не удалось подключиться. Перезагрузите плату или зажмите кнопку BOOT при нажатии «Установить».",
      "Make sure you close anything using your devices com port (e.g. Serial monitor)": "Закройте программы, которые используют порт платы (например, монитор порта или TinytoshPC).",
      "Your browser is not supported": "Ваш браузер не поддерживается",
      "Use Google Chrome or Microsoft Edge on desktop.": "Используйте Google Chrome, Edge или другой браузер на базе Chromium на компьютере.",
      "Powered by ESP Web Tools": "Работает на ESP Web Tools",
      "Installation": "Прошивка",
      "Logs": "Логи",
      "Console": "Консоль",
      "Connecting": "Подключение…",
      "Connected": "Подключено",
      "Disconnected": "Отключено"
    };

    function translateEwtString(raw) {
      const normalized = raw.replace(/\s+/g, " ").trim();
      if (!normalized) return null;
      if (EWT_RU[normalized]) return EWT_RU[normalized];
      if (/^Install\s+(.+)$/i.test(normalized)) {
        return normalized.replace(/^Install\s+/i, "Установить ");
      }
      if (/^Update\s+(.+)$/i.test(normalized)) {
        return normalized.replace(/^Update\s+/i, "Обновить ");
      }
      if (/^Do you want to install\s+(.+?)\??$/i.test(normalized)) {
        return normalized.replace(/^Do you want to install\s+/i, "Установить ");
      }
      if (/^Your device is now running\s+(.+)$/i.test(normalized)) {
        return normalized.replace(/^Your device is now running\s+/i, "На устройство установлена прошивка ");
      }
      if (/^Installing\s+(\d+%)$/i.test(normalized)) {
        return normalized.replace(/^Installing\s+/i, "Прошивка: ");
      }
      if (/^Erasing\s+(\d+%)$/i.test(normalized)) {
        return normalized.replace(/^Erasing\s+/i, "Очистка: ");
      }
      if (/^Preparing installation\.\.\.$/i.test(normalized)) {
        return "Подготовка к прошивке…";
      }
      if (/^Your\s+(.+?)\s+board is not supported\.$/i.test(normalized)) {
        return normalized.replace(/^Your\s+(.+?)\s+board is not supported\.$/i, "Плата $1 не поддерживается.");
      }
      if (/^Downloading firmware\s+(.+?)\s+failed:\s*(.+)$/i.test(normalized)) {
        return normalized.replace(/^Downloading firmware\s+(.+?)\s+failed:\s*(.+)$/i, "Не удалось скачать прошивку $1: $2");
      }
      if (/^Unknown error\s*\((.+)\)$/i.test(normalized)) {
        return normalized.replace(/^Unknown error\s*\((.+)\)$/i, "Неизвестная ошибка ($1)");
      }
      return null;
    }

    const observedRoots = new WeakSet();

    function processNode(root) {
      if (!root || currentLang !== "ru") return;
      if (!observedRoots.has(root)) {
        observedRoots.add(root);
        const obs = new MutationObserver(() => processNode(root));
        obs.observe(root, { childList: true, subtree: true, characterData: true });
      }

      const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT, null);
      let node;
      while ((node = walker.nextNode())) {
        const translated = translateEwtString(node.nodeValue || "");
        if (translated) {
          const lead = node.nodeValue.match(/^\s*/)[0];
          const trail = node.nodeValue.match(/\s*$/)[0];
          const nextVal = lead + translated + trail;
          if (node.nodeValue !== nextVal) node.nodeValue = nextVal;
        }
      }

      if (root.querySelectorAll) {
        root.querySelectorAll("*").forEach((el) => {
          if (el.label && typeof el.label === "string") {
            const tr = translateEwtString(el.label);
            if (tr && el.label !== tr) el.label = tr;
          }
          if (el.heading && typeof el.heading === "string") {
            const tr = translateEwtString(el.heading);
            if (tr && el.heading !== tr) el.heading = tr;
          }
          if (el.shadowRoot) processNode(el.shadowRoot);
        });
      }
    }

    const bodyObs = new MutationObserver((mutations) => {
      if (currentLang !== "ru") return;
      for (const m of mutations) {
        for (const n of m.addedNodes) {
          if (n.nodeType === 1 && n.tagName && n.tagName.toLowerCase().startsWith("ewt-")) {
            processNode(n);
            if (n.shadowRoot) processNode(n.shadowRoot);
          }
        }
      }
    });
    bodyObs.observe(document.body, { childList: true });
  }
})();
