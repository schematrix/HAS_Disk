#!/usr/bin/env bash
# Cihazdaki servisleri ana sayfanın ve yönetim panelinin okuduğu services.json'a yazar.
# Writes the services on this device to services.json, read by the homepage and the admin panel.
#
# Modüler: her servis scripts/services.d/<ad>.sh dosyasıdır. Yeni servis = yeni dosya.
# Modular: each service is a file scripts/services.d/<name>.sh. A new service is a new file.
# Modül şunları tanımlar / a module defines:
#   label_tr, label_en   görünen ad / display name
#   url                  servisin adresi / the service's address
#   check()              kuruluysa 0 döner / returns 0 when installed
#   size()               isteğe bağlı: kuruluysa diskteki bayt / optional: bytes on disk when installed
#   typical              isteğe bağlı: kurulu değilken gösterilen yaklaşık bayt / optional: approximate bytes shown when not installed
# install-homepage.sh çağırır; Pi'de ve Docker'da aynı betik. / Called by install-homepage.sh; same script on the Pi and in Docker.
#
# Ortam / environment:  WEB=/library/www/html
set -uo pipefail

WEB="${WEB:-/library/www/html}"
OUT="$WEB/home/services.json"
DIR="$(cd "$(dirname "$0")" && pwd)/services.d"

# Modüllerin kullanabileceği yardımcı / helper for modules
active(){ command -v systemctl >/dev/null && systemctl is-active --quiet "$1"; }
json(){ local s=${1//\/\\}; printf '"%s"' "${s//\"/\\\"}"; }

items=""
summary=""
for mod in "$DIR"/*.sh; do
  [ -f "$mod" ] || continue
  name=$(basename "$mod" .sh)
  # Her modül kendi alt kabuğunda; biri bozuksa diğerleri etkilenmez.
  # Each module runs in its own subshell; a broken one does not affect the others.
  line=$(
    label_tr="$name"; label_en="$name"; url=""; typical=""
    check(){ return 1; }
    size(){ :; }
    # shellcheck source=/dev/null
    . "$mod"
    if check >/dev/null 2>&1; then installed=true; else installed=false; fi
    # İsteğe bağlı size(): kuruluysa diskteki bayt / optional size(): bytes on disk when installed
    bytes=""
    if [ "$installed" = true ]; then bytes=$(size 2>/dev/null | tr -dc '0-9'); fi
    # typical: kurulu değilken gösterilecek, belgeden alınmış yaklaşık boyut / approximate size from the docs, shown when not installed
    extra="${bytes:+,\"bytes\":$bytes}"
    if [ "$installed" = false ] && [ -n "${typical:-}" ]; then extra=",\"typical\":${typical//[!0-9]/}"; fi
    printf '%s:{"installed":%s,"url":%s,"label":{"tr":%s,"en":%s}%s}' \
      "$(json "$name")" "$installed" "$(json "$url")" "$(json "$label_tr")" "$(json "$label_en")" "$extra"
  ) || continue
  items+="${items:+,}$line"
  case "$line" in *'"installed":true'*) summary+=" $name=var/yes";; *) summary+=" $name=yok/no";; esac
done

mkdir -p "$WEB/home"
printf '{"checked":"%s","services":{%s}}\n' "$(date -Is)" "$items" > "$OUT.tmp"
chmod 644 "$OUT.tmp" && mv "$OUT.tmp" "$OUT"
echo "Servisler / services:$summary"
