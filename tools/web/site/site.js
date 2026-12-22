(() => {
  const root = document.documentElement;
  const header = document.querySelector(".site-header");
  const nav = header.querySelector(".site-switcher, .local-site-switcher");
  const updateHeaderOffset = () => {
    root.style.setProperty("--site-header-offset", header.offsetHeight + "px");
  };
  updateHeaderOffset();
  new ResizeObserver(updateHeaderOffset).observe(header);
  document.addEventListener("click", event => {
    if (nav?.open && !nav.contains(event.target)) nav.open = false;
  });
  nav?.addEventListener("keydown", event => {
    if (event.key === "Escape" && nav.open) {
      nav.open = false;
      nav.querySelector("summary").focus();
    }
  });

  if (header.hasAttribute("data-own-site-controls")) return;
  const toggle = document.getElementById("themeToggle");
  const languageButton = document.getElementById("siteLanguage");
  const settings = document.getElementById("siteSettings");
  const wizard = typeof setWizardTheme === "function";
  const getStored = (name) => {
    try { return localStorage.getItem(name); } catch { return null; }
  };
  function store(name, value) {
    try { localStorage.setItem(name, value); } catch {}
  }

  function local(en, ru) { return root.lang === "ru" ? ru : en; }

  function labels() {
    const light = root.dataset.theme === "light";
    const title = light ? local("Switch to dark theme", "Включить тёмную тему") :
      local("Switch to light theme", "Включить светлую тему");
    const texts = [[toggle, title], [settings, local("Settings", "Настройки")],
      [languageButton, local("Switch language", "Переключить язык")]];
    for (const [button, label] of texts) {
      button.title = label;
      button.setAttribute("aria-label", label);
    }
    languageButton.querySelector("span").textContent = root.lang === "ru" ? "RU" : "EN";
  }

  let wizardPalette = [];
  function applyTheme(theme) {
    if (wizard) {
      for (const name of wizardPalette) document.body.style.removeProperty("--" + name);
      const palette = {...theme.colors};
      const aliases = {"text-muted": "muted", "panel-header": "panel-2", "border-active": "accent",
        "accent-hover": "accent-2", "key-bg": "panel-2", "key-active": "accent",
        "key-empty": "panel", "key-empty-border": "border", "key-empty-text": "muted"};
      const computed = getComputedStyle(root);
      for (const [name, source] of Object.entries(aliases)) {
        const color = computed.getPropertyValue("--" + source).trim();
        if (color && (theme.base === "graphite" || Object.hasOwn(palette, source))) palette[name] = color;
      }
      wizardPalette = Object.keys(palette);
      for (const [name, color] of Object.entries(palette)) document.body.style.setProperty("--" + name, color);
      setWizardTheme(theme.base === "light");
    }
    labels();
  }
  DmkTheme.connect(applyTheme);
  toggle.onclick = DmkTheme.toggle;

  const docs = Boolean(document.getElementById("docsArticle"));
  if (!docs) {
    function applyLanguage() {
      if (!wizard) root.lang = getStored("dmk_lang") === "ru" ? "ru" : "en";
      for (const item of document.querySelectorAll("[data-site-ru]")) {
        item.dataset.siteEn ||= item.textContent;
        item.textContent = local(item.dataset.siteEn, item.dataset.siteRu);
      }
      labels();
    }
    languageButton.onclick = () => {
      if (wizard) toggleLanguage();
      else store("dmk_lang", root.lang === "ru" ? "en" : "ru");
      applyLanguage();
    };
    applyLanguage();
  }
  new MutationObserver(labels).observe(root, {attributes: true, attributeFilter: ["lang"]});

  DmkTheme.preferences();
})();
