# ---------- Build stage: compile server + build barrels ----------
FROM ubuntu:24.04 AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ curl ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app

COPY src ./src
COPY tools/server ./tools/server
COPY sample_output ./sample_output

RUN g++ -std=c++17 -O2 -pthread -Isrc -Itools/server tools/server/server.cpp -o folio_server \
 && g++ -std=c++17 -O2 -Isrc src/build_barrels.cpp -o build_barrels

# DATA_URL (optional): link to a .tar.gz of a full index folder containing
# lexicon.txt, documents.jsonl, document_offsets.tsv, inverted_index.tsv
# (files at the top level of the archive). If empty, the 1,000-paper sample is used.
ARG DATA_URL=""
ARG BARREL_KB=200
RUN mkdir index \
 && if [ -n "$DATA_URL" ]; then curl -fL "$DATA_URL" | tar xz -C index; \
    else cp -r sample_output/. index/; fi \
 && ./build_barrels index/inverted_index.tsv barrels $BARREL_KB

# ---------- Runtime stage ----------
FROM ubuntu:24.04
WORKDIR /app
COPY --from=build /app/folio_server ./folio_server
COPY --from=build /app/index ./index
COPY --from=build /app/barrels ./barrels
COPY web ./web

ENV HOST=0.0.0.0
# Railway sets PORT automatically; set FOLIO_ADMIN_PASSWORD (12+ chars) in Railway Variables.
CMD ["./folio_server", "index", "barrels", "web"]
