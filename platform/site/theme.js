// Light, dark or system theme: the choice is kept in localStorage and shared by the docs and the playground.
// Pages set the starting theme with a one-line inline script in <head> so there is no flash.
(function () {
    var root = document.documentElement, system = matchMedia("(prefers-color-scheme: dark)");
    var saved = null;
    try { saved = localStorage.getItem("wasmicc-theme"); } catch (e) { /* storage blocked */ }
    var buttons = document.querySelectorAll("[data-theme-toggle]"), choices = document.querySelectorAll('input[name="theme"]');
    function show() {
        root.dataset.theme = saved || (system.matches ? "dark" : "light");
        buttons.forEach(function (b) { b.setAttribute("aria-label", root.dataset.theme === "dark" ? "Switch to light theme" : "Switch to dark theme"); });
        choices.forEach(function (c) { c.checked = c.value === (saved || "system"); });
    }
    function choose(theme) {
        saved = theme === "system" ? null : theme;
        try { if (saved) localStorage.setItem("wasmicc-theme", saved); else localStorage.removeItem("wasmicc-theme"); } catch (e) { /* storage blocked */ }
        show();
    }
    buttons.forEach(function (b) { b.addEventListener("click", function () { choose(root.dataset.theme === "dark" ? "light" : "dark"); }); });
    choices.forEach(function (c) { c.addEventListener("change", function () { choose(c.value); }); });
    system.addEventListener("change", show);
    show();
})();

// The docs menu on small windows: its button slides the page list in; Escape, a link, the close button or a click beside it closes it.
(function () {
    var root = document.documentElement, btn = document.getElementById("btn-menu");
    if (!btn) return;
    var side = document.querySelector(".sidebar");
    function setOpen(open) {
        if (open) root.dataset.menu = "open"; else delete root.dataset.menu;
        btn.setAttribute("aria-expanded", String(open));
        if (open) document.getElementById("btn-menu-close").focus();
        else if (side.contains(document.activeElement)) btn.focus();
    }
    btn.addEventListener("click", function () { setOpen(true); });
    document.getElementById("btn-menu-close").addEventListener("click", function () { setOpen(false); });
    document.querySelector(".backdrop").addEventListener("click", function () { setOpen(false); });
    side.addEventListener("click", function (e) { if (e.target.closest("a")) setOpen(false); });
    document.addEventListener("keydown", function (e) { if (e.key === "Escape") setOpen(false); });
})();

// "On this page": marks the section being read.
(function () {
    var links = document.querySelectorAll(".toc a");
    if (!links.length) return;
    var sections = Array.prototype.map.call(links, function (a) { return document.getElementById(a.hash.slice(1)); });
    function mark() {
        var current = 0;
        sections.forEach(function (s, i) { if (s.getBoundingClientRect().top < innerHeight / 3) current = i; });
        if (innerHeight + scrollY >= document.documentElement.scrollHeight - 2) current = links.length - 1;
        links.forEach(function (a, i) { if (i === current) a.setAttribute("aria-current", "true"); else a.removeAttribute("aria-current"); });
    }
    addEventListener("scroll", mark, { passive: true });
    mark();
})();
