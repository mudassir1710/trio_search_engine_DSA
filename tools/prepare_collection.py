"""
Prepare a complete Folio search collection.

Uses the existing C++ index builder, barrel builder and verifier.

Example:
    python tools/prepare_collection.py data/arxiv_subset_97k.json output_folio_full
"""

import argparse
import json
import os
import subprocess
import tempfile
import time

from pathlib import Path


# ======================================================
# 1. FIND PROJECT EXECUTABLES
# ======================================================

PROJECT_ROOT = Path(__file__).resolve().parent.parent


def get_executable(name: str) -> Path:

    suffix = ".exe" if os.name == "nt" else ""

    executable = PROJECT_ROOT / f"{name}{suffix}"

    if not executable.is_file():

        raise FileNotFoundError(
            f"Missing executable: {executable}\n"
            f"Compile {name} before continuing."
        )

    return executable


# ======================================================
# 2. RUN AN EXISTING C++ PROGRAM
# ======================================================

def run_program(executable: Path, *arguments) -> None:

    command = [
        str(executable),
        *[str(argument) for argument in arguments]
    ]

    subprocess.run(command, check=True)


# ======================================================
# 3. GENERATE DOCUMENTS AND BYTE OFFSETS
# ======================================================

def prepare_documents(
    dataset: Path,
    index_folder: Path
) -> int:

    documents_path = index_folder / "documents.jsonl"

    offsets_path = index_folder / "document_offsets.tsv"

    forward_path = index_folder / "forward_index.tsv"

    document_count = 0

    with (
        dataset.open("r", encoding="utf-8-sig") as source,
        documents_path.open("wb") as documents,
        offsets_path.open(
            "w",
            encoding="utf-8",
            newline="\n"
        ) as offsets,
        forward_path.open(
            "r",
            encoding="utf-8"
        ) as forward
    ):

        for line_number, line in enumerate(source, start=1):

            # Match the C++ builder's handling of empty lines.

            if line.rstrip("\r\n") == "":
                continue

            try:

                paper = json.loads(line)

            except json.JSONDecodeError as error:

                raise ValueError(
                    f"Invalid JSON at line {line_number}: {error}"
                ) from error

            if not isinstance(paper, dict):

                raise ValueError(
                    f"Invalid paper at line {line_number}."
                )

            required_fields = [
                "id",
                "title",
                "abstract"
            ]

            for field in required_fields:

                if not isinstance(paper.get(field), str):

                    raise ValueError(
                        f"Invalid {field} at line {line_number}."
                    )

            if not paper["id"].strip():

                raise ValueError(
                    f"Missing arXiv ID at line {line_number}."
                )

            # The existing builder assigns IDs starting from zero.

            document_id = document_count

            # Confirm that the forward index uses the same ID.

            forward_line = forward.readline()

            if not forward_line:

                raise ValueError(
                    "Forward index ended before the dataset."
                )

            forward_id = int(
                forward_line.split("\t", 1)[0]
            )

            if forward_id != document_id:

                raise ValueError(
                    f"Document ID mismatch: "
                    f"expected {document_id}, got {forward_id}."
                )

            # Preserve the original arXiv ID and add an internal ID.

            paper["doc_id"] = document_id

            # Binary mode ensures tell() returns a byte offset.

            byte_offset = documents.tell()

            record = json.dumps(
                paper,
                ensure_ascii=False,
                separators=(",", ":"),
                allow_nan=False
            )

            documents.write(
                record.encode("utf-8") + b"\n"
            )

            offsets.write(
                f"{document_id}\t{byte_offset}\n"
            )

            document_count += 1

            if document_count % 10000 == 0:

                print(
                    f"  Prepared {document_count:,} papers...",
                    flush=True
                )

        if forward.readline():

            raise ValueError(
                "Forward index contains extra documents."
            )

    if document_count == 0:

        raise ValueError("The dataset contains no papers.")

    return document_count


# ======================================================
# 4. VERIFY EVERY DOCUMENT OFFSET
# ======================================================

def verify_documents(
    index_folder: Path,
    expected_count: int
) -> None:

    documents_path = index_folder / "documents.jsonl"

    offsets_path = index_folder / "document_offsets.tsv"

    checked = 0

    with (
        documents_path.open("rb") as documents,
        offsets_path.open("r", encoding="utf-8") as offsets
    ):

        for line in offsets:

            document_id, position = map(
                int,
                line.strip().split("\t")
            )

            if document_id != checked:

                raise ValueError(
                    f"Unexpected document ID: {document_id}."
                )

            if position != documents.tell():

                raise ValueError(
                    f"Incorrect byte offset for {document_id}."
                )

            documents.seek(position)

            record = documents.readline()

            if not record:

                raise ValueError(
                    f"Missing document {document_id}."
                )

            paper = json.loads(record)

            if paper.get("doc_id") != document_id:

                raise ValueError(
                    f"Offset mismatch for document {document_id}."
                )

            checked += 1

        if documents.read(1):

            raise ValueError(
                "Documents file contains unindexed records."
            )

    if checked != expected_count:

        raise ValueError(
            f"Expected {expected_count} documents, "
            f"verified {checked}."
        )

    print(
        f"  Verified all {checked:,} document offsets.",
        flush=True
    )


