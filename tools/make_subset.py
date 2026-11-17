"""
make_subset.py - builds the project's 97,000-paper subset from the full arXiv file.

Rules (same as in our proposal):
  * paper must belong to one of the 8 arXiv subject groups (by its first category)
  * title + abstract must have at least 65 words
  * 97,000 papers are picked at random (fixed seed, so results are repeatable)

Outputs:
  data/arxiv_subset_97k.json   the subset (not committed to Git, too big)
  sample/sample_1000.json      1,000 papers from it, for testing (committed to Git)
"""
import json
import random
import statistics
from collections import Counter

SRC = "data/arxiv-metadata-oai-snapshot.json"
OUT = "data/arxiv_subset_97k.json"
SAMPLE_OUT = "sample/sample_1000.json"
TARGET = 97000
MIN_WORDS = 65
SEED = 42


def group_of(first_category):
    """Maps a category like 'cs.LG' or 'hep-ph' to one of the 8 subject groups."""
    c = first_category
    if c.startswith("cs."):
        return "Computer Science"
    if c.startswith("math."):
        return "Mathematics"
    if c.startswith("q-bio"):
        return "Quantitative Biology"
    if c.startswith("q-fin"):
        return "Quantitative Finance"
    if c.startswith("stat"):
        return "Statistics"
    if c.startswith("eess"):
        return "EESS"
    if c.startswith("econ"):
        return "Economics"
    if c.startswith(("astro-ph", "cond-mat", "gr-qc", "hep-", "math-ph",
                     "nlin", "nucl-", "physics", "quant-ph")):
        return "Physics"
    return None  # old or unusual category: skip


def word_count(paper):
    return len(paper["title"].split()) + len(paper["abstract"].split())


random.seed(SEED)
reservoir = []   # list of (line_number, raw_line); a random sample of eligible papers
eligible = 0

print("Reading the big file... this can take 5-15 minutes.")
with open(SRC, encoding="utf-8") as f:
    for n, line in enumerate(f):
        try:
            paper = json.loads(line)
        except json.JSONDecodeError:
            continue
        cats = paper.get("categories", "").split()
        if not cats:
            continue
        if group_of(cats[0]) is None or word_count(paper) < MIN_WORDS:
            continue

        eligible += 1
        # Reservoir sampling: keeps a fair random sample without storing everything
        if len(reservoir) < TARGET:
            reservoir.append((n, line))
        else:
            j = random.randrange(eligible)
            if j < TARGET:
                reservoir[j] = (n, line)
        if n % 500000 == 0:
            print("  processed", n, "lines...")

reservoir.sort()  # restore original file order

groups = Counter()
words = []
with open(OUT, "w", encoding="utf-8") as out:
    for _, line in reservoir:
        out.write(line)
        p = json.loads(line)
        groups[group_of(p["categories"].split()[0])] += 1
        words.append(word_count(p))

with open(SAMPLE_OUT, "w", encoding="utf-8") as out:
    for i, (_, line) in enumerate(reservoir):
        if i % 97 == 0:
            out.write(line)

print("\n===== RESULTS =====")
print("Eligible papers in the full file:", eligible)
print("Papers in subset:", len(reservoir))
print("Median words (title + abstract):", statistics.median(words))
print("Papers per subject group:")
for g, c in groups.most_common():
    print("  ", g, c)
print("Wrote", OUT, "and", SAMPLE_OUT)