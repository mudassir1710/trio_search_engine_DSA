"use strict";

// ======================================================
// 1. SAVED PAPERS CONFIGURATION
// ======================================================

const STORAGE_KEY = "folio.savedPapers.v1";

const savedButton =
    document.getElementById("saved-button");

const savedCount =
    document.getElementById("saved-count");

const savedDialog =
    document.getElementById("saved-dialog");

const savedList =
    document.getElementById("saved-list");

const closeSavedButton =
    document.getElementById("close-saved");

const saveNotification =
    document.getElementById("save-notification");

const savedFeedback =
    document.getElementById("saved-feedback");

let notificationTimer;


// ======================================================
// 2. LOAD PREVIOUSLY SAVED PAPERS
// ======================================================

function loadSavedPapers() {

    const papers = new Map();

    try {

        const stored = localStorage.getItem(STORAGE_KEY);

        if (!stored) {
            return papers;
        }

        const records = JSON.parse(stored);

        if (!Array.isArray(records)) {
            return papers;
        }

        for (const paper of records) {

            if (
                !paper ||
                typeof paper.id !== "string" ||
                typeof paper.title !== "string" ||
                typeof paper.url !== "string"
            ) {
                continue;
            }

            try {

                const url = new URL(paper.url);

                if (
                    url.protocol !== "https:" &&
                    url.protocol !== "http:"
                ) {
                    continue;
                }

                papers.set(paper.id, paper);

            } catch {

                // Ignore individually damaged records.

                continue;
            }
        }

    } catch (error) {

        console.warn(
            "Saved papers could not be loaded.",
            error
        );
    }

    return papers;
}


// Map uses the arXiv ID as the unique key.

let savedPapers = loadSavedPapers();


// ======================================================
// 3. WRITE PAPERS TO LOCAL STORAGE
// ======================================================

function storeSavedPapers(updatedPapers) {

    try {

        const records = Array.from(
            updatedPapers.values()
        );

        localStorage.setItem(
            STORAGE_KEY,
            JSON.stringify(records)
        );

        savedFeedback.textContent = "";

        return true;

    } catch (error) {

        console.warn(
            "Could not save papers.",
            error
        );

        const message =
            "Could not update saved papers. Check browser storage.";

        if (savedDialog.open) {

            savedFeedback.textContent = message;

        } else {

            showSaveNotification(message);
        }

        return false;
    }
}


// ======================================================
// 4. HEADER COUNTER
// ======================================================

function updateSavedCount() {

    savedCount.textContent = savedPapers.size;

    savedButton.classList.toggle(
        "has-saved",
        savedPapers.size > 0
    );

    savedButton.setAttribute(
        "aria-label",
        `Saved papers: ${savedPapers.size}`
    );
}


// ======================================================
// 5. SAVE NOTIFICATION
// ======================================================

function showSaveNotification(message) {

    clearTimeout(notificationTimer);

    saveNotification.textContent = message;

    saveNotification.classList.add("visible");

    notificationTimer = setTimeout(function () {

        saveNotification.classList.remove("visible");

    }, 1800);
}


// ======================================================
// 6. UPDATE BOOKMARK APPEARANCE
// ======================================================

function updateBookmarkButton(button, paperId) {

    const isSaved = savedPapers.has(paperId);

    button.classList.toggle(
        "is-saved",
        isSaved
    );

    button.setAttribute(
        "aria-pressed",
        String(isSaved)
    );

    const label = isSaved
        ? "Remove from saved papers"
        : "Save paper";

    button.setAttribute("aria-label", label);

    button.title = label;
}


function refreshBookmarks() {

    const buttons = document.querySelectorAll(
        ".bookmark-button"
    );

    buttons.forEach(function (button) {

        updateBookmarkButton(
            button,
            button.dataset.paperId
        );
    });

    updateSavedCount();
}


// ======================================================
// 7. SAVE OR REMOVE A PAPER
// ======================================================

function toggleSavedPaper(paper) {

    // Prepare the new collection before modifying the current one.

    const updatedPapers = new Map(savedPapers);

    const alreadySaved = updatedPapers.has(paper.id);

    if (alreadySaved) {

        updatedPapers.delete(paper.id);

    } else {

        updatedPapers.set(paper.id, paper);
    }

    // Only update the interface after storage succeeds.

    if (!storeSavedPapers(updatedPapers)) {
        return;
    }

    savedPapers = updatedPapers;

    refreshBookmarks();

    if (savedDialog.open) {

        renderSavedPapers();

    } else {

        showSaveNotification(
            alreadySaved
                ? "Removed from saved papers"
                : "Paper saved"
        );
    }
}


// ======================================================
// 8. CREATE BOOKMARK ICON
// ======================================================

