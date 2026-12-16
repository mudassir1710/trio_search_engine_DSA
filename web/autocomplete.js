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

let suggestionRequest = null;

let suggestionVersion = 0;

// Cache previously searched prefixes.

const suggestionCache = new Map();

const MAX_CACHE_ENTRIES = 200;


// ======================================================
// 2. CLOSE SUGGESTIONS
// ======================================================

function closeSuggestions() {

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
// 3. CACHE MANAGEMENT
// ======================================================

function cacheSuggestions(query, records) {

    if (
        !suggestionCache.has(query) &&
        suggestionCache.size >= MAX_CACHE_ENTRIES
    ) {

        const oldestKey =
            suggestionCache.keys().next().value;

        suggestionCache.delete(oldestKey);
    }

    suggestionCache.set(query, records);
}


// ======================================================
// 4. CREATE A SUGGESTION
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

    icon.setAttribute("aria-hidden", "true");

    const label = document.createElement("span");

    label.className = "suggestion-text";

    const prefix = typedText.trimStart();

    // Emphasize the suggested completion.

    if (
        text.toLowerCase().startsWith(
            prefix.toLowerCase()
        )
    ) {

        label.appendChild(
            document.createTextNode(
                text.slice(0, prefix.length)
            )
        );

        const completion =
            document.createElement("span");

        completion.className =
            "suggestion-completion";

        completion.textContent =
            text.slice(prefix.length);

        label.appendChild(completion);

    } else {

        label.textContent = text;
    }

    const arrow = document.createElement("span");

    arrow.className = "suggestion-arrow";

    arrow.textContent = "↗";

    arrow.setAttribute("aria-hidden", "true");

    item.append(icon, label, arrow);

    // Preserve input focus during mouse selection.

    item.addEventListener("mousedown", function (event) {

        event.preventDefault();
    });

    item.addEventListener("click", function () {

        selectSuggestion(index);
    });

    return item;
}


// ======================================================
// 5. DISPLAY SUGGESTIONS
// ======================================================

function renderSuggestions(records, typedText) {

    suggestions = records;

    selectedSuggestion = -1;

    searchInput.removeAttribute(
        "aria-activedescendant"
    );

    if (suggestions.length === 0) {

        suggestionList.hidden = true;

        suggestionList.replaceChildren();

        searchInput.setAttribute(
            "aria-expanded",
            "false"
        );

        return;
    }

    // Build the dropdown before updating the page.

    const fragment =
        document.createDocumentFragment();

    suggestions.forEach(function (text, index) {

        fragment.appendChild(
            createSuggestion(text, index, typedText)
        );
    });

    suggestionList.replaceChildren(fragment);

    suggestionList.scrollTop = 0;

    suggestionList.hidden = false;

    searchInput.setAttribute(
        "aria-expanded",
        "true"
    );
}


// ======================================================
// 6. PERFORMANCE MEASUREMENT
// ======================================================

function recordSuggestionTime(
    startTime,
    version,
    source
) {

    // Measure up to the browser's next rendering frame.

    requestAnimationFrame(function () {

        if (version !== suggestionVersion) {

            return;
        }

        const elapsed =
            performance.now() - startTime;

        console.debug(
            `[Autocomplete] ${source}: ` +
            `${elapsed.toFixed(2)} ms`
        );
    });
}


// ======================================================
// 7. REQUEST AUTOCOMPLETE RESULTS
// ======================================================

async function fetchSuggestions(
    query,
    version,
    startTime
) {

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

            throw new Error(
                "Autocomplete request failed."
            );
        }

        const data = await response.json();

        // A newer keystroke makes this response obsolete.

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

        const cacheKey = query.toLowerCase();

        cacheSuggestions(
            cacheKey,
            validSuggestions
        );

        renderSuggestions(
            validSuggestions,
            query
        );

        recordSuggestionTime(
            startTime,
            version,
            "Server"
        );

    } catch (error) {

        if (version !== suggestionVersion) {

            return;
        }

        if (error.name !== "AbortError") {

            console.warn(
                "Autocomplete unavailable:",
                error.message
            );
        }

        closeSuggestions();

    } finally {

        clearTimeout(timeout);

        if (suggestionRequest === controller) {

            suggestionRequest = null;
        }
    }
}


// ======================================================
// 8. HANDLE TYPING
// ======================================================

function scheduleSuggestions() {

    const startTime = performance.now();

    const query = searchInput.value;

    // Invalidate the previous request immediately.

    suggestionVersion++;

    const version = suggestionVersion;

    if (suggestionRequest) {

        suggestionRequest.abort();

        suggestionRequest = null;
    }

    if (!query.trim()) {

        closeSuggestions();

        return;
    }

    selectedSuggestion = -1;

    searchInput.removeAttribute(
        "aria-activedescendant"
    );

    const cacheKey = query.toLowerCase();

    // Repeated prefixes can be displayed immediately.

    if (suggestionCache.has(cacheKey)) {

        const cached =
            suggestionCache.get(cacheKey);

        renderSuggestions(cached, query);

        recordSuggestionTime(
            startTime,
            version,
            "Cache"
        );

        return;
    }

    // Clear outdated choices before receiving new ones.

    suggestions = [];

    suggestionList.hidden = true;

    suggestionList.replaceChildren();

    searchInput.setAttribute(
        "aria-expanded",
        "false"
    );

    // Query the Trie immediately without a fixed delay.

    fetchSuggestions(
        query,
        version,
        startTime
    );
}


// ======================================================
// 9. KEYBOARD NAVIGATION
// ======================================================

function highlightSuggestion(index) {

    const items =
        suggestionList.querySelectorAll(
            ".suggestion-item"
        );

    selectedSuggestion = index;

    items.forEach(function (item, position) {

        const active = position === index;

        item.classList.toggle(
            "active",
            active
        );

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
// 10. ACCEPT A SUGGESTION
// ======================================================

function selectSuggestion(index) {

    if (index < 0 || index >= suggestions.length) {

        return;
    }

    const query = suggestions[index];

    closeSuggestions();

    searchInput.value = query;

    navigateTo(query, 1);
}


// ======================================================
// 11. INPUT EVENTS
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

        if (!suggestionList.hidden || suggestionRequest) {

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
            (selectedSuggestion + 1) %
            suggestions.length;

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
// 12. DISMISS THE DROPDOWN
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