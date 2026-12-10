(function () {
  const STORAGE_KEY = "tinytosh_site_lang";

  function isRuPage() {
    return /index\.ru\.html$/i.test(window.location.pathname);
  }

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

  function pageUrlFor(lang) {
    const targetFile = lang === "ru" ? "index.ru.html" : "index.html";
    const hash = window.location.hash || "";
    return targetFile + hash;
  }

  const targetLang = detectTargetLang();
  if (targetLang === "ru" && !isRuPage()) {
    window.location.replace(pageUrlFor("ru"));
    return;
  }
  if (targetLang === "en" && isRuPage()) {
    window.location.replace(pageUrlFor("en"));
    return;
  }

  document.addEventListener("DOMContentLoaded", () => {
    const currentLang = isRuPage() ? "ru" : "en";
    document.querySelectorAll(".site-lang-btn").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.lang === currentLang);
      btn.addEventListener("click", () => {
        const chosen = btn.dataset.lang === "ru" ? "ru" : "en";
        try { localStorage.setItem(STORAGE_KEY, chosen); } catch (_) {}
        if (chosen !== currentLang) {
          window.location.href = pageUrlFor(chosen);
        }
      });
    });
  });
})();
