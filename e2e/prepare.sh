#!/usr/bin/env bash
# Tarayıcı testleri için HAS konteynerini açar: kendi Docker ağında, compose.yaml'daki güvenlik ayarlarıyla;
# yönetici hesabını kurar, iki küçük ZIM indirir (bir İngilizce, bir Türkçe) ve testlerin ortamını yazar.
# Starts the HAS container for the browser tests: on its own Docker network with the compose.yaml hardening;
# creates the admin account, downloads two small ZIMs (one English, one Turkish) and writes the test environment.
#
# Kullanım / usage: e2e/prepare.sh IMAGE
# Çıktı / output: e2e/.env (HAS_URL, HAS_USER, HAS_PASS, HAS_BOOKS); CI'da ayrıca $GITHUB_ENV / also $GITHUB_ENV in CI
# Ortam / environment: HAS_E2E_NET (has-e2e), HAS_E2E_NAME (has-e2e-web), HAS_E2E_PORT (18095)
set -euo pipefail
docker() { MSYS_NO_PATHCONV=1 command docker "$@"; }

IMAGE=${1:?kullanım / usage: e2e/prepare.sh IMAGE}
NET=${HAS_E2E_NET:-has-e2e}
NAME=${HAS_E2E_NAME:-has-e2e-web}
PORT=${HAS_E2E_PORT:-18095}
USER_NAME=e2e-admin
PASS=e2e-password-0001
ZIMS='"nhs.uk_en_medicines","wikibooks_tr_all_maxi"' # ~15 MB + ~27 MB
API=http://127.0.0.1:$PORT/admin/api
DIR=$(cd "$(dirname "$0")" && pwd)
JAR=$(mktemp)
trap 'rm -f "$JAR"' EXIT

docker network inspect "$NET" >/dev/null 2>&1 || docker network create "$NET" >/dev/null
docker rm -fv "$NAME" >/dev/null 2>&1 || true
docker run -d --name "$NAME" --network "$NET" -p "127.0.0.1:$PORT:8080" \
  --read-only --tmpfs /tmp --cap-drop ALL --cap-add SETUID --cap-add SETGID --cap-add DAC_OVERRIDE \
  --security-opt no-new-privileges:true "$IMAGE" >/dev/null

code=""
for _ in $(seq 1 120); do
  logs=$(docker logs "$NAME" 2>&1)
  code=$(sed -n 's/.*first-run setup code: //p' <<<"$logs" | tail -1 | tr -d '\r')
  [ -n "$code" ] && curl -fs -o /dev/null "http://127.0.0.1:$PORT/home/" && break
  sleep 1
done
[ -n "$code" ] || { echo "kurulum kodu yok / no setup code" >&2; docker logs "$NAME" >&2; exit 1; }

post() { curl -fsS -b "$JAR" -c "$JAR" -H 'Content-Type: application/json' -d "$2" "$API/$1"; }
post setup "{\"code\":\"$code\",\"user\":\"$USER_NAME\",\"password\":\"$PASS\"}" >/dev/null
post download "{\"prefixes\":[$ZIMS]}" >/dev/null
echo "İndiriliyor / downloading: $ZIMS"
for _ in $(seq 1 300); do
  job=$(curl -fsS -b "$JAR" "$API/job")
  [[ $job == *'"running":false'* ]] && break
  sleep 2
done
[[ $job == *'"exitCode":0'* ]] || { echo "indirme başarısız / download failed: $job" >&2; exit 1; }

status=$(curl -fsS -b "$JAR" "$API/status")
books=$(grep -o '"name":"[^"]*\.zim"' <<<"$status" | cut -d'"' -f4 | sed 's/\.zim$//' | sort -r | paste -sd, -)
[ -n "$books" ] || { echo "kitap yok / no books" >&2; exit 1; }
# Kiwix kataloğu kitapları görene kadar bekle / wait until the Kiwix catalog lists the books
for _ in $(seq 1 30); do
  catalog=$(curl -fsS "http://127.0.0.1:$PORT/kiwix/catalog/v2/entries?count=-1")
  [[ $catalog == *"${books%%,*}"* ]] && break
  sleep 1
done

{
  echo "HAS_URL=http://$NAME:8080"
  echo "HAS_USER=$USER_NAME"
  echo "HAS_PASS=$PASS"
  echo "HAS_BOOKS=$books"
} | tee "$DIR/.env"
if [ -n "${GITHUB_ENV:-}" ]; then cat "$DIR/.env" >>"$GITHUB_ENV"; fi
