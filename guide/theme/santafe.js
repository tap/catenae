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