function createBookmarkButton(paper) {

    const button = document.createElement("button");

    button.type = "button";

    button.className = "bookmark-button";

    button.dataset.paperId = paper.id;

    const svgNamespace = "http://www.w3.org/2000/svg";

    const icon = document.createElementNS(
        svgNamespace,
        "svg"
    );

    icon.setAttribute("viewBox", "0 0 24 24");

    icon.setAttribute("stroke-width", "1.6");

    icon.setAttribute("stroke-linecap", "round");

    icon.setAttribute("stroke-linejoin", "round");

    icon.setAttribute("aria-hidden", "true");

    const path = document.createElementNS(
        svgNamespace,
        "path"
    );

    path.setAttribute(
        "d",
        "M6 3H18V21L12 17L6 21Z"
    );

    icon.appendChild(path);

    button.appendChild(icon);

    updateBookmarkButton(button, paper.id);

    button.addEventListener("click", function () {

        toggleSavedPaper(paper);
    });

    return button;
}


// ======================================================
// 9. ADD BOOKMARKS TO SEARCH RESULTS
// ======================================================

function addBookmarkToResult(article) {

    if (
        !article.classList.contains("paper") ||
        article.querySelector(".bookmark-button")
    ) {
        return;
    }

    const titleLink =
        article.querySelector(".paper-title a");

    const authorElement =
        article.querySelector(".paper-authors");

    const metaElement =
        article.querySelector(".paper-meta");

    const abstractElement =
        article.querySelector(".paper-abstract p");

    if (
        !titleLink ||
        !authorElement ||
        !metaElement ||
        !abstractElement
    ) {
        return;
    }

    // Read the arXiv ID from the existing result metadata.

    const metadata = metaElement.textContent;

    const idMatch = metadata.match(/arXiv\s+(.+)$/);

    if (!idMatch) {
        return;
    }

    const yearMatch = metadata.match(/^(\d{4})/);

    // Remove the decorative external-link arrow from the title.

    const title = titleLink.cloneNode(true);

    title.querySelector(".external-arrow")?.remove();

    const paper = {

        id: idMatch[1].trim(),

        title: title.textContent.trim(),

        authors: authorElement.textContent.trim(),

        year: yearMatch ? Number(yearMatch[1]) : null,

        abstract: abstractElement.textContent.trim(),

        url: titleLink.href
    };

    article.appendChild(
        createBookmarkButton(paper)
    );
}


// Watch for new results rendered by app.js.
// This also handles page changes and new searches.

const resultsObserver = new MutationObserver(
    function (changes) {

        for (const change of changes) {

            for (const node of change.addedNodes) {

                if (node.nodeType === Node.ELEMENT_NODE) {

                    addBookmarkToResult(node);
                }
            }
        }
    }
);

resultsObserver.observe(
    document.getElementById("results-list"),
    {
        childList: true
    }
);


// ======================================================
// 10. DISPLAY SAVED PAPERS
// ======================================================

function renderSavedPapers() {

    savedList.replaceChildren();

    if (savedPapers.size === 0) {

        const emptyState = document.createElement("div");

        emptyState.className = "saved-empty";

        const heading = document.createElement("h3");

        heading.textContent = "No saved papers yet.";

        const description = document.createElement("p");

        description.textContent =
            "Select the bookmark beside a paper to save it here.";

        emptyState.appendChild(heading);

        emptyState.appendChild(description);

        savedList.appendChild(emptyState);

        return;
    }

    // Display the most recently saved papers first.

    const records = Array.from(
        savedPapers.values()
    ).reverse();

    records.forEach(function (paper) {

        // Reuse the existing paper rendering function.

        const article = createPaper(paper, "", 0);

        article.appendChild(
            createBookmarkButton(paper)
        );

        savedList.appendChild(article);
    });
}


// ======================================================
// 11. OPEN AND CLOSE SAVED PANEL
// ======================================================

savedButton.addEventListener("click", function () {

    savedFeedback.textContent = "";

    renderSavedPapers();

    savedDialog.showModal();

    savedDialog.scrollTop = 0;
});


closeSavedButton.addEventListener("click", function () {

    savedDialog.close();
});


// Close the panel when clicking outside its boundaries.

savedDialog.addEventListener("click", function (event) {

    if (event.target !== savedDialog) {
        return;
    }

    const bounds = savedDialog.getBoundingClientRect();

    const outside =
        event.clientX < bounds.left ||
        event.clientX > bounds.right ||
        event.clientY < bounds.top ||
        event.clientY > bounds.bottom;

    if (outside) {

        savedDialog.close();
    }
});


// ======================================================
// 12. SYNCHRONISE BETWEEN BROWSER TABS
// ======================================================

window.addEventListener("storage", function (event) {

    if (
        event.key !== STORAGE_KEY &&
        event.key !== null
    ) {
        return;
    }

    savedPapers = loadSavedPapers();

    refreshBookmarks();

    if (savedDialog.open) {

        renderSavedPapers();
    }
});


// ======================================================
// 13. INITIALISE
// ======================================================

updateSavedCount();

document.querySelectorAll(
    "#results-list .paper"
).forEach(addBookmarkToResult);