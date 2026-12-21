"use strict";

const docsNav = document.getElementById("docsNav");
const docsArticle = document.getElementById("docsArticle");
const openSearch = document.getElementById("openSearch");
const dialog = document.getElementById("docsSearch");
const query = document.getElementById("searchQuery");
const results = document.getElementById("searchResults");
const status = document.getElementById("searchStatus");
const requested = new URLSearchParams(location.search).get("page");
const searchable = [];

function pageHref(page) {
  return "?" + new URLSearchParams({ page });
}

function addSection(parent, title, open) {
  const section = document.createElement("details");
  const summary = document.createElement("summary");
  summary.textContent = title;
  section.append(summary);
  section.open = open;
  parent.append(section);
  return section;
}

function addPages(parent, docs, group, current) {
  const list = document.createElement("ul");
  for (const doc of docs) {
    const item = document.createElement("li");
    const link = document.createElement("a");
    link.textContent = doc.title;
    link.href = pageHref(doc.id);
    if (doc.id === current) link.setAttribute("aria-current", "page");
    item.append(link);
    list.append(item);
    searchable.push({...doc, group, keywords: (group + " " + doc.title).toLowerCase(),
      searchText: doc.text.toLowerCase()});
  }
  parent.append(list);
}

const copyIcons = {
  copy: '<rect x="8" y="8" width="12" height="12" rx="2"/><path d="M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2"/>',
  done: '<path d="m5 12 4 4L19 6"/>',
  error: '<path d="m7 7 10 10M17 7 7 17"/>',
};

function addCopyButtons() {
  for (const code of docsArticle.querySelectorAll("pre > code")) {
    const block = document.createElement("div");
    block.className = "docs-code-block";
    const button = document.createElement("button");
    button.type = "button";
    button.className = "site-icon docs-copy-code";
    button.setAttribute("aria-label", "Copy code");
    function showIcon(name, title) {
      button.innerHTML = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' + copyIcons[name] + '</svg>';
      button.title = title;
    }
    showIcon("copy", "Copy code");
    const feedback = document.createElement("span");
    feedback.className = "docs-copy-feedback";
    feedback.setAttribute("role", "status");
    let reset;
    button.onclick = async () => {
      clearTimeout(reset);
      try {
        await navigator.clipboard.writeText(code.textContent);
        showIcon("done", "Copied");
        feedback.textContent = "Copied";
      } catch {
        showIcon("error", "Copy failed");
        feedback.textContent = "Copy failed";
      }
      reset = setTimeout(() => {
        showIcon("copy", "Copy code");
        feedback.textContent = "";
      }, 1800);
    };
    const pre = code.parentElement;
    pre.before(block);
    block.append(pre, button, feedback);
  }
}

