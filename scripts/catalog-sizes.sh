#!/usr/bin/env bash
# config/content.conf'taki her ZIM'in en yeni sürümünü ve gerçek boyutunu Kiwix kataloğundan alır,
# ana sayfanın ve yönetim panelinin okuduğu sizes.json'a yazar. İnternet yoksa eski dosya kalır.
# Looks up the newest version and real size of each ZIM in config/content.conf in the Kiwix catalog and
# writes them to sizes.json, read by the homepage and the admin panel. Without internet the old file stays.
#
# Kullanım / usage:  ./scripts/catalog-sizes.sh [config-dosyası / config file]
# Ortam / environment:  WEB=/library/www/html  CATALOG_URL=https://library.kiwix.org/catalog/v2/entries?count=-1
#   CATALOG_FILE=<yol / path>  önceden indirilmiş katalog (download-content.sh verir) / an already downloaded catalog
#   SIZES_OUT=<yol / path>     çıktı dosyası; repodaki ilk liste için: SIZES_OUT=config/sizes.json
#                              output file; for the starter list in the repo: SIZES_OUT=config/sizes.json
set -uo pipefail

CONF="${1:-$(cd "$(dirname "$0")/.." && pwd)/config/content.conf}"
WEB="${WEB:-/library/www/html}"
OUT="${SIZES_OUT:-$WEB/home/sizes.json}"
CATALOG_URL="${CATALOG_URL:-https://library.kiwix.org/catalog/v2/entries?count=-1}"

CAT="${CATALOG_FILE:-}"
if [ -z "$CAT" ]; then
  CAT=$(mktemp)
  trap 'rm -f "$CAT"' EXIT
  if ! curl -fsSL -m 300 "$CATALOG_URL" -o "$CAT"; then
    echo "!! Katalog alınamadı, boyutlar güncellenmedi / catalog unreachable, sizes not updated" >&2
    exit 0
  fi
fi

json() { local s=${1//\\/\\\\}; printf '"%s"' "${s//\"/\\\"}"; }
items=""
n=0

# Önceki dosya: katalogda bulunamayan içeriğin eski değeri korunur (kesik ya da eksik katalog dosyayı bozmaz).
# Previous file: an item missing from the catalog keeps its old value (a cut or partial catalog cannot spoil the file).
old=""
[ -s "$OUT" ] && old=$(cat "$OUT")
kept=0
while read -r folder prefix _; do
  case "$folder" in '' | \#*) continue ;; esac
  # Katalog satırı / catalog line:  href="https://.../<prefix>_YYYY-MM.zim" length="<bytes>"  (eskiden / used to be .zim.meta4)
  entry=$(grep -oE "href=\"https://[^\"]*/${prefix}_[0-9]{4}-[0-9]{2}[a-z]?\.zim(\.meta4)?\"[^>]*length=\"[0-9]+\"" "$CAT" | sort -u | tail -1)
  if [ -z "$entry" ]; then
    prev=$(grep -oE "\"${prefix//./\.}\":\{\"file\":\"[^\"]*\",\"bytes\":[0-9]+\}" <<<"$old" | head -1)
    if [ -n "$prev" ]; then items+="${items:+,}$prev"; kept=$((kept + 1)); fi
    continue
  fi
  file=$(sed -E 's#^href="[^"]*/([^/"]*\.zim)(\.meta4)?".*#\1#' <<<"$entry")
  bytes=$(sed -E 's/.*length="([0-9]+)".*/\1/' <<<"$entry")
  items+="${items:+,}$(json "$prefix"):{\"file\":$(json "$file"),\"bytes\":$bytes}"
  n=$((n + 1))
done <"$CONF"

[ "$n" -gt 0 ] || { echo "!! Katalogda eşleşen içerik yok / no matching content in the catalog" >&2; exit 0; }
mkdir -p "$(dirname "$OUT")"
printf '{"checked":"%s","items":{%s}}\n' "$(date -Is)" "$items" >"$OUT.tmp"
chmod 644 "$OUT.tmp" && mv "$OUT.tmp" "$OUT"
echo "Boyutlar / sizes: $n içerik / items (+$kept eski / kept) → $OUT"
