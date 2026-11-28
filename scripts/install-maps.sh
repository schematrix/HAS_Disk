#!/usr/bin/env bash
# Türkiye'nin ayrıntılı haritasını (Full Quality Region) IIAB Maps'e kurar.
# Installs a Full Quality Region (FQR) for Turkey into IIAB Maps.
#
# IIAB'nin kendi bölge aracını (tile-extract.py) kullanır. Kaynak iiab.switnet.org,
# Türkiye'den VPN'siz erişilebilir. Bölge şunları içerir
#   - OpenStreetMap vektör harita, zoom 14'e kadar (sokaklar, binalar, yer adları)
#   - 3D arazi, zoom 10'a kadar
#   - uydu görüntüsü, zoom 13'e kadar
# Uses IIAB's own region tool. Source iiab.switnet.org is reachable from Turkey without a VPN.
#
# Lisanslar / licenses
#   Harita verisi / map data  (c) OpenStreetMap contributors, ODbL 1.0
#   Uydu / satellite  CC BY-NC-SA 4.0 (ticari olmayan kişisel kullanım / non-commercial use only)
#
# Kullanım / usage:  sudo ./scripts/install-maps.sh
# Ortam / environment:  MAPS_REGION=turkey  MAPS_BBOX=25.5,35.7,45.0,42.3
set -uo pipefail
[ "$EUID" -eq 0 ] || { echo "sudo ile çalıştır / run with sudo" >&2; exit 1; }

REGION="${MAPS_REGION:-turkey}"
BBOX="${MAPS_BBOX:-25.5,35.7,45.0,42.3}"   # batı,güney,doğu,kuzey / west,south,east,north
TOOL=/opt/iiab/maps/tile-extract/tile-extract.py
FQR_DIR="/library/www/maps/$REGION.fqr"

[ -x "$TOOL" ] || { echo "IIAB Maps bölge aracı yok / IIAB Maps region tool missing: $TOOL" >&2; exit 1; }

# Varsayılan harita stili "natural" (binaları gösterir, açılışta uydu öne çıkmaz).
# IIAB'nin varsayılanı "hybrid". Kullanıcı menüden istediği stile geçebilir.
# Default map style "natural" (shows buildings). Users can still switch styles.
MAPS_HTML=/library/www/maps/index.html
if [ -f "$MAPS_HTML" ] && grep -q '_mapStyleChoice : STYLE_HYBRID' "$MAPS_HTML"; then
  sed -i 's/_mapStyleChoice : STYLE_HYBRID/_mapStyleChoice : STYLE_NATURAL/' "$MAPS_HTML"
  echo "Varsayılan harita stili natural yapıldı / default map style set to natural"
fi

if [ -f "$FQR_DIR/meta.json" ] && ls "$FQR_DIR"/openstreetmap-openmaptiles.*.pmtiles >/dev/null 2>&1; then
  echo "OK harita zaten kurulu / map already installed: $FQR_DIR"
  exit 0
fi

echo ">> Harita indiriliyor / downloading map: $REGION ($BBOX)"
echo "   Uydu görüntüsü yalnızca ticari olmayan kişisel kullanım içindir (CC BY-NC-SA 4.0)."
echo "   Satellite imagery is for non-commercial personal use only (CC BY-NC-SA 4.0)."
for attempt in 1 2 3; do
  "$TOOL" extract "$REGION" "$BBOX" --yes --progress bar && break
  echo "   tekrar deneniyor / retrying ($attempt)"; sleep 30
done

if [ -f "$FQR_DIR/meta.json" ]; then
  echo "Bitti / done. Harita: http://box.lan/maps"
else
  echo "!! Harita kurulamadı / map install failed" >&2
  exit 1
fi