function renderDocs(sections) {
  const all = sections.flatMap(section => section.docs || section.groups.flatMap(group => group.docs));
  const target = all.find(doc => doc.id === requested);
  let saved;
  try { saved = localStorage.getItem("dmk_lang"); } catch {}
  const lang = target?.lang || (saved === "ru" ? "ru" : "en");
  const visible = all.filter(doc => doc.lang === lang);
  const current = target || visible[0];
  const languageButton = document.getElementById("siteLanguage");
  languageButton.querySelector("span").textContent = lang.toUpperCase();
  languageButton.setAttribute("aria-label", lang === "en" ? "Switch to Russian" : "Переключить на английский");
  document.documentElement.lang = lang;
  try { localStorage.setItem("dmk_lang", lang); } catch {}
  languageButton.onclick = () => {
    const next = lang === "en" ? "ru" : "en";
    const translated = current.id.replace(/\/(en|ru)\//, "/" + next + "/")
      .replace(/README(?:_ru)?\.md$/, next === "ru" && current.id.startsWith("keyboards/") ? "README_ru.md" : "README.md");
    const destination = all.find(doc => doc.lang === next && doc.id === translated)
      || all.find(doc => doc.lang === next && doc.id.startsWith(current.id.split("/").slice(0, 2).join("/") + "/"))
      || all.find(doc => doc.lang === next);
    location.href = pageHref(destination.id);
  };
  for (const section of sections) {
    const groups = section.groups || [section];
    const filtered = groups.map(group => ({ ...group, docs: group.docs.filter(doc => doc.lang === lang) }))
      .filter(group => group.docs.length);
    if (!filtered.length) continue;
    const containsPage = group => group.docs.some(doc => doc.id === current.id);
    const parent = addSection(docsNav, section.title, filtered.some(containsPage));
    for (const group of filtered) {
      const node = section.groups ? addSection(parent, group.title, containsPage(group)) : parent;
      addPages(node, group.docs, group.title, current.id);
    }
  }
  // index.json is generated from the Markdown checked into this repository.
  docsArticle.innerHTML = current.html;
  docsArticle.lang = current.lang;
  const activePage = docsNav.querySelector('[aria-current="page"]');
  const headings = docsArticle.querySelectorAll("h2[id], h3[id], h4[id], h5[id], h6[id]");
  if (activePage && headings.length) {
    const outline = document.createElement("ul");
    outline.className = "docs-outline";
    outline.setAttribute("aria-label", lang === "ru" ? "Разделы страницы" : "On this page");
    for (const heading of headings) {
      const item = document.createElement("li");
      item.style.setProperty("--heading-depth", Number(heading.tagName[1]) - 2);
      const link = document.createElement("a");
      link.href = "#" + encodeURIComponent(heading.id);
      link.textContent = heading.textContent;
      item.append(link);
      outline.append(item);
    }
    activePage.after(outline);
  }
  addCopyButtons();
  document.title = current.title + " · DMK Docs";
  function scrollToFragment() {
    try { document.getElementById(decodeURIComponent(location.hash.slice(1)))?.scrollIntoView(); }
    catch { /* Ignore malformed URL fragments. */ }
  }
  if (location.hash) scrollToFragment();
  window.addEventListener("hashchange", scrollToFragment);
  showResults();
}

function findDocs(docs, input) {
  const words = input.trim().toLowerCase().split(/\s+/).filter(Boolean);
  return docs.map(doc => {
    const weights = words.map(word => doc.keywords.includes(word) ? 3 : Number(doc.searchText.includes(word)));
    return { doc, score: weights.every(Boolean) ? weights.reduce((a, b) => a + b, 0) : -1 };
  }).filter(match => match.score >= 0).sort((a, b) => b.score - a.score).slice(0, 12);
}

function showResults() {
  const matches = findDocs(searchable, query.value);
  results.replaceChildren();
  status.textContent = !searchable.length ? "Loading documentation…" :
    matches.length ? (query.value.trim() ? "" : "Browse documentation") : "No matching pages.";
  for (const {doc} of matches) {
    const item = document.createElement("li");
    const link = document.createElement("a");
    const detail = document.createElement("small");
    link.href = pageHref(doc.id);
    link.textContent = doc.title;
    detail.textContent = doc.group;
    link.append(detail);
    item.append(link);
    results.append(item);
  }
}

function showSearch() {
  if (!dialog.open) dialog.showModal();
  query.focus();
  query.select();
}

const apple = /Mac|iPhone|iPad/i.test(navigator.userAgentData?.platform || navigator.platform);
document.getElementById("searchModifier").textContent = apple ? "⌘" : "Ctrl";
openSearch.setAttribute("aria-keyshortcuts", apple ? "Meta+K" : "Control+K");
openSearch.addEventListener("click", showSearch);
query.addEventListener("input", showResults);
document.addEventListener("keydown", event => {
  if ((apple ? event.metaKey : event.ctrlKey) && event.key.toLowerCase() === "k") {
    event.preventDefault();
    showSearch();
  }
});
dialog.addEventListener("keydown", event => {
  const links = [...results.querySelectorAll("a")];
  const index = links.indexOf(document.activeElement);
  if (event.key === "ArrowDown" && links.length) {
    event.preventDefault();
    links[(index + 1) % links.length].focus();
  }
  if (event.key === "ArrowUp" && index >= 0) {
    event.preventDefault();
    (links[index - 1] || query).focus();
  }
  if (event.key === "Enter" && document.activeElement === query && links.length) {
    event.preventDefault();
    links[0].click();
  }
});

fetch("./index.json", { cache: "no-cache" }).then(response => {
  if (!response.ok) throw Error("Could not load documentation.");
  return response.json();
}).then(renderDocs).catch(() => {
  docsArticle.textContent = "Could not load documentation.";
  status.textContent = "Could not load the search index.";
});
