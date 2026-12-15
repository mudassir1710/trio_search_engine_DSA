# Trio Search Engine

A search engine built over 97,000 arXiv papers, for the CS-250 Data Structures and Algorithms semester project (NUST SEECS). Everything is stored in plain files (no database).

**Team:** Mudassir Sheikh (`@mudassir1710`), Fatima Faizan (`@fatimafaizanfarooqi`), Noman Majeed (`@mmajeedbese25seecs`)

## Project status

| Component | Status |
|---|---|
| Tokenizer, lexicon, forward index, inverted index | Done (`build_indexes`) |
| Barrels (size-balanced split, directory, seek-based loading, cache) | Done (`build_barrels`, `barrel_store.h`, with test and verifier) |
| Multi-word search (all words must match) and ranking (BM25 + metadata) | Done as a console program (`search_engine`) |
| Search connected to the new barrels, top-k results, pagination | In progress |
| Autocomplete, semantic search, adding new documents | Planned |
| Web server, web interface, deployment, benchmarks | Planned |

## Dataset

- **Source:** arXiv metadata snapshot, Kaggle `Cornell-University/arxiv` (one JSON paper per line).
- **License:** CC0 1.0 Universal (Public Domain), as stated on the Kaggle dataset page. We credit arXiv and Cornell University as a courtesy.
- **Project subset:** 97,000 papers, built by `tools/make_subset.py`:
  - the paper's first category belongs to one of eight subject groups (Computer Science, Mathematics, Physics, Quantitative Biology, Quantitative Finance, Statistics, EESS, Economics),
  - title + abstract contain at least 65 words,
  - papers are chosen at random with a fixed seed (42), so the subset is repeatable.
- **Median length** of the subset (title + abstract): 161 words.
- The full dataset is **not** stored in this repository (too large). A 1,000-paper test sample is in `sample/sample_1000.json`.

## Requirements

- **g++ 10 or newer** (C++17, uses `<filesystem>`). Tested with g++ 16.2 (MSYS2 UCRT64) on Windows.
- **Python 3** (only for the helper scripts in `tools/`).
- `nlohmann/json` and `cpp-httplib` are included in `src/third_party/` (single header files, MIT licensed).

## Folder layout

```
src/
  tokenizer.h          text -> lowercase words
  lexicon.h            word <-> id table
  forward_index.h      writes the forward index
  inverted_index.h     builds and saves the inverted index
  build_indexes.cpp    builds lexicon, forward index and inverted index
  barrel_store.h       barrel directory, seek-based loading, LRU cache
  build_barrels.cpp    splits the inverted index into barrels
  test_barrels.cpp     look up words in the barrels, and a small benchmark
  verify_barrels.cpp   checks that barrels match the original inverted index
  ranking.h            BM25 and metadata ranking
  search_engine.cpp    console search: query -> ranked papers
  third_party/         json.hpp, httplib.h
tools/
  make_subset.py       builds the 97,000-paper subset from the full arXiv file
  check_offsets.py     checks that document_offsets.tsv points at the right documents
sample/                sample_1000.json (1,000 test papers)
sample_output/         ready-made index files built from the sample (see "Output files")
web/                   web interface (in progress)
```

## Build and run

