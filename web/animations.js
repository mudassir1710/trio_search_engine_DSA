"use strict";

// ========================================
// 1. PAGE ELEMENTS
// ========================================

const book = document.getElementById("book");

const searchPage = document.getElementById("search-page");
const searchForm = document.getElementById("search-form");
const searchInput = document.getElementById("search-input");

const hero = document.getElementById("hero");
const topics = document.getElementById("topics");

const searchResults = document.getElementById("search-results");
const queryHeading = document.getElementById("query-heading");

const backButton = document.getElementById("back-button");
const brand = document.querySelector(".brand");

const reducedMotion = window.matchMedia(
    "(prefers-reduced-motion: reduce)"
);

let formAnimation = null;
let heroAnimation = null;
let topicsAnimation = null;


// ========================================
// 2. DRAW THE BOOK
// ========================================

function createBook() {

    const svgNamespace = "http://www.w3.org/2000/svg";

    const numberOfPages = 17;

    // -1 draws the left side and 1 draws the right side.

    for (const side of [-1, 1]) {

        for (let i = 0; i < numberOfPages; i++) {

            const page = document.createElementNS(
                svgNamespace,
                "path"
            );

            // Progress from the outer cover to the inner pages.

            const progress = i / (numberOfPages - 1);

            const controlX1 =
                130 + side * (25 - 18 * progress);

            const controlY1 =
                83 - 60 * progress;

            const controlX2 =
                130 + side * (72 - 22 * progress);

            const controlY2 =
                89 - 59 * progress;

            const edgeX =
                130 + side * (121 - 60 * progress);

            const edgeY =
                96 - 88 * progress;

            const curveX =
                130 + side * (99 - 40 * progress);

            const curveY =
                66 - 50 * progress;

            const endX =
                130 + side * (114 - 60 * progress);

            const endY =
                46 - 44 * progress;

            // All pages begin at the same central spine.
            // C and Q draw smooth curves in SVG.

            const path = `
                M 130 109
                C ${controlX1} ${controlY1}
                  ${controlX2} ${controlY2}
                  ${edgeX} ${edgeY}
                Q ${curveX} ${curveY}
                  ${endX} ${endY}
            `;

            page.setAttribute("d", path);

            page.setAttribute(
                "stroke-width",
                i % 4 === 0 ? "1.5" : "0.85"
            );

            page.setAttribute("class", "book-page");

            // The inner pages move more than the outer pages.

            const angle = side * (1 - 6 * progress);

            page.style.setProperty(
                "--page-angle",
                `${angle}deg`
            );

            // A small delay gives each page slightly different motion.

            page.style.animationDelay = `${-i * 90}ms`;

            book.appendChild(page);
        }
    }
}


// ========================================
// 3. STOP UNFINISHED TRANSITIONS
// ========================================

function cancelTransitions() {

    if (formAnimation) {
        formAnimation.cancel();
    }

    if (heroAnimation) {
        heroAnimation.cancel();
    }

    if (topicsAnimation) {
        topicsAnimation.cancel();
    }
}


// ========================================
// 4. SWITCH BETWEEN HOME AND RESULTS
// ========================================

function displayPage(query, animate = true) {

    const hasQuery = query.length > 0;

    const wasSearching =
        searchPage.classList.contains("has-query");

    const shouldAnimate =
        animate &&
        !reducedMotion.matches &&
        hasQuery !== wasSearching;

    cancelTransitions();

    window.scrollTo(0, 0);

    // Record the original position of the search bar.

    const oldPosition =
        searchForm.getBoundingClientRect().top;

    searchInput.value = query;

    // textContent safely displays special characters in queries.

    queryHeading.textContent =
        hasQuery ? `“${query}”` : "";

    searchPage.classList.toggle("has-query", hasQuery);

    searchResults.hidden = !hasQuery;

    document.title = hasQuery
        ? `${query} · folio`
        : "folio · Research Search";

    if (!shouldAnimate) {
        return;
    }

    // Measure the position after the layout changes.

    const newPosition =
        searchForm.getBoundingClientRect().top;

    const distance = oldPosition - newPosition;

    // Animate from the old position to the new one.

    formAnimation = searchForm.animate(
        [
            {
                transform: `translateY(${distance}px)`
            },
            {
                transform: "translateY(0)"
            }
        ],
        {
            duration: 550,
            easing: "cubic-bezier(0.22, 0.75, 0.25, 1)"
        }
    );

    // Restore the homepage elements when returning.

    if (!hasQuery) {

        const fadeFrames = [
            {
                opacity: 0,
                transform: "translateY(-12px)"
            },
            {
                opacity: 1,
                transform: "translateY(0)"
            }
        ];

        const fadeOptions = {
            duration: 350,
            delay: 180,
            fill: "backwards",
            easing: "ease-out"
        };

        heroAnimation = hero.animate(
            fadeFrames,
            fadeOptions
        );

        topicsAnimation = topics.animate(
            fadeFrames,
            fadeOptions
        );
    }
}


// ========================================
// 5. READ THE QUERY FROM THE URL
// ========================================

function getQueryFromURL() {

    const parameters = new URLSearchParams(
        window.location.search
    );

    const query = parameters.get("q") || "";

    return query.trim().slice(0, 250);
}


// ========================================
// 6. START A SEARCH
// ========================================

function startSearch(query) {

    const cleanQuery = query.trim().slice(0, 250);

    if (!cleanQuery) {

        searchInput.value = "";
        searchInput.reportValidity();

        return;
    }

    const url = new URL(window.location.href);

    url.searchParams.set("q", cleanQuery);

    // Avoid duplicate history entries for the same search.

    if (cleanQuery !== getQueryFromURL()) {

        history.pushState(
            { folioSearch: true },
            "",
            url
        );
    }

    displayPage(cleanQuery);
}


// ========================================
// 7. RETURN TO THE HOMEPAGE
// ========================================

function goHome() {

    const url = new URL(window.location.href);

    url.search = "";

    history.pushState(
        { folioHome: true },
        "",
        url
    );

    displayPage("");
}


// ========================================
// 8. SEARCH FORM
// ========================================

searchForm.addEventListener("submit", function (event) {

    // Prevent a full page reload.

    event.preventDefault();

    startSearch(searchInput.value);
});


// ========================================
// 9. TOPIC SHORTCUTS
// ========================================

topics.addEventListener("click", function (event) {

    const link = event.target.closest("a");

    if (!link) {
        return;
    }

    // Preserve normal browser behaviour for opening new tabs.

    if (event.ctrlKey || event.metaKey || event.shiftKey) {
        return;
    }

    event.preventDefault();

    const url = new URL(link.href);

    const query = url.searchParams.get("q");

    startSearch(query);
});


// ========================================
// 10. BACK BUTTON AND HOMEPAGE LOGO
// ========================================

backButton.addEventListener("click", function () {

    if (history.state && history.state.folioSearch) {

        history.back();

    } else {

        // A visitor may have opened a search URL directly.

        goHome();
    }
});

brand.addEventListener("click", function (event) {

    if (event.ctrlKey || event.metaKey || event.shiftKey) {
        return;
    }

    event.preventDefault();

    if (getQueryFromURL()) {
        goHome();
    } else {
        searchInput.value = "";
    }
});


// ========================================
// 11. BROWSER BACK AND FORWARD BUTTONS
// ========================================

window.addEventListener("popstate", function () {

    displayPage(getQueryFromURL());
});


// ========================================
// 12. INITIALISE THE PAGE
// ========================================

createBook();

displayPage(getQueryFromURL(), false);