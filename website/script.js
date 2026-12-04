"use strict";

const navbar = document.querySelector(".navbar");
window.addEventListener("scroll", () => navbar.classList.toggle("scrolled", window.scrollY > 50), { passive: true });
document.body.classList.add("loaded");
document.querySelectorAll(".fade-in-up").forEach(element => {
    element.style.opacity = "1";
    element.style.transform = "none";
});

const menu = document.querySelector(".nav-links");
const toggle = document.createElement("button");
toggle.className = "mobile-menu-toggle";
toggle.type = "button";
toggle.textContent = "菜单";
toggle.setAttribute("aria-label", "展开导航菜单");
toggle.setAttribute("aria-expanded", "false");
document.querySelector(".nav-content").appendChild(toggle);
toggle.addEventListener("click", () => {
    const expanded = menu.classList.toggle("active");
    toggle.setAttribute("aria-expanded", String(expanded));
});
menu.addEventListener("click", () => {
    menu.classList.remove("active");
    toggle.setAttribute("aria-expanded", "false");
});

fetch("release.json", { cache: "no-store" })
    .then(response => {
        if (!response.ok) throw new Error("Release metadata unavailable");
        return response.json();
    })
    .then(release => {
        for (const platform of ["windows", "android"]) {
            const item = release[platform];
            const url = new URL(item.url);
            if (url.protocol !== "https:" || !["www.meng-xun.top", "meng-xun.top"].includes(url.hostname)) continue;
            document.getElementById(platform + "-version").textContent = "v" + item.version;
            document.getElementById(platform + "-download").href = url.href;
            document.getElementById(platform + "-info").textContent = (item.size / 1048576).toFixed(1) + " MiB · " + item.requirements;
        }
    })
    .catch(() => {
        // The HTML already includes usable versioned download links.
    });

