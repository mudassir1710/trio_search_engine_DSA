"""Checks that document_offsets.tsv really points at the right documents."""
import json
import sys

folder = sys.argv[1]
offsets = {}
for line in open(folder + "/document_offsets.tsv"):
    doc, pos = line.split("\t")
    offsets[int(doc)] = int(pos)

with open(folder + "/documents.jsonl", "rb") as f:
    for doc in (0, len(offsets) // 2, max(offsets)):
        f.seek(offsets[doc])                       # jump straight to that document
        stored = json.loads(f.readline())["doc_id"]
        print("asked for", doc, "-> got", stored, "OK" if stored == doc else "WRONG")