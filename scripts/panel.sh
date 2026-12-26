#!/usr/bin/env bash
# Ana sayfadaki "Sistem bilgisi" kutusu için anlık değerleri panel.json'a yazar.
# Writes the live numbers for the homepage's "Sistem bilgisi" box to panel.json.
#
# Kullanım / usage:  sudo ./scripts/panel.sh      (has-panel.timer dakikada bir çalıştırır / runs every minute)
# Ortam / environment:  LIB=/library  WEB=/library/www/html
set -uo pipefail

LIB="${LIB:-/library}"
WEB="${WEB:-/library/www/html}"
OUT="$WEB/home/panel.json"

[ "$EUID" -eq 0 ] || { echo "sudo ile çalıştır / run with sudo" >&2; exit 1; }

# İşlemci: /proc/stat'ın 1 saniye arayla iki okuması / CPU: two /proc/stat readings 1 s apart
cpu_times(){ awk '$1=="cpu"{print $2+$3+$4+$5+$6+$7+$8+$9, $5+$6; exit}' /proc/stat; }
read -r t1 i1 < <(cpu_times); sleep 1; read -r t2 i2 < <(cpu_times)
cpu=0; [ "$t2" -gt "$t1" ] && cpu=$(( 100 - 100 * (i2 - i1) / (t2 - t1) ))

read -r mem_total mem_used < <(awk '$1=="MemTotal:"{t=$2} $1=="MemAvailable:"{a=$2} END{printf "%d %d\n", t/1024, (t-a)/1024}' /proc/meminfo)
read -r disk_total disk_used disk_pct < <(df -BG --output=size,used,pcent "$LIB" | tail -1 | tr -d 'G%')

temp=null
[ -r /sys/class/thermal/thermal_zone0/temp ] && temp=$(( $(cat /sys/class/thermal/thermal_zone0/temp) / 1000 ))

clients=null
if command -v iw >/dev/null; then
  ap=$(iw dev 2>/dev/null | awk '$1=="Interface"{i=$2} $1=="type" && $2=="AP"{print i; exit}')
  [ -n "$ap" ] && clients=$(iw dev "$ap" station dump 2>/dev/null | grep -c '^Station')
fi

down=""
for svc in nginx kiwix-serve hostapd dnsmasq kolibri; do
  systemctl list-unit-files "$svc.service" --no-legend 2>/dev/null | grep -q . || continue
  [ "$(systemctl is-active "$svc" 2>/dev/null)" = active ] || down+="${down:+,}\"$svc\""
done

cat > "$OUT.tmp" <<JSON
{"cpu":$cpu,"mem_used":$mem_used,"mem_total":$mem_total,"disk_used":$disk_used,"disk_total":$disk_total,"disk_pct":$disk_pct,"temp":$temp,"clients":$clients,"up":$(cut -d. -f1 /proc/uptime),"down":[$down]}
JSON
chmod 644 "$OUT.tmp" && mv "$OUT.tmp" "$OUT"
