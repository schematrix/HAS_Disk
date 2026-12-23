#!/usr/bin/env bash
# Fener yazılımını Docker'daki ESP-IDF ile derler. / Builds the fener firmware with ESP-IDF in Docker.
#   ./fener/yazilim/derle.sh <RadioLib 8.0.0 klasörü> <çıktı klasörü / output dir>
set -euo pipefail

[ $# -eq 2 ] || { sed -n '2,3p' "$0" >&2; exit 1; }
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
RADIOLIB="$(cd "$1" && pwd)"
mkdir -p "$2"
CIKTI="$(cd "$2" && pwd)"

# sdkconfig de geçici klasörde: repo salt okunur bağlanır / the repo is mounted read-only
docker run --rm -v "$REPO:/repo:ro" -v "$RADIOLIB:/radiolib:ro" -v "$CIKTI:/cikti" \
  -e IDF_COMPONENT_MANAGER=0 espressif/idf:v5.4.2 bash -ec '
    idf.py -C /repo/fener/yazilim -B /tmp/b -DSDKCONFIG=/tmp/b/sdkconfig -DEXTRA_COMPONENT_DIRS=/radiolib build
    cd /tmp/b
    cp bootloader/bootloader.bin partition_table/partition-table.bin fener.bin /cikti/'
