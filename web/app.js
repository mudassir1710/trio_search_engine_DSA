"use strict";

// ======================================================
// 1. CONFIGURATION
// ======================================================

const CONFIG = {

    // The C++ server serves both the GUI and API.

    API_URL: window.location.origin,

    PAGE_SIZE: 8,

    TIMEOUT: 10000
};


// ======================================================
// 2. HTML ELEMENTS
// ======================================================

const searchForm =
    document.getElementById("search-form");

const searchInput =
    document.getElementById("search-input");

const resultCount =
    document.getElementById("result-count");

const queryHeading =
    document.getElementById("query-heading");

const resultsList =
    document.getElementById("results-list");

const pagination =
    document.getElementById("pagination");

const searchMessage =
    document.getElementById("search-message");

const backButton =
    document.getElementById("back-button");

const topics =
    document.getElementById("topics");

const brand =
    document.querySelector(".brand");

const collectionInfo =
    document.getElementById("collection-info");

const connectionStatus =
    document.getElementById("connection-status");


// ======================================================
// 3. APPLICATION STATE
// ======================================================

let activeRequest = null;

let requestNumber = 0;

let currentQuery = "";

let currentPage = 1;


// ======================================================
// 4. CLEAN TEXT FROM THE DATASET
// ======================================================

function cleanText(value) {

    // Remove extra spaces and line breaks from arXiv records.

    return String(value ?? "")
        .replace(/\s+/g, " ")
        .trim();
}


// ======================================================
// 5. CHECK SERVER AND COLLECTION SIZE
// ======================================================

async function loadCollectionInfo() {

    const controller = new AbortController();

    const timeout = setTimeout(function () {

        controller.abort();

    }, CONFIG.TIMEOUT);

    try {

        const response = await fetch(
            `${CONFIG.API_URL}/health`,
            {
                signal: controller.signal,
                cache: "no-store"
            }
        );

        if (!response.ok) {
            throw new Error("Health check failed.");
        }

        const data = await response.json();

        if (
            !data.ok ||
            !Number.isInteger(data.papers)
        ) {
            throw new Error("Invalid collection information.");
        }

        collectionInfo.textContent =
            `arXiv collection · ${data.papers.toLocaleString()} papers`;

        connectionStatus.classList.remove("offline");

        connectionStatus.textContent =
            data.mode === "hybrid"
                ? "Hybrid search"
                : "Keyword search";

    } catch (error) {

        connectionStatus.textContent =
            "Server unavailable";

        connectionStatus.classList.add("offline");

    } finally {

        clearTimeout(timeout);
    }
}


// ======================================================
// 6. DISPLAY STATUS MESSAGES
// ======================================================

function showMessage(message, type = "") {

    searchMessage.textContent = message;

    searchMessage.className = type;

    searchMessage.hidden = false;
}

function hideMessage() {

    searchMessage.textContent = "";

    searchMessage.className = "";

    searchMessage.hidden = true;
}


// ======================================================
// 7. SAFELY HIGHLIGHT SEARCH TERMS
// ======================================================

function highlightTitle(element, title, query) {

    const terms = query.match(/[\p{L}\p{N}]+/gu) || [];

    if (terms.length === 0) {

        element.textContent = title;

        return;
    }

    const uniqueTerms = [...new Set(terms)];

    // Only letters and numbers enter the regular expression.
    // Longer terms are matched first.

    uniqueTerms.sort(function (a, b) {
        return b.length - a.length;
    });

    const expression = new RegExp(
        `(${uniqueTerms.join("|")})`,
        "giu"
    );

    const parts = title.split(expression);

    parts.forEach(function (part, index) {

        if (index % 2 === 1) {

            const mark = document.createElement("mark");

            mark.textContent = part;

            element.appendChild(mark);

        } else {

            element.appendChild(
                document.createTextNode(part)
            );
        }
    });
}


// ======================================================
// 8. VALIDATE THE SERVER RESPONSE
// ======================================================

function normalizeResponse(data) {

    if (
        !data ||
        !Array.isArray(data.results) ||
        !Number.isInteger(data.total) ||
        data.total < 0 ||
        !Number.isInteger(data.page) ||
        data.page < 1 ||
        !Number.isFinite(data.took_ms) ||
        data.took_ms < 0
    ) {
        throw new Error("Invalid search response.");
    }

    const results = data.results.map(function (paper) {

        if (
            !paper ||
            !paper.id ||
            typeof paper.title !== "string" ||
            typeof paper.url !== "string"
        ) {
            throw new Error("Invalid paper information.");
        }

        const url = new URL(paper.url);

        if (
            url.protocol !== "https:" &&
            url.protocol !== "http:"
        ) {
            throw new Error("Invalid paper URL.");
        }

        return {

            id: String(paper.id),

            document_id: Number.isInteger(paper.document_id)
                ? paper.document_id
                : null,

            title: cleanText(paper.title),

            authors: cleanText(paper.authors),

            abstract: cleanText(paper.abstract),

            year: paper.year,

            url: url.href
        };
    });

    return {
        total: data.total,
        page: data.page,
        took_ms: data.took_ms,
        results: results
    };
}


