(() => {
  const toggle = document.getElementById("themeToggle");
  const nav = document.querySelector(".site-switcher");
  const root = document.documentElement;
  const header = document.querySelector(".site-header");
  const updateHeaderOffset = () => {
    root.style.setProperty("--site-header-offset", header.offsetHeight + "px");
  };
  updateHeaderOffset();
  new ResizeObserver(updateHeaderOffset).observe(header);
  const getTheme = () => {
    if (typeof selectTheme === "function") return root.dataset.theme === "light" ? "light" : "dark";
    if (typeof setWizardTheme === "function") return document.body.classList.contains("light-theme") ? "light" : "dark";
    return root.dataset.theme === "light" ? "light" : "dark";
  };

  function apply(theme) {
    const light = theme === "light";
    if (theme !== getTheme()) {
      if (typeof selectTheme === "function") selectTheme(light ? "light" : "midnight");
      else if (typeof setWizardTheme === "function") setWizardTheme(light);
    }
    if (typeof selectTheme !== "function") root.dataset.theme = theme;
    document.getElementById("themeIconSun").toggleAttribute("hidden", light);
    document.getElementById("themeIconMoon").toggleAttribute("hidden", !light);
    const label = light ? "Switch to dark theme" : "Switch to light theme";
    toggle.title = label;
    toggle.setAttribute("aria-label", label);
  }

  const system = window.matchMedia("(prefers-color-scheme: dark)");
  let override;
  try { override = localStorage.getItem("dmk-site-theme"); } catch {}
  if (!["light", "dark"].includes(override)) override = null;
  const systemTheme = () => system.matches ? "dark" : "light";
  let applied = override || systemTheme();
  apply(applied);
  function setTheme(theme, remember = false) {
    applied = theme;
    apply(theme);
    if (remember) {
      override = theme;
      try { localStorage.setItem("dmk-site-theme", theme); } catch {}
    }
  }
  toggle.addEventListener("click", () => setTheme(getTheme() === "light" ? "dark" : "light", true));
  system.addEventListener("change", () => {
    if (!override) setTheme(systemTheme());
  });
  if (typeof selectTheme === "function") {
    new MutationObserver(() => {
      if (getTheme() !== applied) setTheme(getTheme(), true);
    }).observe(root, { attributes: true, attributeFilter: ["data-theme"] });
  }

  document.addEventListener("click", event => {
    if (nav.open && !nav.contains(event.target)) nav.open = false;
  });
  nav.addEventListener("keydown", event => {
    if (event.key === "Escape" && nav.open) {
      nav.open = false;
      nav.querySelector("summary").focus();
    }
  });
})();