Commands are for Windows PowerShell. On Linux or macOS, use `/` instead of `\` and drop `.exe`. **Output folders must not exist yet**, and we name them `output_...` so Git ignores them.

### 1. Build the indexes (test on the 1,000-paper sample)

```
g++ -std=c++17 -O2 src\build_indexes.cpp -o build_indexes.exe
.\build_indexes.exe sample\sample_1000.json output_sample
```

Expected: `Total documents: 1000` and `Unique words: 13379`.

For the full 97,000-paper subset:

1. Download the arXiv metadata file from Kaggle and place it at `data\arxiv-metadata-oai-snapshot.json`.
2. `python tools\make_subset.py` (writes `data\arxiv_subset_97k.json`, takes a few minutes).
3. `.\build_indexes.exe data\arxiv_subset_97k.json output_full`

Expected: `Total documents: 97000` and `Unique words: 137923`.

### 2. Build and check the barrels

```
g++ -std=c++17 -O2 src\build_barrels.cpp -o build_barrels.exe
g++ -std=c++17 -O2 src\verify_barrels.cpp -o verify_barrels.exe
g++ -std=c++17 -O2 src\test_barrels.cpp -o test_barrels.exe
.\build_barrels.exe output_sample\inverted_index.tsv output_barrels_sample 200
.\verify_barrels.exe output_barrels_sample output_sample\inverted_index.tsv
```

The last argument of `build_barrels` is the target barrel size in KB (default 8192, i.e. 8 MB; 200 is used here so the small sample splits into several barrels). On the sample this creates 7 barrels, and `verify_barrels` must print `VERIFIED: 13379 words, 100565 postings checked, 0 mismatches`.

Look a word up (type a word, for example `shallow`; the lookup prints its word id, the number of papers and the first postings):

```
.\test_barrels.exe output_barrels_sample output_sample\lexicon.txt
```

Timing benchmark (2,000 random words, plus the 10 longest posting lists):

```
.\test_barrels.exe output_barrels_sample output_sample\lexicon.txt bench
```

### 3. Search (console)

```
g++ -std=c++17 -O2 src\search_engine.cpp -o search_engine.exe
.\search_engine.exe LEXICON OFFSETS DOCUMENTS BARREL_FOLDER
```

The program asks for a query and an optional arXiv category (for example `cs.AI`), then prints the ranked papers. `OFFSETS` is `document_offsets.tsv` and `DOCUMENTS` is `documents.jsonl`; ready-made copies for the sample are in `sample_output/`.

### 4. Search in the browser

From the repository root, build barrels for the checked-in 1,000-paper sample
and start the local server:

```powershell
g++ -std=c++17 -O2 src/build_barrels.cpp -o build_barrels.exe
g++ -std=c++17 -O2 -pthread src/web_server.cpp -o web_server.exe -lws2_32
.\build_barrels.exe sample_output/inverted_index.tsv output_barrels_sample 200
.\web_server.exe sample_output output_barrels_sample
```

On Linux or macOS, omit `-lws2_32` and `.exe`, and run executables with
`./`. Open <http://127.0.0.1:8080/>. The browser uses the same BM25 and
metadata ranking functions as console search and displays up to 20 papers.

The server accepts another index folder and its matching barrel folder as
arguments. Keep the lexicon, document store, offsets, and barrels from the
same dataset together.

## Output files

| File | Contents |
|---|---|
| `lexicon.txt` | One line per word: `word<TAB>word_id`. Ids are assigned in order of first appearance, starting at 0. |
| `forward_index.tsv` | One line per paper: `doc_id`, the number of title words, the title word ids in order, the number of abstract words, then the abstract word ids in order (all tab separated). |
| `inverted_index.tsv` | One line per (word, paper): `word_id, doc_id, title_count, abstract_count, first_title_position, first_abstract_position`. Sorted by `word_id`, and by `doc_id` within a word. A position of `-1` means the word is not in that field. |
| `barrel_N.tsv` | The inverted index cut into files of about the target size. One line per paper: `doc_id, title_count, abstract_count, first_title_position, first_abstract_position`. A word's lines are never split across two barrels. |
| `barrel_directory.tsv` | One line per word: `word_id, barrel_no, byte_offset, byte_length, doc_count`. This small file is all that is kept in memory; a word's postings are read by jumping to `byte_offset` in its barrel. |
| `documents.jsonl` | The document store: every original paper (one JSON object per line) plus its `doc_id`. |
| `document_offsets.tsv` | `doc_id<TAB>byte offset` of the paper's line in `documents.jsonl`, so one paper can be read without scanning the file. |

`documents.jsonl` and `document_offsets.tsv` are currently provided as ready-made files in `sample_output/`; `build_indexes` does not write them yet (see "Known limitations").

## How it works

1. **Tokenizer:** lowercases the text and treats every character that is not a letter or digit as a separator. Tokens shorter than 2 or longer than 30 characters are dropped. Common words such as "and" and "the" are kept, and no stemming is applied.
2. **Lexicon:** every new word receives the next free integer id.
3. **Forward index:** for each paper, the word ids of the title and of the abstract are written in order.
4. **Inverted index:** for each word, the list of papers that contain it, with the title and abstract counts and the position of the first occurrence in each field. Papers are processed in increasing `doc_id` order, so each list is already sorted, which multi-word search relies on.
5. **Barrels:** the inverted index is read once and cut into files of about 8 MB, starting a new file at a word boundary, so file sizes stay balanced even though a few very common words have huge lists. The directory records where each word starts. To read a word, the program jumps straight to its bytes, and a small LRU cache keeps recently used lists in memory. Files are written and read in binary mode, so byte offsets are exact on Windows and Linux.
6. **Search:** the query is tokenized, each word is looked up in the lexicon and its postings are loaded. The paper lists are intersected (a paper must contain **all** query words, in any positions), and the matches are ranked.
7. **Ranking:** a paper's score is
   `0.70 x normalized BM25 + 0.10 x recency + 0.12 x category match + 0.05 x published + 0.03 x revisions`
   - **BM25** (k1 = 1.2, b = 0.75) with the term frequency `2 x title_count + abstract_count`, so a title match counts double.
   - **Recency** = `exp(-age_in_days / 3650)`, using the paper's `update_date`.
   - **Category match** = 1 if the paper has the category the user typed, otherwise 0.
   - **Published** = 1 if the paper has a journal reference.
   - **Revisions** = `min(versions - 1, 5) / 5`.

## Known limitations

- The console search reads barrels by the formula `word_id / 1000`, while `build_barrels` creates size-balanced barrels with a directory. Connecting `search_engine` to `BarrelStore` is the next task.
- `build_indexes` does not yet write `documents.jsonl` and `document_offsets.tsv`.
- The search program prints every matching paper (no top-10 limit or pagination), runs in the console only, and reads `documents.jsonl` once at start to load paper information.
- Not started yet: autocomplete, semantic search, adding new documents, the web server and interface, deployment, and the performance benchmark of the whole engine.

## Team workflow

- `main` always holds working code. Each piece of work is done on its own branch (`feature/...`) and merged through a pull request.
- Generated folders (`output_*`) and the datasets (`data/`) are not committed.

## Credits and license

Data: arXiv metadata (CC0), provided by Cornell University via Kaggle. Libraries: nlohmann/json and cpp-httplib (MIT).