// ======================================================
// 9. CREATE ONE RESEARCH PAPER RESULT
// ======================================================

function createPaper(paper, query, index) {

    const article = document.createElement("article");

    article.className = "paper";

    article.style.animationDelay = `${index * 30}ms`;


    // Paper title and external link.

    const heading = document.createElement("h3");

    heading.className = "paper-title";

    const link = document.createElement("a");

    link.href = paper.url;

    link.target = "_blank";

    link.rel = "noopener noreferrer";

    highlightTitle(link, paper.title, query);

    const arrow = document.createElement("span");

    arrow.className = "external-arrow";

    arrow.textContent = "↗";

    arrow.setAttribute("aria-hidden", "true");

    link.appendChild(arrow);

    heading.appendChild(link);

    article.appendChild(heading);


    // Authors.

    const authors = document.createElement("p");

    authors.className = "paper-authors";

    authors.textContent =
        formatAuthors(paper.authors) || "Unknown authors";

    article.appendChild(authors);


    // Publication information.

    const metadata = document.createElement("div");

    metadata.className = "paper-meta";

    const information = [];

    if (paper.year) {
        information.push(String(paper.year));
    }

    information.push(`arXiv ${paper.id}`);

    metadata.textContent = information.join("  ·  ");

    article.appendChild(metadata);


    // Native HTML expandable abstract.

    const details = document.createElement("details");

    details.className = "paper-abstract";

    const summary = document.createElement("summary");

    summary.textContent = "Abstract";

    const abstract = document.createElement("p");

    abstract.textContent =
        paper.abstract || "Abstract unavailable.";

    details.appendChild(summary);

    details.appendChild(abstract);

    article.appendChild(details);

    if (
        Number.isInteger(paper.document_id) &&
        typeof createSimilarPapers === "function"
    ) {
        article.appendChild(
            createSimilarPapers(paper.document_id)
        );
    }

    return article;
}


// ======================================================
// 10. PAGINATION
// ======================================================

function createPageButton(
    label,
    page,
    disabled = false,
    active = false
) {

    const button = document.createElement("button");

    button.type = "button";

    button.className = "page-button";

    button.textContent = label;

    button.disabled = disabled || active;

    if (active) {

        button.classList.add("active");

        button.setAttribute("aria-current", "page");
    }

    button.addEventListener("click", function () {

        navigateTo(currentQuery, page);
    });

    return button;
}


function renderPagination(total, page) {

    pagination.replaceChildren();

    const totalPages = Math.ceil(
        total / CONFIG.PAGE_SIZE
    );

    if (totalPages <= 1) {
        return;
    }

    pagination.appendChild(
        createPageButton(
            "Previous",
            page - 1,
            page === 1
        )
    );

    // Show at most five page numbers at a time.

    let start = Math.max(1, page - 2);

    let end = Math.min(totalPages, start + 4);

    start = Math.max(1, end - 4);

    for (let i = start; i <= end; i++) {

        pagination.appendChild(
            createPageButton(
                String(i),
                i,
                false,
                i === page
            )
        );
    }

    pagination.appendChild(
        createPageButton(
            "Next",
            page + 1,
            page === totalPages
        )
    );
}


// ======================================================
// 11. DISPLAY SEARCH RESULTS
// ======================================================

function renderResults(data, query) {

    resultsList.replaceChildren();

    pagination.replaceChildren();

    hideMessage();

    const count = data.total.toLocaleString();

    const milliseconds = data.took_ms.toFixed(2);

    const label =
        data.total === 1 ? "result" : "results";

    resultCount.textContent =
        `${count} ${label} in ${milliseconds} ms`;

    if (data.total === 0) {

        showMessage(
            "No papers found. Try fewer words or a different search term."
        );

        return;
    }

    const totalPages = Math.ceil(
        data.total / CONFIG.PAGE_SIZE
    );

    // Correct manually entered page numbers outside the range.

    if (data.page > totalPages) {

        navigateTo(query, totalPages, true);

        return;
    }

    const fragment = document.createDocumentFragment();

    data.results.forEach(function (paper, index) {

        fragment.appendChild(
            createPaper(paper, query, index)
        );
    });

    resultsList.appendChild(fragment);

    renderPagination(data.total, data.page);
}


// ======================================================
// 12. FETCH RESULTS FROM THE C++ SERVER
// ======================================================

