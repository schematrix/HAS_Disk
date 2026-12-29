#!/usr/bin/env bash
# Kutuya aynı anda birçok kişi bağlanmış gibi istek atar, yanıt sürelerini ve hataları tablo halinde yazar.
# Sends requests as if many people were using the box at once, then prints response times and errors.
# Kutuda değil, hotspot'a bağlı bir bilgisayarda çalıştır. / Run it on a computer joined to the hotspot, not on the box.
#
# Kullanım / usage:  ./scripts/load-test.sh [kişi sayıları / client counts ...]     (varsayılan / default: 5 10 20)
# Ortam / environment:  BASE=http://box.lan  SECS=30 (her tur / per round)  QUERY=su (arama kelimesi / search word)
set -uo pipefail

BASE="${BASE:-http://box.lan}"
SECS="${SECS:-30}"
QUERY="${QUERY:-su}"
counts=("$@")
[ "${#counts[@]}" -gt 0 ] || counts=(5 10 20)
for n in "${counts[@]}"; do
  [[ "$n" =~ ^[1-9][0-9]*$ ]] || { echo "Kullanım / usage: $0 [kişi sayıları / client counts ...]" >&2; exit 2; }
done
command -v curl >/dev/null || { echo "curl bulunamadı / not found" >&2; exit 1; }

# Bir ziyaretçinin açacağı sayfalar / the pages a visitor would open
urls=("$BASE/home/" "$BASE/home/acil.html" "$BASE/kiwix/" "$BASE/kiwix/search?books.filter.lang=tur&pattern=$QUERY")
curl -fsS -m 10 -o /dev/null "${urls[0]}" || { echo "!! Kutuya ulaşılamadı / cannot reach the box: ${urls[0]}" >&2; exit 1; }

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

client(){
  local end=$((SECONDS + SECS)) i=$1
  while [ "$SECONDS" -lt "$end" ]; do
    curl -s -m 15 -o /dev/null -w '%{http_code} %{time_total}\n' "${urls[i++ % ${#urls[@]}]}"
    sleep 1
  done
}

printf '%-8s %-8s %-8s %-12s %-12s\n' "kişi" "istek" "hata" "ortanca sn" "%95 sn"
printf '%-8s %-8s %-8s %-12s %-12s\n' "clients" "requests" "errors" "median s" "p95 s"
for n in "${counts[@]}"; do
  for ((c = 0; c < n; c++)); do client "$c" > "$tmp/$n.$c" & done
  wait
  cat "$tmp/$n".* | sort -k2 -n | awk -v n="$n" '
    { t[NR] = $2; if ($1 !~ /^[23]/) err++ }
    END {
      if (!NR) { print n, 0, 0, "-", "-"; exit }
      p = int(NR * 0.95); if (p < 1) p = 1
      printf "%-8s %-8s %-8s %-12.3f %-12.3f\n", n, NR, err + 0, t[int((NR + 1) / 2)], t[p]
    }'
done
