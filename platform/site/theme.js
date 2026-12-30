// Light/dark theme: the choice is kept in localStorage and shared by the docs and the playground.
// Pages set the starting theme with a one-line inline script in <head> so there is no flash.
(function () {
    var root = document.documentElement;
    function label(btn) {
        btn.setAttribute("aria-label", root.dataset.theme === "dark" ? "Switch to light theme" : "Switch to dark theme");
    }
    document.querySelectorAll("[data-theme-toggle]").forEach(function (btn) {
        label(btn);
        btn.addEventListener("click", function () {
            root.dataset.theme = root.dataset.theme === "dark" ? "light" : "dark";
            try { localStorage.setItem("wasmicc-theme", root.dataset.theme); } catch (e) { /* storage blocked */ }
            document.querySelectorAll("[data-theme-toggle]").forEach(label);
            document.dispatchEvent(new CustomEvent("wasmicc-theme", { detail: root.dataset.theme }));
        });
    });
})();

// The docs' page list on small windows: the menu button slides it in; Escape, a link or a click beside it closes it.
(function () {
    var root = document.documentElement, btn = document.getElementById("btn-menu");
    if (!btn) return;
    var side = document.querySelector(".sidebar");
    function setOpen(open) {
        if (open) root.dataset.menu = "open"; else delete root.dataset.menu;
        btn.setAttribute("aria-expanded", String(open));
        if (!open && side.contains(document.activeElement)) btn.focus();
    }
    btn.addEventListener("click", function () { setOpen(root.dataset.menu !== "open"); });
    document.querySelector(".backdrop").addEventListener("click", function () { setOpen(false); });
    side.addEventListener("click", function (e) { if (e.target.closest("a")) setOpen(false); });
    document.addEventListener("keydown", function (e) { if (e.key === "Escape") setOpen(false); });
})();
