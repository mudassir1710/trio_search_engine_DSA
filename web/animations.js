"use strict";

// ======================================================
// ANIMATED BOOK
// ======================================================

function createBook() {

    const book = document.getElementById("book");

    const svgNamespace = "http://www.w3.org/2000/svg";

    const numberOfPages = 17;

    for (const side of [-1, 1]) {

        for (let i = 0; i < numberOfPages; i++) {

            const page = document.createElementNS(
                svgNamespace,
                "path"
            );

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

            const angle = side * (1 - 6 * progress);

            page.style.setProperty(
                "--page-angle",
                `${angle}deg`
            );

            page.style.animationDelay =
                `${-i * 90}ms`;

            book.appendChild(page);
        }
    }
}


// ======================================================
// SEARCH BAR TRANSITION
// ======================================================

let formAnimation = null;
let heroAnimation = null;
let topicsAnimation = null;

function animateLayout(hasQuery, animate = true) {

    const page = document.getElementById("search-page");

    const form = document.getElementById("search-form");

    const hero = document.getElementById("hero");

    const topics = document.getElementById("topics");

    const results = document.getElementById("search-results");

    const wasSearching =
        page.classList.contains("has-query");

    const reducedMotion =
        window.matchMedia(
            "(prefers-reduced-motion: reduce)"
        ).matches;

    if (formAnimation) {
        formAnimation.cancel();
    }

    if (heroAnimation) {
        heroAnimation.cancel();
    }

    if (topicsAnimation) {
        topicsAnimation.cancel();
    }

    window.scrollTo(0, 0);

    const oldPosition =
        form.getBoundingClientRect().top;

    page.classList.toggle("has-query", hasQuery);

    results.hidden = !hasQuery;

    if (
        !animate ||
        reducedMotion ||
        wasSearching === hasQuery
    ) {
        return;
    }

    const newPosition =
        form.getBoundingClientRect().top;

    const distance = oldPosition - newPosition;

    formAnimation = form.animate(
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

    if (!hasQuery) {

        const frames = [
            {
                opacity: 0,
                transform: "translateY(-12px)"
            },
            {
                opacity: 1,
                transform: "translateY(0)"
            }
        ];

        const options = {
            duration: 350,
            delay: 180,
            fill: "backwards",
            easing: "ease-out"
        };

        heroAnimation = hero.animate(frames, options);

        topicsAnimation = topics.animate(frames, options);
    }
}

createBook();   