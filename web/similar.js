"use strict";

// Build one expandable recommendations section per paper.
// Recommendations are requested only when the user opens it.

function createSimilarPapers(documentId) {

    const details = document.createElement("details");
    details.className = "similar-papers";

    const summary = document.createElement("summary");

    const icon = document.createElement("span");
    icon.className = "similar-icon";
    icon.textContent = "◇";
    icon.setAttribute("aria-hidden", "true");

    const label = document.createElement("span");
    label.textContent = "Similar papers";

    summary.append(icon, label);

    const content = document.createElement("div");
    content.className = "similar-content";
    content.setAttribute("aria-live", "polite");

    details.append(summary, content);

    let loaded = false;
    let loading = false;

    details.addEventListener("toggle", async function () {

        if (!details.open || loaded || loading) {
            return;
        }

        loading = true;

        content.setAttribute("aria-busy", "true");
        content.replaceChildren();

        const message = document.createElement("p");
        message.className = "similar-status";
        message.textContent = "Finding related papers…";

        content.appendChild(message);

        const controller = new AbortController();

        const timeout = setTimeout(function () {
            controller.abort();
        }, CONFIG.TIMEOUT);

        try {

            const parameters = new URLSearchParams({
                id: String(documentId)
            });

            const response = await fetch(
                `${CONFIG.API_URL}/similar?${parameters}`,
                {
                    signal: controller.signal,
                    headers: {
                        Accept: "application/json"
                    }
                }
            );

            if (!response.ok) {
                throw new Error("Recommendation request failed.");
            }

            const data = await response.json();

            if (!data.available) {

                message.textContent =
                    "Semantic recommendations are unavailable for this paper.";

                return;
            }

            if (!Array.isArray(data.results)) {
                throw new Error("Invalid recommendation response.");
            }

            if (data.results.length === 0) {

                message.textContent =
                    "No similar papers found.";

                loaded = true;
                return;
            }

            const list = document.createElement("ol");
            list.className = "similar-list";

            for (const paper of data.results) {

                if (
                    !paper ||
                    typeof paper.title !== "string" ||
                    typeof paper.url !== "string" ||
                    !Number.isFinite(paper.similarity)
                ) {
                    continue;
                }

                let url;

                try {
                    url = new URL(paper.url);
                } catch {
                    continue;
                }

                if (
                    url.protocol !== "https:" &&
                    url.protocol !== "http:"
                ) {
                    continue;
                }

                const item = document.createElement("li");
                item.className = "similar-item";

                const information = document.createElement("div");
                information.className = "similar-information";

                const title = document.createElement("a");

                title.className = "similar-title";
                title.href = url.href;
                title.target = "_blank";
                title.rel = "noopener noreferrer";

                // textContent safely renders text from the server.
                title.textContent = paper.title
                    .replace(/\s+/g, " ")
                    .trim();

                const arrow = document.createElement("span");
                arrow.className = "similar-arrow";
                arrow.textContent = " ↗";
                arrow.setAttribute("aria-hidden", "true");

                title.appendChild(arrow);

                const metadata = document.createElement("p");
                metadata.className = "similar-metadata";

                const authors = String(
                    formatAuthors(paper.authors) || "Unknown authors"
                ).replace(/\s+/g, " ").trim();

                metadata.textContent = paper.year
                    ? `${authors} · ${paper.year}`
                    : authors;

                information.append(title, metadata);

                const score = document.createElement("span");
                score.className = "similar-score";

                // Cosine similarity is a score, not a probability.
                const similarity = Math.max(
                    -1,
                    Math.min(1, paper.similarity)
                );

                score.textContent = similarity.toFixed(3);

                score.title = "Cosine similarity";

                score.setAttribute(
                    "aria-label",
                    `Cosine similarity ${similarity.toFixed(3)}`
                );

                item.append(information, score);

                list.appendChild(item);
            }

            if (list.children.length === 0) {
                throw new Error("No valid recommendations.");
            }

            const header = document.createElement("div");
            header.className = "similar-header";

            const heading = document.createElement("span");

            heading.textContent =
                `${list.children.length} related papers`;

            const scoreLabel = document.createElement("span");
            scoreLabel.textContent = "Similarity";

            header.append(heading, scoreLabel);

            content.replaceChildren(header, list);

            const footer = document.createElement("p");
            footer.className = "similar-footer";

            footer.textContent =
                "Based on cosine similarity of document embeddings.";

            content.appendChild(footer);

            // Reopening this panel reuses its existing results.
            loaded = true;

        } catch (error) {

            message.textContent =
                error.name === "AbortError"
                    ? "Recommendations timed out. Reopen to retry."
                    : "Could not load recommendations. Reopen to retry.";

            content.replaceChildren(message);

        } finally {

            clearTimeout(timeout);

            content.setAttribute("aria-busy", "false");

            loading = false;
        }
    });

    return details;
}