"use strict";

(function () {

    // ==================================================
    // ELEMENTS
    // ==================================================

    const dialog = document.getElementById("paper-dialog");

    const openButton =
        document.getElementById("open-add-paper");

    const closeButton =
        document.getElementById("close-paper-dialog");

    const adminForm =
        document.getElementById("admin-form");

    const passwordInput =
        document.getElementById("admin-password");

    const verifyButton =
        document.getElementById("verify-admin");

    const paperForm =
        document.getElementById("paper-form");

    const methodButtons =
        dialog.querySelectorAll("[data-method]");

    const uploadSection =
        document.getElementById("paper-upload");

    const fileInput =
        document.getElementById("paper-file");

    const uploadHelp =
        document.getElementById("upload-help");

    const titleInput =
        document.getElementById("paper-title");

    const authorsInput =
        document.getElementById("paper-authors");

    const abstractInput =
        document.getElementById("paper-abstract");

    const urlInput =
        document.getElementById("paper-url");

    const submitButton =
        document.getElementById("submit-paper");

    const feedback =
        document.getElementById("paper-feedback");

    const viewButton =
        document.getElementById("view-added-paper");


    // ==================================================
    // STATE
    // ==================================================

    // Retain the password only while the dialog is open.

    let adminPassword = "";

    let currentMethod = "manual";

    let addedTitle = "";

    let busy = false;

    let fileVersion = 0;

    let imported = false;


    // ==================================================
    // FEEDBACK
    // ==================================================

    function showFeedback(message, type = "info") {

        feedback.textContent = message;

        feedback.className = type;

        feedback.hidden = false;
    }


    function clearFeedback() {

        feedback.textContent = "";

        feedback.className = "";

        feedback.hidden = true;
    }


    function setBusy(value) {

        busy = value;

        verifyButton.disabled = value;

        submitButton.disabled = value;

        closeButton.disabled = value;

        fileInput.disabled = value;

        passwordInput.disabled = value;

        titleInput.disabled = value;

        authorsInput.disabled = value;

        abstractInput.disabled = value;

        urlInput.disabled = value;

        methodButtons.forEach(function (button) {

            button.disabled = value;
        });

        dialog.setAttribute(
            "aria-busy",
            String(value)
        );
    }


    // ==================================================
    // INPUT METHODS
    // ==================================================

    function selectMethod(method) {

        currentMethod = method;

        fileVersion++;

        imported = false;

        fileInput.value = "";

        clearFeedback();

        methodButtons.forEach(function (button) {

            button.setAttribute(
                "aria-pressed",
                String(button.dataset.method === method)
            );
        });

        uploadSection.hidden = method === "manual";

        if (method === "json") {

            fileInput.accept = ".json,application/json";

            uploadHelp.textContent =
                "Upload one JSON paper containing title, " +
                "authors, abstract and URL or arXiv ID.";

        } else if (method === "txt") {

            fileInput.accept = ".txt,text/plain";

            uploadHelp.textContent =
                "Use the first line as the title, the second " +
                "as authors, the third as the URL and the " +
                "remaining lines as the abstract. You can " +
                "also import plain text and edit the fields.";
        }
    }


    methodButtons.forEach(function (button) {

        button.addEventListener("click", function () {

            if (!busy) {

                selectMethod(button.dataset.method);
            }
        });
    });


    // ==================================================
    // MODAL CONTROLS
    // ==================================================

    function resetDialog() {

        fileVersion++;

        adminPassword = "";

        addedTitle = "";

        adminForm.reset();

        paperForm.reset();

        adminForm.hidden = false;

        paperForm.hidden = true;

        viewButton.hidden = true;

        verifyButton.textContent = "Continue";

        submitButton.textContent = "Add to collection";

        setBusy(false);

        selectMethod("manual");

        clearFeedback();
    }


    openButton.addEventListener("click", function () {

        resetDialog();

        dialog.showModal();

        passwordInput.focus();
    });


    closeButton.addEventListener("click", function () {

        if (!busy) {

            dialog.close();
        }
    });


    dialog.addEventListener("cancel", function (event) {

        if (busy) {

            event.preventDefault();
        }
    });


    dialog.addEventListener("close", resetDialog);


    // ==================================================
    // API REQUESTS
    // ==================================================

    async function submitRequest(path, password, body) {

        const controller = new AbortController();

        const timer = setTimeout(function () {

            controller.abort();

        }, 15000);

        try {

            const options = {

                method: "POST",

                headers: {
                    "X-Admin-Password": password,
                    "Content-Type": "application/json"
                },

                signal: controller.signal,

                redirect: "error"
            };

            if (body !== undefined) {

                options.body = JSON.stringify(body);
            }

            const response = await fetch(
                CONFIG.API_URL + path,
                options
            );

            const data = await response.json();

            if (!response.ok || !data.ok) {

                const error = new Error(
                    data.error || "Request failed."
                );

                error.status = response.status;

                throw error;
            }

            return data;

        } catch (error) {

            if (error.name === "AbortError") {

                throw new Error(
                    "The request timed out. Check whether " +
                    "the paper was added before retrying."
                );
            }

            if (error instanceof TypeError) {

                throw new Error(
                    "Could not reach the server at " +
                    CONFIG.API_URL + "."
                );
            }

            throw error;

        } finally {

            clearTimeout(timer);
        }
    }


    // ==================================================
    // ADMIN VERIFICATION
    // ==================================================

    adminForm.addEventListener("submit", async function (event) {

        event.preventDefault();

        if (busy) {

            return;
        }

        const password = passwordInput.value;

        if (!password) {

            showFeedback(
                "Enter the administrator password.",
                "error"
            );

            return;
        }

        clearFeedback();

        setBusy(true);

        verifyButton.textContent = "Verifying…";

        try {

            await submitRequest(
                "/admin/verify",
                password
            );

            adminPassword = password;

            passwordInput.value = "";

            adminForm.hidden = true;

            paperForm.hidden = false;

        } catch (error) {

            passwordInput.value = "";

            showFeedback(error.message, "error");

        } finally {

            setBusy(false);

            verifyButton.textContent = "Continue";

            if (adminForm.hidden) {

                titleInput.focus();

            } else {

                passwordInput.focus();
            }
        }
    });


    // ==================================================
    // JSON IMPORT
    // ==================================================

    function parseJsonPaper(text) {

        let documentData;

        try {

            documentData = JSON.parse(text);

        } catch {

            throw new Error(
                "The selected file contains invalid JSON."
            );
        }

        // Accept either one object or a one-item array.

        if (Array.isArray(documentData)) {

            if (documentData.length !== 1) {

                throw new Error(
                    "Please upload one paper at a time."
                );
            }

            documentData = documentData[0];
        }

        if (
            !documentData ||
            typeof documentData !== "object" ||
            Array.isArray(documentData)
        ) {

            throw new Error(
                "Expected a JSON paper object."
            );
        }

        let authors = documentData.authors;

        if (Array.isArray(authors)) {

            authors = authors
                .filter(function (author) {

                    return typeof author === "string";
                })
                .join(", ");
        }

        let url = documentData.url || "";

        // Original arXiv records commonly provide an ID.

        const id = String(documentData.id || "").trim();

        const arxivPattern =
            /^(?:\d{4}\.\d{4,5}|[a-z.-]+\/\d{7})(?:v\d+)?$/i;

        if (!url && arxivPattern.test(id)) {

            url = "https://arxiv.org/abs/" + id;
        }

        return {

            title:
                typeof documentData.title === "string"
                    ? documentData.title.trim()
                    : "",

            authors:
                typeof authors === "string"
                    ? authors.trim()
                    : "",

            abstract:
                typeof documentData.abstract === "string"
                    ? documentData.abstract.trim()
                    : "",

            url:
                typeof url === "string"
                    ? url.trim()
                    : ""
        };
    }


    // ==================================================
    // PLAIN TEXT IMPORT
    // ==================================================

    function parseTextPaper(text, filename) {

        const lines = text.trim().split(/\r?\n/);

        if (!text.trim()) {

            throw new Error("The text file is empty.");
        }

        // Structured text format:
        // Line 1 = title
        // Line 2 = authors
        // Line 3 = URL
        // Remaining lines = abstract

        if (
            lines.length >= 4 &&
            /^https?:\/\//i.test(lines[2].trim())
        ) {

            return {

                title: lines[0].trim(),

                authors: lines[1].trim(),

                url: lines[2].trim(),

                abstract: lines.slice(3).join("\n").trim()
            };
        }

        // Ordinary text files are imported as abstracts.
        // The administrator can supply missing metadata.

        return {

            title: filename.replace(/\.txt$/i, ""),

            authors: "",

            url: "",

            abstract: text.trim()
        };
    }


    // ==================================================
    // FILE READING
    // ==================================================

    fileInput.addEventListener("change", async function () {

        const file = fileInput.files[0];

        const version = ++fileVersion;

        imported = false;

        clearFeedback();

        if (!file) {

            return;
        }

        if (file.size > 512 * 1024) {

            showFeedback(
                "Please select a single paper under 512 KB.",
                "error"
            );

            return;
        }

        const extension = "." + currentMethod;

        if (!file.name.toLowerCase().endsWith(extension)) {

            showFeedback(
                "Please select a " + extension + " file.",
                "error"
            );

            return;
        }

        try {

            const text = await file.text();

            // Ignore a previous file if the user switched tabs.

            if (version !== fileVersion || !dialog.open) {

                return;
            }

            const paper = currentMethod === "json"
                ? parseJsonPaper(text)
                : parseTextPaper(text, file.name);

            titleInput.value = paper.title;

            authorsInput.value = paper.authors;

            abstractInput.value = paper.abstract;

            urlInput.value = paper.url;

            imported = true;

            showFeedback(
                "File imported. Review the details before submitting.",
                "info"
            );

        } catch (error) {

            if (version === fileVersion) {

                showFeedback(error.message, "error");
            }
        }
    });


    // ==================================================
    // VALIDATION
    // ==================================================

    function readPaper() {

        const paper = {

            title: titleInput.value.trim(),

            authors: authorsInput.value.trim(),

            abstract: abstractInput.value.trim(),

            url: urlInput.value.trim()
        };

        if (currentMethod !== "manual" && !imported) {

            throw new Error(
                "Please import a valid file first."
            );
        }

        if (
            !paper.title ||
            !paper.authors ||
            !paper.abstract ||
            !paper.url
        ) {

            throw new Error(
                "Please complete all paper details."
            );
        }

        // Match the byte limits enforced by the C++ server.

        const encoder = new TextEncoder();

        const limits = {

            title: 250,

            authors: 1000,

            abstract: 20000,

            url: 2048
        };

        for (const field of Object.keys(limits)) {

            if (
                encoder.encode(paper[field]).length >
                limits[field]
            ) {

                throw new Error(
                    "The " + field +
                    " exceeds the server's length limit."
                );
            }
        }

        let parsedUrl;

        try {

            parsedUrl = new URL(paper.url);

        } catch {

            throw new Error(
                "Enter a valid paper URL."
            );
        }

        if (
            parsedUrl.protocol !== "http:" &&
            parsedUrl.protocol !== "https:"
        ) {

            throw new Error(
                "Only HTTP and HTTPS links are supported."
            );
        }

        if (parsedUrl.username || parsedUrl.password) {

            throw new Error(
                "Please use a URL without embedded credentials."
            );
        }

        return paper;
    }


    // ==================================================
    // DOCUMENT SUBMISSION
    // ==================================================

    paperForm.addEventListener("submit", async function (event) {

        event.preventDefault();

        if (busy) {

            return;
        }

        clearFeedback();

        try {

            const paper = readPaper();

            setBusy(true);

            submitButton.textContent = "Adding paper…";

            const result = await submitRequest(
                "/documents",
                adminPassword,
                paper
            );

            addedTitle = paper.title;

            adminPassword = "";

            paperForm.hidden = true;

            viewButton.hidden = false;

            showFeedback(
                "Paper added successfully. Document ID " +
                result.id + ".",
                "success"
            );

            // Refresh the collection count from the server.

            loadCollectionInfo();

            viewButton.focus();

        } catch (error) {

            if (error.status === 403) {

                adminPassword = "";

                paperForm.hidden = true;

                adminForm.hidden = false;
            }

            showFeedback(error.message, "error");

        } finally {

            setBusy(false);

            submitButton.textContent = "Add to collection";
        }
    });


    // ==================================================
    // SEARCH FOR THE NEW DOCUMENT
    // ==================================================

    viewButton.addEventListener("click", function () {

        const title = addedTitle;

        dialog.close();

        navigateTo(title, 1);
    });

})();