# ======================================================
# 5. PREPARE THE COMPLETE COLLECTION
# ======================================================

def prepare_collection(
    dataset: Path,
    output_folder: Path,
    barrel_size: int
) -> None:

    if not dataset.is_file():

        raise FileNotFoundError(
            f"Dataset not found: {dataset}"
        )

    if output_folder.exists():

        raise FileExistsError(
            f"Output folder already exists: {output_folder}\n"
            "Choose a new output folder."
        )

    if barrel_size <= 0:

        raise ValueError(
            "Barrel size must be positive."
        )

    build_indexes = get_executable("build_indexes")

    build_barrels = get_executable("build_barrels")

    verify_barrels = get_executable("verify_barrels")

    output_folder.parent.mkdir(
        parents=True,
        exist_ok=True
    )

    start_time = time.perf_counter()

    original_file = dataset.stat()

    print("\n========================================")
    print("       FOLIO COLLECTION BUILDER")
    print("========================================")

    print(f"Dataset: {dataset}")
    print(f"Output:  {output_folder}")

    # Build in a temporary directory first.
    # Publish the collection only after verification succeeds.

    with tempfile.TemporaryDirectory(
        prefix="output_folio_temp_",
        dir=output_folder.parent
    ) as temporary_directory:

        index_folder = Path(temporary_directory) / "collection"

        barrel_folder = index_folder / "barrels"

        print(
            "\n[1/5] Building C++ indexes...",
            flush=True
        )

        run_program(
            build_indexes,
            dataset,
            index_folder
        )

        required_files = [
            "lexicon.txt",
            "forward_index.tsv",
            "inverted_index.tsv"
        ]

        for filename in required_files:

            path = index_folder / filename

            if not path.is_file() or path.stat().st_size == 0:

                raise ValueError(
                    f"Missing or empty index: {filename}"
                )

        print(
            "\n[2/5] Preparing documents and offsets...",
            flush=True
        )

        count = prepare_documents(
            dataset,
            index_folder
        )

        print(f"  Total documents: {count:,}")

        current_file = dataset.stat()

        if (
            current_file.st_size != original_file.st_size
            or current_file.st_mtime_ns != original_file.st_mtime_ns
        ):

            raise ValueError(
                "Dataset changed during processing."
            )

        print(
            "\n[3/5] Verifying document offsets...",
            flush=True
        )

        verify_documents(index_folder, count)

        print(
            "\n[4/5] Building barrels...",
            flush=True
        )

        run_program(
            build_barrels,
            index_folder / "inverted_index.tsv",
            barrel_folder,
            barrel_size
        )

        print(
            "\n[5/5] Verifying barrel integrity...",
            flush=True
        )

        run_program(
            verify_barrels,
            barrel_folder,
            index_folder / "inverted_index.tsv"
        )

        # Move the completed collection into its final folder.

        index_folder.rename(output_folder)

    elapsed = time.perf_counter() - start_time

    print("\n========================================")
    print("       COLLECTION READY")
    print("========================================")

    print(f"Documents: {count:,}")

    print(f"Build time: {elapsed:.2f} seconds")

    print(f"Index folder: {output_folder}")

    print(f"Barrel folder: {output_folder / 'barrels'}")

    print("========================================\n")


# ======================================================
# 6. COMMAND-LINE ARGUMENTS
# ======================================================

def main() -> None:

    parser = argparse.ArgumentParser(
        description="Build and verify a Folio collection."
    )

    parser.add_argument(
        "dataset",
        type=Path,
        help="Path to the JSON Lines dataset"
    )

    parser.add_argument(
        "output_folder",
        type=Path,
        help="New folder for the generated collection"
    )

    parser.add_argument(
        "--barrel-kb",
        type=int,
        default=8192,
        help="Target barrel size in kilobytes"
    )

    args = parser.parse_args()

    try:

        prepare_collection(
            args.dataset.resolve(),
            args.output_folder.resolve(),
            args.barrel_kb
        )

    except (
        OSError,
        ValueError,
        subprocess.CalledProcessError
    ) as error:

        parser.exit(
            1,
            f"\nCollection preparation failed: {error}\n"
        )


if __name__ == "__main__":
    main()