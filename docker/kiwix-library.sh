#!/usr/bin/env bash
# /library/zims/content altındaki ZIM'lerden Kiwix kütüphanesini (library.xml) yeniden oluşturur.
# Rebuilds the Kiwix library (library.xml) from the ZIMs under /library/zims/content.
# Dosya aynı klasörde hazırlanıp tek adımda değiştirilir; kiwix-serve yarım dosya görmez.
# The file is built in the same directory and swapped in one step, so kiwix-serve never sees a partial file.
set -euo pipefail
shopt -s nullglob

ZIM_DIR="${ZIM_DIR:-/library/zims/content}"
LIB="${KIWIX_LIBRARY:-/library/zims/library.xml}"

mkdir -p -- "$ZIM_DIR" "$(dirname -- "$LIB")"
tmp=$(mktemp "$LIB.XXXXXX")
trap 'rm -f -- "$tmp"' EXIT
printf '<?xml version="1.0" encoding="UTF-8"?>\n<library version="20110515">\n</library>\n' > "$tmp"

count=0
for zim in "$ZIM_DIR"/*.zim; do
  if kiwix-manage "$tmp" add "$zim"; then
    count=$((count + 1))
  else
    echo "!! kütüphaneye eklenemedi / could not add: $zim" >&2
  fi
done

chmod 0644 "$tmp"
mv -f -- "$tmp" "$LIB"
trap - EXIT
echo "Kiwix kütüphanesi / library: $count ZIM ($LIB)"
