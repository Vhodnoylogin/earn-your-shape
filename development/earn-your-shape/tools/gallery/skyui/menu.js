"use strict";
const frames = window.EYS_MENU;
const $ = id => document.getElementById(id);
const nav = document.querySelector("nav");
const params = new URLSearchParams(location.search);
const lang = params.get("lang") === "ru" ? "ru" : "en";
const t = (en, ru) => lang === "ru" ? ru : en;
const number = i => String(i + 1).padStart(2, "0");
const groups = {0: t("Overview", "Обзор"), 1: t("Mode", "Режим"),
                5: t("Applies to", "Персонажи"), 8: t("Selections", "Применение")};

document.documentElement.lang = lang;
nav.setAttribute("aria-label", t("Menu screenshots", "Снимки меню"));
$("home").textContent = t("← Comparisons", "← Сравнения");
$("home").href += "?" + params;
$("lang").textContent = t("Русский", "English");
$("lang").onclick = () => {
  params.set("lang", t("ru", "en"));
  location.assign("?" + params + location.hash);
};
$("original").textContent = t("Original PNG ↗", "Открыть PNG ↗");
$("prev").setAttribute("aria-label", t("Previous image", "Предыдущий кадр"));
$("next").setAttribute("aria-label", t("Next image", "Следующий кадр"));
$("note").textContent = t("Original screenshots. The highlighted option is shown before confirmation.",
                          "Снимки без обработки. В окне выбора подсвечен пункт перед подтверждением.");
$("keys").textContent = t("Use ← and → to switch images", "Переключайте кадры клавишами ← и →");

const links = frames.map((frame, i) => {
  if (groups[i]) {
    const heading = document.createElement("b");
    heading.textContent = groups[i];
    nav.append(heading);
  }
  const a = document.createElement("a"), n = document.createElement("span");
  a.href = "#" + frame.file.slice(3, -4);
  n.textContent = number(i);
  a.append(n, frame[lang][0]);
  nav.append(a);
  return a;
});
let active = 0;
function show() {
  active = Math.max(0, links.findIndex(link => link.hash === location.hash));
  const frame = frames[active], [label, title, description] = frame[lang];
  links.forEach((a, i) => a.setAttribute("aria-current", String(i === active)));
  const current = links[active];
  if (nav.scrollWidth > nav.clientWidth) {
    nav.scrollLeft += current.getBoundingClientRect().left - nav.getBoundingClientRect().left
                    - (nav.clientWidth - current.offsetWidth) / 2;
  }
  const img = document.querySelector("img");
  img.src = frame.file;
  img.alt = label + t(" in SkyUI", " в SkyUI");
  $("expand").href = $("original").href = frame.file;
  $("name").textContent = title;
  $("desc").textContent = description;
  $("count").textContent = number(active);
}
function jump(by) {
  location.hash = links[(active + frames.length + by) % frames.length].hash;
}
$("prev").onclick = () => jump(-1);
$("next").onclick = () => jump(1);
addEventListener("hashchange", show);
addEventListener("keydown", e => {
  if (e.altKey || e.ctrlKey || e.metaKey || !["ArrowLeft", "ArrowRight"].includes(e.key)) return;
  e.preventDefault();
  jump(e.key === "ArrowLeft" ? -1 : 1);
});
show();