async function fetchResults(query, page) {

    // Cancel an earlier search when a newer one begins.

    if (activeRequest) {
        activeRequest.abort();
    }

    const controller = new AbortController();

    activeRequest = controller;

    const thisRequest = ++requestNumber;

    let timedOut = false;

    resultsList.replaceChildren();

    pagination.replaceChildren();

    resultCount.textContent = "";

    hideMessage();

    // Avoid flashing a loading message for fast searches.

    const loadingTimer = setTimeout(function () {

        if (thisRequest === requestNumber) {

            showMessage(
                "Searching the collection…",
                "loading"
            );
        }

    }, 250);

    const timeoutTimer = setTimeout(function () {

        timedOut = true;

        controller.abort();

    }, CONFIG.TIMEOUT);

    try {

        const parameters = new URLSearchParams({

            q: query,

            page: String(page),

            size: String(CONFIG.PAGE_SIZE)
        });

        const response = await fetch(
            `${CONFIG.API_URL}/search?${parameters}`,
            {
                signal: controller.signal,
                cache: "no-store"
            }
        );

        if (!response.ok) {

            throw new Error(
                `Search failed (HTTP ${response.status}).`
            );
        }

        const data = normalizeResponse(
            await response.json()
        );

        // Ignore an old response if the user has moved on.

        if (thisRequest !== requestNumber) {
            return;
        }

        renderResults(data, query);

        if (connectionStatus.classList.contains("offline")) {
            loadCollectionInfo();
        }

    } catch (error) {

        if (thisRequest !== requestNumber) {
            return;
        }

        if (error.name === "AbortError" && !timedOut) {
            return;
        }

        if (timedOut || error instanceof TypeError) {

            connectionStatus.textContent =
                "Server unavailable";

            connectionStatus.classList.add("offline");

            showMessage(
                `Could not reach the search server. ` +
                `Check that it is running at ${CONFIG.API_URL} ` +
                `and try again.`,
                "error"
            );

        } else {

            showMessage(
                error.message || "Search failed. Please try again.",
                "error"
            );
        }

    } finally {

        clearTimeout(loadingTimer);

        clearTimeout(timeoutTimer);

        if (thisRequest === requestNumber) {

            activeRequest = null;
        }
    }
}


// ======================================================
// 13. DISPLAY HOMEPAGE OR SEARCH PAGE
// ======================================================

function displayPage(query, page, animate = true) {

    currentQuery = query;

    currentPage = page;

    searchInput.value = query;

    const hasQuery = query.length > 0;

    animateLayout(hasQuery, animate);

    if (!hasQuery) {

        requestNumber++;

        if (activeRequest) {

            activeRequest.abort();

            activeRequest = null;
        }

        resultsList.replaceChildren();

        pagination.replaceChildren();

        queryHeading.textContent = "";

        resultCount.textContent = "";

        hideMessage();

        document.title = "folio · Research Search";

        return;
    }

    queryHeading.textContent = `“${query}”`;

    document.title = `${query} · folio`;

    fetchResults(query, currentPage);
}


// ======================================================
// 14. URL AND SEARCH HISTORY
// ======================================================

function navigateTo(query, page = 1, replace = false) {

    const url = new URL(window.location.href);

    url.search = "";

    if (query) {

        url.searchParams.set("q", query);

        if (page > 1) {

            url.searchParams.set("page", String(page));
        }
    }

    if (replace) {

        history.replaceState(
            history.state,
            "",
            url
        );

    } else if (url.href !== window.location.href) {

        history.pushState(
            { folioNavigation: true },
            "",
            url
        );
    }

    displayPage(query, page);
}


function loadPageFromURL(animate = false) {

    const parameters = new URLSearchParams(
        window.location.search
    );

    const query = (parameters.get("q") || "")
        .trim()
        .slice(0, 250);

    const requestedPage = Number(
        parameters.get("page")
    );

    const page =
        Number.isInteger(requestedPage) &&
        requestedPage > 0 &&
        requestedPage <= 1000000
            ? requestedPage
            : 1;

    displayPage(query, page, animate);
}


// ======================================================
// 15. SEARCH FORM
// ======================================================

searchForm.addEventListener("submit", function (event) {

    event.preventDefault();

    const query = searchInput.value.trim();

    if (!query) {

        searchInput.value = "";

        searchInput.reportValidity();

        return;
    }

    navigateTo(query, 1);
});


// ======================================================
// 16. SUGGESTED TOPICS
// ======================================================

topics.addEventListener("click", function (event) {

    const link = event.target.closest("a");

    if (!link) {
        return;
    }

    if (
        event.ctrlKey ||
        event.metaKey ||
        event.shiftKey
    ) {
        return;
    }

    event.preventDefault();

    const url = new URL(link.href);

    const query = url.searchParams.get("q");

    if (query) {

        navigateTo(query, 1);
    }
});


// ======================================================
// 17. BACK BUTTON
// ======================================================

backButton.addEventListener("click", function () {

    if (history.state?.folioNavigation) {

        history.back();

    } else {

        navigateTo("", 1, true);
    }
});


// ======================================================
// 18. HOMEPAGE LOGO
// ======================================================

brand.addEventListener("click", function (event) {

    if (
        event.ctrlKey ||
        event.metaKey ||
        event.shiftKey
    ) {
        return;
    }

    event.preventDefault();

    navigateTo("");
});


// ======================================================
// 19. BROWSER BACK AND FORWARD
// ======================================================

window.addEventListener("popstate", function () {

    loadPageFromURL(true);
});


// ======================================================
// 20. START APPLICATION
// ======================================================

history.scrollRestoration = "manual";

loadCollectionInfo();

loadPageFromURL();