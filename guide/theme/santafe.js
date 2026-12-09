// Copyright 2026 Timothy Place

// The guide's theme menu offers its two themes, light and dark (santafe.css): mdBook's rust,
// coal and ayu, which read in the same palette as one of them, leave the menu, and navy is
// named for what it is here.
(function () {
    "use strict";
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
