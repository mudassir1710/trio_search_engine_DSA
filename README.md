# Trio Search Engine

A search engine built over 97,000 arXiv papers, for the CS-250 Data Structures and Algorithms semester project (NUST SEECS).

**Deliverable 2** (this stage) builds the three core index structures: the **lexicon**, the **forward index** and the **inverted index**. All index data is stored in plain files (no database).

## Dataset

- **Source:** arXiv metadata snapshot, Kaggle `Cornell-University/arxiv` (one JSON paper per line).
- **License:** CC0 1.0 Universal (Public Domain), as stated on the Kaggle dataset page. We credit arXiv and Cornell University as a courtesy.
- **Project subset:** 97,000 papers, built by `tools/make_subset.py`:
  - the paper's first category belongs to one of eight subject groups (Computer Science, Mathematics, Physics, Quantitative Biology, Quantitative Finance, Statistics, EESS, Economics),
  - title + abstract contain at least 65 words,
  - papers are picked at random with a fixed seed (42), so the subset is repeatable.
- **Median length** of the subset (title + abstract): 161 words.
- The full dataset is **not** stored in this repository (too large). A 1,000-paper test sample is in `sample/sample_1000.json`.

## Requirements

- **g++ 10 or newer** (C++17, uses `<filesystem>`). Tested with g++ 16.2 (MSYS2 UCRT64) on Windows.
- **Python 3** (only for the helper scripts in `tools/`).
- The libraries `nlohmann/json` and `cpp-httplib` are already included in `src/third_party/` (both are single header files, MIT licensed).

## Folder layout

```
src/
  tokenizer.h        text -> lowercase words
  lexicon.h          word <-> id table
  build_indexes.cpp  builds lexicon, forward index, inverted index and document store
  third_party/       json.hpp, httplib.h
tools/
  make_subset.py     builds the 97,000-paper subset from the full arXiv file
  check_offsets.py   checks that document_offsets.tsv points at the right documents
sample/
  sample_1000.json   1,000 test papers
sample_output/       index files built from the 1,000-paper sample (for reference)
```

## Build and run (test on the sample)

From the project folder:

```
g++ -std=c++17 -O2 src/build_indexes.cpp -o build_indexes
./build_indexes sample/sample_1000.json output_sample_run
```

On Windows PowerShell, use `src\build_indexes.cpp`, `-o build_indexes.exe` and `.\build_indexes.exe`.

The output folder **must not already exist**; the program refuses to overwrite one and removes a half-written folder if anything fails.

Expected output for the sample:

```
Papers indexed: 1000
Unique words: 13379
Wrote indexes to "output_sample_run"
```

Check that the document offsets are correct:

```
python tools/check_offsets.py output_sample_run
```

It must print `OK` three times.

## Run on the full 97,000-paper subset

1. Download the arXiv metadata file from Kaggle and place it at `data/arxiv-metadata-oai-snapshot.json`.
2. Build the subset (takes a few minutes): `python tools/make_subset.py` (writes `data/arxiv_subset_97k.json`).
3. Build the indexes: `./build_indexes data/arxiv_subset_97k.json output_full`

Result on a Windows laptop: **97,000 papers indexed, 137,923 unique words, about 47 seconds**.

Output sizes for the full subset: `documents.jsonl` 170.3 MB, `document_offsets.tsv` 1.4 MB, `forward_index.tsv` 64.7 MB, `inverted_index.tsv` 188.1 MB, `lexicon.txt` 1.9 MB.

## Output files

| File | Contents |
|---|---|
| `lexicon.txt` | One line per word: `word<TAB>word_id`. Ids are assigned in order of first appearance, starting at 0. |
| `forward_index.tsv` | One line per paper. It starts with the paper's `doc_id`, followed by the words of its title and then of its abstract, each with its frequency and the position of its first occurrence. |
| `inverted_index.tsv` | One line per (word, paper) pair: `word_id, doc_id, title_count, abstract_count, first_title_position, first_abstract_position`. Sorted by `word_id`, and by `doc_id` within a word. A position of `-1` means the word does not occur in that field. |
| `documents.jsonl` | The document store: every original paper (one JSON object per line) plus its `doc_id`. |
| `document_offsets.tsv` | `doc_id<TAB>byte offset` of that paper's line in `documents.jsonl`, so a single document can be read directly without scanning the file. |

All files use plain `\n` line endings (written in binary mode), so they behave the same on Windows and Linux.

## How it works

1. **Tokenizer** (`tokenizer.h`): lowercases the text and treats every character that is not a letter or digit as a separator. Tokens shorter than 2 or longer than 30 characters are dropped. Common words such as "and" and "the" are kept, and no stemming is applied.
2. **Lexicon**: every new word receives the next free integer id.
3. **Forward index**: for each paper, the words of the title and of the abstract are counted separately, together with the position of the first occurrence in each.
4. **Inverted index**: the forward index is read back and regrouped by word. Because papers are processed in increasing `doc_id` order, each word's list is already sorted by document, which multi-word search (list intersection) relies on.
5. **Document store**: the original paper is saved with its `doc_id`, and its byte offset is recorded.

The builder checks its input: an empty or duplicate arXiv id, a line that is not valid JSON (reported with its line number), or an empty input file stops the build with a clear error.

## Team and workflow

- `@mudassir1710`, `@fatimafaizanfarooqi`, `@mmajeedbese25seecs`
- `main` always holds working code. Each piece of work is done on its own branch (`feature/...`) and merged through a pull request that a teammate reviews.

## Coming next

Barrels (splitting the inverted index into smaller files), single- and multi-word search, ranking, semantic search, autocomplete, the web interface, adding new documents, and deployment.

## Credits and license

Data: arXiv metadata (CC0), provided by Cornell University via Kaggle. Libraries: nlohmann/json and cpp-httplib (MIT).
