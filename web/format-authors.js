"use strict";

// Convert common LaTeX accent commands into Unicode.
// This affects presentation only.

function formatAuthors(value) {

    if (typeof value !== "string") {
        return "";
    }

    const accents = {
        "'": "\u0301",
        "`": "\u0300",
        "^": "\u0302",
        '"': "\u0308",
        "~": "\u0303",
        "=": "\u0304",
        ".": "\u0307",
        "v": "\u030C",
        "c": "\u0327",
        "u": "\u0306",
        "H": "\u030B",
        "r": "\u030A"
    };

    let text = value;

    // Handle common forms such as \'a and \"{o}.

    text = text.replace(
        /\\(['`^"~=.])\s*\{?([A-Za-z])\}?/g,
        function (_, accent, letter) {

            return (
                letter + accents[accent]
            ).normalize("NFC");
        }
    );

    // Handle letter-based commands such as \v{s}.

    text = text.replace(
        /\\([vcuHr])(?:\{([A-Za-z])\}|\s+([A-Za-z]))/g,
        function (_, accent, first, second) {

            return (
                (first || second) + accents[accent]
            ).normalize("NFC");
        }
    );

    const specialLetters = {
        ss: "ß",
        ae: "æ",
        AE: "Æ",
        oe: "œ",
        OE: "Œ",
        o: "ø",
        O: "Ø",
        l: "ł",
        L: "Ł",
        aa: "å",
        AA: "Å"
    };

    text = text.replace(
        /\\(ss|ae|AE|oe|OE|aa|AA|o|O|l|L)(?![A-Za-z])(?:\{\})?/g,
        function (_, command) {
            return specialLetters[command];
        }
    );

    text = text.replace(
        /\{([^{}\\])\}/g,
        "$1"
    );

    return text.replace(/\s+/g, " ").trim();
}
