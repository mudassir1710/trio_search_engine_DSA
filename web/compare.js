"use strict";

(function () {

    const API_URL = "http://127.0.0.1:8081";

    const savedDialog = document.getElementById("saved-dialog");

    const savedHeader = savedDialog.querySelector(".saved-header");

    let activeRequest = null;

    // Add the comparison button to Saved Papers.

    const toolbar = document.createElement("div");

    toolbar.className = "compare-toolbar";

    const openButton = document.createElement("button");

    openButton.type = "button";

    openButton.className = "compare-open";

    openButton.textContent = "✧ Compare papers";

    toolbar.appendChild(openButton);

    savedHeader.after(toolbar);

    // Create the comparison window.

    const dialog = document.createElement("dialog");

    dialog.id = "compare-dialog";

    dialog.setAttribute(
        "aria-labelledby",
        "compare-heading"
    );

    dialog.innerHTML = `
        <header class="compare-header">

            <div>
                <h2 id="compare-heading">Compare papers</h2>
                <p>Explore two research papers side by side.</p>
            </div>

            <button
                type="button"
                id="compare-close"
                aria-label="Close comparison">
                ×
            </button>

        </header>

        <div class="compare-body">

            <div class="compare-selectors">

                <label>
                    Paper A
                    <select id="compare-a"></select>
                </label>

                <label>
                    Paper B
                    <select id="compare-b"></select>
                </label>

            </div>

            <div id="compare-originals"></div>

            <div class="compare-action">

                <button type="button" id="compare-run">
                    ✧ Generate comparison
                </button>

            </div>

            <p class="compare-disclosure">
                Generating a comparison sends both titles and
                abstracts to Groq for AI analysis.
            </p>

            <div id="compare-status" role="status"></div>

            <div id="compare-output"></div>

        </div>
    `;

    document.body.appendChild(dialog);

    const selectA = document.getElementById("compare-a");
    const selectB = document.getElementById("compare-b");

    const runButton = document.getElementById("compare-run");

    const closeButton = document.getElementById("compare-close");

    const status = document.getElementById("compare-status");

    const output = document.getElementById("compare-output");

    const originals = document.getElementById("compare-originals");

    let papers = [];


    function setStatus(message, error = false) {

        status.textContent = message;

        status.classList.toggle("compare-error", error);
    }


    function selectedPapers() {

        return [
            papers[Number(selectA.value)],
            papers[Number(selectB.value)]
        ];
    }


    function createOriginalCard(paper, label) {

        const card = document.createElement("section");

        card.className = "compare-original";

        const tag = document.createElement("span");

        tag.className = "compare-tag";

        tag.textContent = label;

        const title = document.createElement("a");

        title.textContent = paper.title;

        title.className = "compare-paper-title";

        try {

            const url = new URL(paper.url);

            if (
                url.protocol === "https:" ||
                url.protocol === "http:"
            ) {
                title.href = url.href;
                title.target = "_blank";
                title.rel = "noopener noreferrer";
            }

        } catch {
            // Leave invalid URLs as plain text.
        }

        const authors = document.createElement("p");

        authors.textContent = [
            formatAuthors(paper.authors),
            paper.year
        ].filter(Boolean).join(" · ");

        const details = document.createElement("details");

        const summary = document.createElement("summary");

        summary.textContent = "Original abstract";

        const abstract = document.createElement("p");

        abstract.textContent =
            paper.abstract || "Abstract unavailable.";

        details.append(summary, abstract);

        card.append(tag, title, authors, details);

        return card;
    }


    function updateSelection() {

        if (activeRequest) {

            activeRequest.abort();

            activeRequest = null;
        }

        originals.replaceChildren();

        output.replaceChildren();

        setStatus("");

        runButton.disabled = true;

        runButton.textContent = "✧ Generate comparison";

        if (papers.length < 2) {

            setStatus(
                "Save at least two research papers to compare them."
            );

            return;
        }

        const [a, b] = selectedPapers();

        if (!a || !b || a.id === b.id) {

            setStatus(
                "Please select two different papers.",
                true
            );

            return;
        }

        originals.append(
            createOriginalCard(a, "PAPER A"),
            createOriginalCard(b, "PAPER B")
        );

        if (
            !a.abstract ||
            !b.abstract ||
            a.abstract.trim().length < 30 ||
            b.abstract.trim().length < 30
        ) {

            setStatus(
                "Both papers need abstracts for AI comparison.",
                true
            );

            return;
        }

        runButton.disabled = false;
    }


    function createInsight(title, text) {

        const section = document.createElement("section");

        section.className = "compare-insight";

        const heading = document.createElement("h3");

        heading.textContent = title;

        const paragraph = document.createElement("p");

        paragraph.textContent = text;

        section.append(heading, paragraph);

        return section;
    }



    function shortTitle(title) {

        const text = String(title || "")
            .replace(/\s+/g, " ")
            .trim();

        if (text.length <= 38) {
            return text;
        }

        return text.slice(0, 35).trimEnd() + "…";
    }

    function displayComparison(data) {

        const comparison = data.comparison;

        const fields = [
            ["objective", "Research objective"],
            ["methodology", "Methodology"],
            ["dataset", "Dataset"],
            ["findings", "Key findings"],
            ["limitations", "Limitations"]
        ];

        const wrapper = document.createElement("div");

        wrapper.className = "compare-table-wrapper";

        const table = document.createElement("table");

        table.className = "compare-table";

        const head = document.createElement("thead");

        const headingRow = document.createElement("tr");

        for (const label of [
            "Research aspect",
            "Paper A · " + shortTitle(selectedPapers()[0].title),
            "Paper B · " + shortTitle(selectedPapers()[1].title)
        ]) {

            const cell = document.createElement("th");

            cell.scope = "col";

            cell.textContent = label;

            headingRow.appendChild(cell);
        }

        head.appendChild(headingRow);

        const body = document.createElement("tbody");

        for (const [key, label] of fields) {

            const row = document.createElement("tr");

            const heading = document.createElement("th");

            heading.scope = "row";

            heading.textContent = label;

            const left = document.createElement("td");

            const right = document.createElement("td");

            left.textContent = comparison.paper_a[key];

            right.textContent = comparison.paper_b[key];

            row.append(heading, left, right);

            body.appendChild(row);
        }

        table.append(head, body);

        wrapper.appendChild(table);

        const disclaimer = document.createElement("p");

        disclaimer.className = "compare-disclaimer";

        disclaimer.textContent =
            "AI-generated from the supplied abstracts. " +
            "Verify important claims against the original papers.";

        output.replaceChildren(
            wrapper,

            createInsight(
                "Key similarities",
                comparison.similarities
            ),

            createInsight(
                "Key differences",
                comparison.differences
            ),

            createInsight(
                "Which paper should I read?",
                comparison.recommendation
            ),

            disclaimer
        );

        const duration = (
            data.took_ms / 1000
        ).toFixed(2);

        setStatus(
            data.cached
                ? "Comparison retrieved from cache."
                : `Comparison generated in ${duration} seconds.`
        );

        output.scrollIntoView({
            behavior: "smooth",
            block: "start"
        });
    }


    openButton.addEventListener("click", function () {

        // Reuse Folio's existing saved paper map.

        papers = Array.from(savedPapers.values()).reverse();

        selectA.replaceChildren();

        selectB.replaceChildren();

        papers.forEach(function (paper, index) {

            const label = paper.title;

            selectA.add(new Option(label, String(index)));

            selectB.add(new Option(label, String(index)));
        });

        selectA.disabled = papers.length < 2;

        selectB.disabled = papers.length < 2;

        if (papers.length >= 2) {

            selectA.value = "0";

            selectB.value = "1";
        }

        updateSelection();

        dialog.showModal();

        dialog.scrollTop = 0;
    });


    selectA.addEventListener("change", updateSelection);

    selectB.addEventListener("change", updateSelection);


    runButton.addEventListener("click", async function () {

        const [a, b] = selectedPapers();

        if (!a || !b || a.id === b.id || activeRequest) {
            return;
        }

        const controller = new AbortController();

        activeRequest = controller;

        runButton.disabled = true;

        runButton.textContent = "Comparing papers…";

        runButton.classList.add("compare-loading");

        output.replaceChildren();

        setStatus("Analysing both research abstracts…");

        const timeout = setTimeout(function () {
            controller.abort();
        }, 55000);

        try {

            const response = await fetch(
                API_URL + "/compare",
                {
                    method: "POST",

                    headers: {
                        "Content-Type": "application/json"
                    },

                    body: JSON.stringify({
                        papers: [
                            {
                                title: a.title,
                                abstract: a.abstract
                            },
                            {
                                title: b.title,
                                abstract: b.abstract
                            }
                        ]
                    }),

                    signal: controller.signal
                }
            );

            const data = await response.json();

            if (activeRequest !== controller) {
                return;
            }

            if (!response.ok || !data.ok) {

                setStatus(
                    data.error || "Comparison failed.",
                    true
                );

                return;
            }

            displayComparison(data);

        } catch (error) {

            if (activeRequest !== controller) {
                return;
            }

            setStatus(
                error.name === "AbortError"
                    ? "Comparison timed out. Please retry."
                    : "AI comparison unavailable. " +
                      "You can still read both original abstracts above.",
                true
            );

        } finally {

            clearTimeout(timeout);

            if (activeRequest === controller) {

                activeRequest = null;

                runButton.disabled = false;

                runButton.textContent = "✧ Generate comparison";

                runButton.classList.remove("compare-loading");
            }
        }
    });


    closeButton.addEventListener("click", function () {

        dialog.close();
    });


    dialog.addEventListener("close", function () {

        if (activeRequest) {

            activeRequest.abort();

            activeRequest = null;
        }

        runButton.classList.remove("compare-loading");

        output.replaceChildren();
    });


    dialog.addEventListener("click", function (event) {

        if (event.target !== dialog) {
            return;
        }

        const bounds = dialog.getBoundingClientRect();

        if (
            event.clientX < bounds.left ||
            event.clientX > bounds.right ||
            event.clientY < bounds.top ||
            event.clientY > bounds.bottom
        ) {
            dialog.close();
        }
    });


    selectA.addEventListener("change", function () {
        runButton.classList.remove("compare-loading");
    });

    selectB.addEventListener("change", function () {
        runButton.classList.remove("compare-loading");
    });

})();