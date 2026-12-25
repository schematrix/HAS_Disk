#!/usr/bin/env bash
# config/content*.conf içindeki her ZIM'in Kiwix kataloğunda hâlâ bulunduğunu denetler. Hiçbir şey indirmez.
# Checks that every ZIM in config/content*.conf is still in the Kiwix catalog. Downloads nothing.
#
# Kullanım / usage:  ./scripts/check-catalog.sh [config-dosyası ...]
# Çıkış kodu / exit code:  0 = hepsi var / all found,  1 = eksik var / something is missing,  2 = katalog alınamadı / catalog unreachable
set -uo pipefail
shopt -s nullglob

CATALOG_URL="${CATALOG_URL:-https://library.kiwix.org/catalog/v2/entries?count=-1}"
confs=("$@")
[ "${#confs[@]}" -gt 0 ] || confs=("$(cd "$(dirname "$0")/.." && pwd)"/config/content*.conf)

CAT=$(mktemp)
trap 'rm -f "$CAT"' EXIT
if ! curl -fsSL -m 300 "$CATALOG_URL" -o "$CAT" || ! grep -q '<entry>' "$CAT"; then
  echo "!! Katalog alınamadı / catalog unreachable: $CATALOG_URL" >&2
  exit 2
fi

# download-content.sh ile aynı eşleşme / same match as download-content.sh
missing=0; checked=0
for conf in "${confs[@]}"; do
  while read -r folder prefix _; do
    case "$folder" in ''|\#*) continue;; esac
    checked=$((checked + 1))
    url=$(grep -oE "href=\"https://[^\"]*/${prefix}_[0-9]{4}-[0-9]{2}[a-z]?\.zim(\.meta4)?\"" "$CAT" | sort -u | tail -1)
    if [ -z "$url" ]; then
      echo "!! ${conf##*/}: $prefix katalogda yok / not in the catalog"; missing=$((missing + 1))
    elif [[ "$url" != */zim/"$folder"/* ]]; then
      echo "-- ${conf##*/}: $prefix '$folder' klasöründe değil / is not under '$folder' (${url#href=})"
    fi
  done < "$conf"
done

echo "$checked satır denetlendi / lines checked, $missing eksik / missing"
[ "$missing" -eq 0 ]
