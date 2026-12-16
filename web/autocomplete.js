"use strict";

// ======================================================
// 1. AUTOCOMPLETE STATE
// ======================================================

const suggestionList =
    document.getElementById("suggestions");

const searchWrapper =
    document.querySelector(".search-wrapper");

let suggestions = [];

let selectedSuggestion = -1;

let suggestionTimer = null;

let suggestionRequest = null;

let suggestionVersion = 0;


// ======================================================
// 2. CLOSE SUGGESTIONS
// ======================================================

function closeSuggestions() {

    clearTimeout(suggestionTimer);

    suggestionVersion++;

    if (suggestionRequest) {

        suggestionRequest.abort();

        suggestionRequest = null;
    }

    suggestions = [];

    selectedSuggestion = -1;

    suggestionList.replaceChildren();

    suggestionList.hidden = true;

    searchInput.setAttribute(
        "aria-expanded",
        "false"
    );

    searchInput.removeAttribute(
        "aria-activedescendant"
    );
}


// ======================================================
// 3. CREATE A SUGGESTION
// ======================================================

function createSuggestion(text, index, typedText) {

    const item = document.createElement("li");

    item.className = "suggestion-item";

    item.id = `suggestion-${index}`;

    item.setAttribute("role", "option");

    item.setAttribute("aria-selected", "false");

    // Reuse the existing search icon.

    const icon = document
        .querySelector(".search-icon")
        .cloneNode(true);

    icon.setAttribute("class", "suggestion-icon");

    item.appendChild(icon);

    const label = document.createElement("span");

    label.className = "suggestion-text";

    const prefix = typedText.toLowerCase().trimStart();

    // Emphasise the part that completes the user's query.

    if (text.toLowerCase().startsWith(prefix)) {

        label.appendChild(
            document.createTextNode(
                text.slice(0, prefix.length)
            )
        );

        const completion = document.createElement("span");

        completion.className = "suggestion-completion";

        completion.textContent =
            text.slice(prefix.length);

        label.appendChild(completion);

    } else {

        label.textContent = text;
    }

    item.appendChild(label);

    const arrow = document.createElement("span");

    arrow.className = "suggestion-arrow";

    arrow.textContent = "↗";

    arrow.setAttribute("aria-hidden", "true");

    item.appendChild(arrow);

    // Preserve input focus until the click is processed.

    item.addEventListener("mousedown", function (event) {

        event.preventDefault();
    });

    item.addEventListener("click", function () {

        selectSuggestion(index);
    });

    return item;
}


// ======================================================
// 4. DISPLAY SUGGESTIONS
// ======================================================

function renderSuggestions(records, typedText) {

    suggestionList.replaceChildren();

    suggestions = records;

    selectedSuggestion = -1;

    if (suggestions.length === 0) {

        closeSuggestions();

        return;
    }

    suggestions.forEach(function (text, index) {

        suggestionList.appendChild(
            createSuggestion(text, index, typedText)
        );
    });

    suggestionList.hidden = false;

    searchInput.setAttribute(
        "aria-expanded",
        "true"
    );
}


// ======================================================
// 5. REQUEST SUGGESTIONS FROM THE C++ TRIE
// ======================================================

async function fetchSuggestions(query, version) {

    const controller = new AbortController();

    suggestionRequest = controller;

    const timeout = setTimeout(function () {

        controller.abort();

    }, 4000);

    try {

        const parameters = new URLSearchParams({
            q: query
        });

        const response = await fetch(
            `${CONFIG.API_URL}/autocomplete?${parameters}`,
            {
                signal: controller.signal,
                cache: "no-store"
            }
        );

        if (!response.ok) {

            throw new Error("Autocomplete request failed.");
        }

        const data = await response.json();

        // Ignore results from an older typing request.

        if (
            version !== suggestionVersion ||
            searchInput.value !== query ||
            document.activeElement !== searchInput
        ) {
            return;
        }

        if (!Array.isArray(data.suggestions)) {

            closeSuggestions();

            return;
        }

        const validSuggestions = data.suggestions
            .filter(function (text) {

                return (
                    typeof text === "string" &&
                    text.length > 0 &&
                    text.length <= 250
                );
            })
            .slice(0, 5);

        renderSuggestions(validSuggestions, query);

    } catch (error) {

        if (version === suggestionVersion) {

            closeSuggestions();
        }

    } finally {

        clearTimeout(timeout);

        if (suggestionRequest === controller) {

            suggestionRequest = null;
        }
    }
}


// ======================================================
// 6. DEBOUNCE TYPING
// ======================================================

function scheduleSuggestions() {

    const query = searchInput.value;

    closeSuggestions();

    if (query.trim().length < 2) {

        return;
    }

    const version = suggestionVersion;

    // Wait until typing pauses for 150 milliseconds.

    suggestionTimer = setTimeout(function () {

        fetchSuggestions(query, version);

    }, 150);
}


// ======================================================
// 7. KEYBOARD SELECTION
// ======================================================

function highlightSuggestion(index) {

    const items = suggestionList.querySelectorAll(
        ".suggestion-item"
    );

    selectedSuggestion = index;

    items.forEach(function (item, position) {

        const active = position === index;

        item.classList.toggle("selected", active);

        item.setAttribute(
            "aria-selected",
            String(active)
        );
    });

    if (index >= 0 && items[index]) {

        searchInput.setAttribute(
            "aria-activedescendant",
            items[index].id
        );

        items[index].scrollIntoView({
            block: "nearest"
        });

    } else {

        searchInput.removeAttribute(
            "aria-activedescendant"
        );
    }
}


// ======================================================
// 8. ACCEPT A SUGGESTION
// ======================================================

function selectSuggestion(index) {

    if (index < 0 || index >= suggestions.length) {

        return;
    }

    const query = suggestions[index];

    closeSuggestions();

    searchInput.value = query;

    // Use the existing search and browser history logic.

    navigateTo(query, 1);
}


// ======================================================
// 9. INPUT EVENTS
// ======================================================

searchInput.addEventListener("input", function (event) {

    if (event.isComposing) {

        closeSuggestions();

        return;
    }

    scheduleSuggestions();
});


searchInput.addEventListener("keydown", function (event) {

    if (event.isComposing) {
        return;
    }

    if (event.key === "Escape") {

        if (!suggestionList.hidden || suggestionTimer) {

            event.preventDefault();
        }

        closeSuggestions();

        return;
    }

    if (event.key === "Tab") {

        closeSuggestions();

        return;
    }

    if (suggestions.length === 0) {

        return;
    }

    if (event.key === "ArrowDown") {

        event.preventDefault();

        const next =
            (selectedSuggestion + 1) % suggestions.length;

        highlightSuggestion(next);
    }

    if (event.key === "ArrowUp") {

        event.preventDefault();

        const previous =
            selectedSuggestion <= 0
                ? suggestions.length - 1
                : selectedSuggestion - 1;

        highlightSuggestion(previous);
    }

    if (
        event.key === "Enter" &&
        selectedSuggestion >= 0
    ) {

        event.preventDefault();

        selectSuggestion(selectedSuggestion);
    }
});


// ======================================================
// 10. DISMISS THE DROPDOWN
// ======================================================

searchForm.addEventListener(
    "submit",
    closeSuggestions,
    true
);

document.addEventListener("pointerdown", function (event) {

    if (!searchWrapper.contains(event.target)) {

        closeSuggestions();
    }
});

window.addEventListener(
    "popstate",
    closeSuggestions
);

window.addEventListener(
    "blur",
    closeSuggestions
);