#!/usr/bin/env bash
# HAS_PrepperDisk ana sayfasını Internet-in-a-Box'a kurar (eskisinin yedeğini alır).
# Installs the HAS_PrepperDisk homepage into Internet-in-a-Box (backs up the old one).
set -euo pipefail

[ "$EUID" -eq 0 ] || { echo "sudo ile çalıştır / run with sudo" >&2; exit 1; }
SRC="$(cd "$(dirname "$0")/.." && pwd)/www/home"
DST=/library/www/html/home

[ -d "$DST" ] || { echo "$DST yok. Önce Internet-in-a-Box'ı kur / install Internet-in-a-Box first" >&2; exit 1; }

if [ -f "$DST/index.html" ] && [ ! -f "$DST/index.html.iiab-original" ]; then
  cp "$DST/index.html" "$DST/index.html.iiab-original"
fi
# www/home altındaki tüm sayfalar (ana sayfa, acil, okuyucu) ve ortak betik (has.js: tema, metinler)
# every page under www/home (home, emergency, reader) and the shared script (has.js: theme, texts)
cp "$SRC"/*.html "$SRC"/*.js "$DST/"
# HAS_GZIP=1 (Docker): sayfaların önceden sıkıştırılmış kopyaları (.gz); nginx gzip_static her istekte yeniden
# sıkıştırmak yerine bunları gönderir. Her kurulumda yeniden yazılır, eski kopya kalmaz. Pi'de (IIAB nginx) kapalı.
# HAS_GZIP=1 (Docker): precompressed copies (.gz) of the pages; nginx gzip_static sends them instead of compressing
# on every request. Rewritten on every install, so no stale copy is left. Off on the Pi (IIAB nginx).
for f in "$SRC"/*.html "$SRC"/*.js; do
  f="$DST/$(basename "$f")"
  if [ "${HAS_GZIP:-0}" = 1 ]; then gzip -9 -c "$f" >"$f.gz" && touch -r "$f" "$f.gz"; else rm -f "$f.gz"; fi
done
# Ana sayfa yalnız kurulu servisleri (harita, Kolibri, yönetim) gösterir / the homepage only lists installed services
"$(dirname "$0")/services.sh"
# Boyutlar: hiç internet görmemiş kutuda da görünsün diye repodaki liste (config/sizes.json) başlangıç olarak
# kopyalanır; internet varsa catalog-sizes.sh güncelini yazar. / Sizes: the list in the repo (config/sizes.json)
# is copied as a starting point so a box that never had internet still shows them; online, catalog-sizes.sh
# writes the current ones.
[ -s "$DST/sizes.json" ] || cp "$(dirname "$0")/../config/sizes.json" "$DST/sizes.json" 2>/dev/null || true
# Kesin ZIM boyutları (internet yoksa atlanır) / exact ZIM sizes (skipped without internet)
[ "${HAS_SIZES:-1}" = 1 ] && { "$(dirname "$0")/catalog-sizes.sh" || true; }
echo "Ana sayfa kuruldu / homepage installed: http://box.lan/home"
echo "Geri almak için / to restore: sudo cp $DST/index.html.iiab-original $DST/index.html"
