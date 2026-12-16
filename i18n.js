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
      "Close": "Закрыть",
      "CLOSE": "ЗАКРЫТЬ",
      "Skip": "Пропустить",
      "SKIP": "ПРОПУСТИТЬ",
      "Continue": "Продолжить",
      "CONTINUE": "ПРОДОЛЖИТЬ",
      "Connect": "Подключить",
      "CONNECT": "ПОДКЛЮЧИТЬ",
      "Logs & Console": "Логи и консоль",
      "Reset Device": "Перезагрузить плату",
      "Visit Device": "Открыть устройство",
      "Change Wi-Fi": "Сменить Wi-Fi",
      "Connect to Wi-Fi": "Подключить к Wi-Fi",
      "Download Logs": "Скачать логи",
      "Clear": "Очистить",
      "Erase device": "Очистить память устройства",
      "Confirm Installation": "Подтверждение прошивки",
      "All data on the device will be erased.": "Все данные на устройстве будут стёрты.",
      "This will erase all existing data on your device.": "Все текущие данные на устройстве будут удалены.",
      "Preparing installation": "Подготовка к прошивке…",
      "Erasing": "Очистка памяти…",
      "Installing": "Прошивка устройства…",
      "Wrapping up": "Завершение прошивки…",
      "Installation complete!": "Прошивка завершена!",
      "Installation failed": "Ошибка прошивки",
      "No port selected.": "Порт не выбран.",
      "Failed to open serial port.": "Не удалось открыть последовательный порт.",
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
      const trimmed = raw.trim();
      if (!trimmed) return null;
      if (EWT_RU[trimmed]) return EWT_RU[trimmed];
      if (/^Install\s+(.+)$/i.test(trimmed)) {
        return trimmed.replace(/^Install\s+/i, "Установить ");
      }
      if (/^Do you want to install\s+(.+?)\??$/i.test(trimmed)) {
        return trimmed.replace(/^Do you want to install\s+/i, "Установить ");
      }
      if (/^Your device is now running\s+(.+)$/i.test(trimmed)) {
        return trimmed.replace(/^Your device is now running\s+/i, "На устройство установлена прошивка ");
      }
      if (/^Installing\s+(\d+%)$/i.test(trimmed)) {
        return trimmed.replace(/^Installing\s+/i, "Прошивка: ");
      }
      if (/^Erasing\s+(\d+%)$/i.test(trimmed)) {
        return trimmed.replace(/^Erasing\s+/i, "Очистка: ");
      }
      if (/^Preparing installation\.\.\.$/i.test(trimmed)) {
        return "Подготовка к прошивке…";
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
