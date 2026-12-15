"""Prepare the document store for the same JSONL used by build_indexes."""

import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory


def prepare_documents(dataset: Path, index_folder: Path) -> int:
    required = ("lexicon.txt", "inverted_index.tsv")
    if not all((index_folder / name).is_file() for name in required):
        raise ValueError("Build the indexes from this dataset first.")

    filenames = ("documents.jsonl", "document_offsets.tsv")
    if any((index_folder / name).exists() for name in filenames):
        raise ValueError("The document store or offsets already exist. Use a fresh index folder.")

    with TemporaryDirectory(dir=index_folder) as temporary:
        pending = Path(temporary)
        count = 0
        with (
            dataset.open(encoding="utf-8") as source,
            (pending / filenames[0]).open("wb") as documents,
            (pending / filenames[1]).open("w", encoding="ascii", newline="\n") as offsets,
        ):
            for line in source:
                if line == "\n":
                    continue
                paper = json.loads(line)
                paper["doc_id"] = count
                offsets.write(f"{count}\t{documents.tell()}\n")
                documents.write((json.dumps(paper, ensure_ascii=False) + "\n").encode("utf-8"))
                count += 1

        if count == 0:
            raise ValueError("The dataset has no papers.")

        for name in filenames:
            (pending / name).rename(index_folder / name)
    return count


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dataset", type=Path)
    parser.add_argument("index_folder", type=Path)
    args = parser.parse_args()

    try:
        count = prepare_documents(args.dataset, args.index_folder)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")

    print(f"Prepared documents and byte offsets for {count:,} papers.")


if __name__ == "__main__":
    main()