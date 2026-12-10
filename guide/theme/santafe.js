// Copyright 2026 Timothy Place

// The guide's theme menu offers its two themes, light and dark (santafe.css): mdBook's rust,
// coal and ayu, which read in the same palette as one of them, leave the menu, and navy is
// named for what it is here.
//
// A reader who chose rust, coal or ayu before has it stored, and mdBook focuses and marks the
// stored theme's button when the menu opens. So the stored choice is made again first, as the
// theme it reads as, through the menu's own handler: mdBook stores it, sets the page's class and
// marks its button, and the menu always has the button it looks for.
(function () {
    "use strict";
    var stored = null;
    try {
        stored = localStorage.getItem("mdbook-theme");
    } catch (e) {
        stored = null;
    }
    var replacement = null;
    if (stored === "rust") {
        replacement = "light";
    } else if (stored === "coal" || stored === "ayu") {
        replacement = "navy";
    }
    if (replacement !== null) {
        var chosen = document.getElementById(replacement);
        if (chosen) {
            chosen.click();
        }
    }
    ["rust", "coal", "ayu"].forEach(function (id) {
        var button = document.getElementById(id);
        if (button && button.parentElement) {
            button.parentElement.remove();
        }
    });
    var dark = document.getElementById("navy");
    if (dark) {
        dark.textContent = "Dark";
    }
})();

// A page places a figure as an image, and a screen reader is given its alt text alone. The
// figure's SVG also holds a description that its notebook writes from what it measured
// (notebooks/figures.py), so it is read from the file and given to the image as its accessible
// description, through a hidden element: one text, in one place, for every reader, and heard once.
// Where the book is opened from disk the browser refuses the read and the alt text stands alone.
(function () {
    "use strict";
    if (typeof fetch !== "function" || typeof DOMParser !== "function") {
        return;
    }
    var images = document.querySelectorAll("main img[src$='.svg']");
    Array.prototype.forEach.call(images, function (image, index) {
        if (image.hasAttribute("aria-describedby")) {
            return;
        }
        fetch(image.src)
            .then(function (response) {
                return response.ok ? response.text() : "";
            })
            .then(function (text) {
                var svg = new DOMParser().parseFromString(text, "image/svg+xml").documentElement;
                var description = "";
                for (var child = svg.firstElementChild; child; child = child.nextElementSibling) {
                    if (child.localName === "desc") {
                        description = child.textContent.trim();
                        break;
                    }
                }
                if (description === "") {
                    return;
                }
                var held = document.createElement("span");
                held.id = "sf-figure-description-" + index;
                held.hidden = true;
                held.textContent = description;
                image.insertAdjacentElement("afterend", held);
                image.setAttribute("aria-describedby", held.id);
            })
            .catch(function () {
                return null;
            });
    });
})();
