#!/usr/bin/env bash
# İmaj testi: konteyneri compose.yaml'daki güvenlik ayarlarıyla açar; ana sayfa, Kiwix, yönetim paneli,
# kalıcılık ve güvenlik ayarlarını dener. CI'da ve yerelde aynı betik.
# Image test: starts the container with the same hardening as compose.yaml and checks the homepage, Kiwix,
# the admin panel, persistence and the security settings. The same script runs in CI and locally.
#
# Kullanım / usage:
#   docker/test.sh IMAGE [--platform linux/arm64] [--download]
#     --platform   imajın mimarisi (QEMU ile) / image platform (via QEMU)
#     --download   panelden gerçek bir ZIM indirir (~15 MB, internet ister) / downloads a real ZIM via the panel (~15 MB, needs internet)
#
# Ortam / environment: HAS_TEST_PORT (18090), HAS_TEST_TIMEOUT (240 sn / s, QEMU için uzun / long for QEMU),
#                      HAS_TEST_LOGS (konteyner kayıtlarının kopyası / copy of the container log)
#
# Not: '| grep -q' kullanılmaz. pipefail altında grep erken çıkınca soldaki komut SIGPIPE alır ve kontrol yanlış
# düşer (yavaş QEMU'da görüldü); çıktı önce değişkene alınır.
# Note: no '| grep -q'. Under pipefail, grep exiting early sends SIGPIPE to the left-hand command and the check
# fails falsely (seen under slow QEMU); output is captured into a variable first.
set -uo pipefail
# Windows Git Bash: docker komutlarında konteyner içi yolları çevirme (curl'ün yerel yolları çevrilmeye devam eder).
# Windows Git Bash: do not rewrite container paths for docker (curl's local paths are still converted).
docker() { MSYS_NO_PATHCONV=1 command docker "$@"; }

IMAGE=${1:?kullanım / usage: docker/test.sh IMAGE [--platform P] [--download]}
shift
PLATFORM="" DOWNLOAD=0
while [ $# -gt 0 ]; do
  case "$1" in
    --platform) PLATFORM=$2; shift 2 ;;
    --download) DOWNLOAD=1; shift ;;
    *) echo "bilinmeyen seçenek / unknown option: $1" >&2; exit 2 ;;
  esac
done

REPO=$(cd "$(dirname "$0")/.." && pwd)
PORT=${HAS_TEST_PORT:-18090}
TIMEOUT=${HAS_TEST_TIMEOUT:-240}
NAME=has-test-$$
VOL=has-test-$$
BASE=http://127.0.0.1:$PORT
API=$BASE/admin/api
WORK=$(mktemp -d)
JAR=$WORK/cookies
ADMIN=ci-admin
PASS=ci-password-0001
PASS2=ci-password-0002
ZIM=nhs.uk_en_medicines # content.conf'taki en küçük kayıtlardan / one of the smallest entries in content.conf

passed=0 failed=0
ok() { echo "ok   - $*"; passed=$((passed + 1)); }
bad() { echo "FAIL - $*"; failed=$((failed + 1)); }
check() { local d=$1; shift; if "$@" >/dev/null 2>&1; then ok "$d"; else bad "$d"; fi; }
section() { echo; echo "## $*"; }

cleanup() {
  docker logs "$NAME" >"$WORK/container.log" 2>&1 || true
  if [ "$failed" -gt 0 ]; then
    echo "--- konteyner kayıtları / container logs"; tail -n 80 "$WORK/container.log"
  fi
  if [ -n "${HAS_TEST_LOGS:-}" ]; then cp "$WORK/container.log" "$HAS_TEST_LOGS"; fi
  docker rm -f "$NAME" >/dev/null 2>&1
  docker volume rm "$VOL" >/dev/null 2>&1
  rm -rf "$WORK"
}
trap cleanup EXIT

# req YÖNTEM YOL [JSON] [curl seçenekleri] → STATUS, BODY / req METHOD PATH [JSON] [curl options] → STATUS, BODY
# NOJAR=1 req ...: çerezsiz, başka bir tarayıcı gibi / without cookies, like another browser
# CT=text/plain req ...: gövde türü / body content type
req() {
  local m=$1 p=$2 d=${3-} out
  local jar=(-b "$JAR" -c "$JAR")
  shift $(($# < 3 ? $# : 3))
  if [ "${NOJAR:-0}" = 1 ]; then jar=(); fi
  if [ -n "$d" ]; then
    out=$(curl -s -m 120 -X "$m" "${jar[@]}" -H "Content-Type: ${CT:-application/json}" --data "$d" "$@" -w '\n%{http_code}' "$API$p")
  else
    out=$(curl -s -m 120 -X "$m" "${jar[@]}" "$@" -w '\n%{http_code}' "$API$p")
  fi
  STATUS=${out##*$'\n'} BODY=${out%$'\n'*}
}
# expect AÇIKLAMA DURUM [METİN] / expect DESCRIPTION STATUS [TEXT]
expect() {
  if [ "$STATUS" = "$2" ] && { [ -z "${3-}" ] || [[ $BODY == *"$3"* ]]; }; then ok "$1"
  else bad "$1 (beklenen / expected $2 ${3-}; gelen / got $STATUS $BODY)"; fi
}
code() { curl -s -m 30 -o /dev/null -w '%{http_code}' "$@"; }
location() { curl -s -m 30 -o /dev/null -w '%header{location}' "$1"; }
# has METİN DESEN: grep -E, borusuz / has TEXT PATTERN: grep -E without a pipe
has() { grep -qiE -- "$2" <<<"$1"; }
mode() { docker exec "$NAME" stat -c %a "$1" 2>/dev/null; }
exists() { docker exec "$NAME" test -e "$1"; }

wait_healthy() {
  local s
  for _ in $(seq 1 "$TIMEOUT"); do
    s=$(docker inspect -f '{{.State.Health.Status}}' "$NAME" 2>/dev/null)
    [ "$s" = healthy ] && return 0
    [ "$(docker inspect -f '{{.State.Running}}' "$NAME" 2>/dev/null)" = true ] || return 1
    sleep 1
  done
  return 1
}
# wait_job AD: iş bitene kadar bekler, çıkış kodu JOB_EXIT'te / waits for the job, exit code in JOB_EXIT
wait_job() {
  JOB_EXIT=""
  for _ in $(seq 1 900); do
    req GET /job
    [ "$STATUS" = 200 ] || return 1
    if [[ $BODY == *'"running":false'* ]]; then
      if [[ $BODY == *"\"name\":\"$1\""* ]]; then
        JOB_EXIT=$(sed -n 's/.*"exitCode":\(-\{0,1\}[0-9]*\).*/\1/p' <<<"$BODY")
      fi
      return 0
    fi
    sleep 2
  done
  return 1
}
# Sağlık kontrolü yalnız nginx'e bakar; panel QEMU'da birkaç saniye sonra açılabilir, kurulum kodunu bekle.
# The healthcheck only covers nginx; under QEMU the panel can start a few seconds later, so wait for the code.
setup_code_logged() {
  local logs
  for _ in $(seq 1 "$TIMEOUT"); do
    logs=$(docker logs "$NAME" 2>&1)
    [[ $logs == *'first-run setup code: '* ]] && return 0
    sleep 1
  done
  return 1
}
# Katalogda ZIM görünene / kaybolana kadar bekle / wait until the ZIM appears in / leaves the catalog
catalog_has() {
  local c
  for _ in $(seq 1 30); do
    c=$(curl -s "$BASE/kiwix/catalog/v2/entries?count=-1")
    if [ "$1" = yes ]; then [[ $c == *"$ZIM"* ]] && return 0; else [[ $c != *"$ZIM"* ]] && return 0; fi
    sleep 1
  done
  return 1
}

echo "# imaj / image: $IMAGE ${PLATFORM:+($PLATFORM)}"

# ---------------------------------------------------------------- imaj bilgisi / image metadata
section "imaj / image"
meta=$(docker image inspect "$IMAGE" -f '{{json .Config.Healthcheck}} {{json .Config.ExposedPorts}} {{json .Config.Volumes}} {{json .Config.Entrypoint}}' 2>/dev/null)
check "HEALTHCHECK tanımlı / defined" has "$meta" '^\{"Test":\['
check "8080 portu bildirilmiş / port 8080 exposed" has "$meta" '"8080/tcp"'
check "/library volume" has "$meta" '"/library"'
check "giriş noktası tini / tini entrypoint" has "$meta" 'tini'

docker volume create "$VOL" >/dev/null
run_args=(-d --name "$NAME" -p "127.0.0.1:$PORT:8080" -v "$VOL:/library"
  --read-only --tmpfs /tmp --cap-drop ALL --cap-add SETUID --cap-add SETGID --cap-add DAC_OVERRIDE
  --security-opt no-new-privileges:true --health-interval 3s --health-start-period 3s)
if [ -n "$PLATFORM" ]; then run_args+=(--platform "$PLATFORM"); fi
# Docker 29.4.2'nin varsayılan seccomp profili socketcall'u kapatıyor (moby/profiles#21, 29.4.3'te geri alındı);
# 32 bit x86'da Go ve kiwix-serve ağ çağrılarını onunla yapar. Güvenliği gevşetmek yerine nedeni söyleyip dur.
# Docker 29.4.2's default seccomp profile blocks socketcall (moby/profiles#21, reverted in 29.4.3); on 32-bit x86
# Go and kiwix-serve make their network calls through it. Say why and stop instead of weakening the hardening.
if [ "$PLATFORM" = linux/386 ] && [ "$(docker version -f '{{.Server.Version}}' 2>/dev/null)" = 29.4.2 ]; then
  bad "Docker 29.4.2 linux/386 çalıştıramaz, 29.4.3+ gerekir / cannot run linux/386, needs 29.4.3+ (moby/profiles#21)"
  exit 1
fi
started=$(date +%s)
if ! docker run "${run_args[@]}" "$IMAGE" >/dev/null; then
  bad "konteyner açılmadı / container did not start"; exit 1
fi

# ---------------------------------------------------------------- açılış / start-up
section "açılış / start-up"
if wait_healthy; then ok "sağlık kontrolü / healthcheck: healthy ($(($(date +%s) - started)) sn / s)"; else bad "sağlık kontrolü / healthcheck"; exit 1; fi
ok "mimari / architecture: $(docker exec "$NAME" uname -m)"
check "ilk kurulum kodu kayıtta / setup code in the log" setup_code_logged
kv=$(sed -n 's/^ARG KIWIX_VERSION=//p' "$REPO/docker/Dockerfile" | tr -d '\r')
kiwix_version() { local v; v=$(docker exec "$NAME" kiwix-serve --version 2>&1); [[ -n $kv && $v == *"$kv"* ]]; }
check "kiwix-serve sürümü Dockerfile'daki / version matches the Dockerfile ($kv)" kiwix_version
check "panel verisi klasörü 700 / data directory mode 700" test "$(mode /library/has-admin)" = 700
check "kurulum kodu dosyası 600 / setup code file mode 600" test "$(mode /library/has-admin/setup-code)" = 600
check "kütüphane dosyası var / library.xml exists" exists /library/zims/library.xml

# ---------------------------------------------------------------- ana sayfa ve Kiwix / homepage and Kiwix
section "web"
for p in /home/ /home/acil.html /home/reader.html /home/has.js /home/services.json /home/disk.json "/kiwix/?has=1" "/kiwix/catalog/v2/entries?count=-1" /admin/; do
  c=$(code "$BASE$p")
  if [ "$c" = 200 ]; then ok "GET $p"; else bad "GET $p → $c"; fi
done
check "/ → /home/" test "$(location "$BASE/")" = /home/
# Yönlendirme göreli olmalı: dışarıdaki port içerdekinden farklı olabilir (11-28 hatası).
# Redirects must be relative: the outside port can differ from the inside one (11-28 bug).
check "/home → /home/ (göreli / relative)" test "$(location "$BASE/home")" = /home/
check "/admin → /admin/" test "$(location "$BASE/admin")" = /admin/
check "/kiwix/ → HAS okuyucusu / reader" test "$(location "$BASE/kiwix/")" = "/home/reader.html#library"
check "olmayan sayfa 404 / missing page 404" test "$(code "$BASE/home/yok-boyle-sayfa.html")" = 404
# Web kökü /library/www/html: ZIM'ler ve panel verisi dışarıdan okunamamalı.
# The web root is /library/www/html: ZIMs and panel data must not be readable from outside.
for p in /zims/library.xml /has-admin/users.json /library/has-admin/users.json; do
  check "dışarıdan okunamaz / not served: $p" test "$(code "$BASE$p")" = 404
done
no_traversal() { local b; b=$(curl -s --path-as-is -m 30 "$BASE/home/../../has-admin/users.json"); [[ $b != *'"salt"'* && $b != *'"hash"'* ]]; }
check "yol aşımı yok / no path traversal (../)" no_traversal

s=$(curl -s "$BASE/home/services.json")
check "services.json: kiwix kurulu / installed" has "$s" '"kiwix":\{"installed":true'
check "services.json: has-admin kurulu / installed" has "$s" '"has-admin":\{"installed":true'
check "services.json: maps kurulu değil / not installed" has "$s" '"maps":\{"installed":false'
check "services.json: kolibri kurulu değil / not installed" has "$s" '"kolibri":\{"installed":false'
check "services.json: Türkçe ve İngilizce adlar / TR and EN labels" has "$s" '"label":\{"tr":"[^"]+","en":"[^"]+"\}'
hdr=$(curl -sI "$BASE/home/")
check "nosniff başlığı / header" has "$hdr" '^x-content-type-options: nosniff'
check "Referrer-Policy: no-referrer" has "$hdr" '^referrer-policy: no-referrer'
check "nginx sürümü gizli / version hidden" has "$hdr" '^server: nginx[[:space:]]*$'
check "disk.json: disk sağlığı yazıldı / disk health written" has "$(curl -s "$BASE/home/disk.json")" '"warnings":\['
gz() { local h; h=$(curl -s -o /dev/null -D - -H 'Accept-Encoding: gzip' "$BASE$1"); has "$h" '^content-encoding: gzip'; }
check "gzip: ana sayfa / homepage" gz /home/
check "gzip: has.js" gz /home/has.js
# gzip_static: install-homepage.sh .gz kopyalarını yazar; açılmış hâli sayfanın kendisiyle aynı olmalı (eski kopya kalmamalı).
# gzip_static: install-homepage.sh writes the .gz copies; unpacked they must equal the page itself (no stale copy).
check "gzip_static: .gz kopyası / copy: index.html.gz" exists /library/www/html/home/index.html.gz
gz_same() { local a b; a=$(curl -s "$BASE$1" | sha256sum); b=$(curl -s --compressed "$BASE$1" | sha256sum); [ "$a" = "$b" ]; }
for p in /home/ /home/has.js /home/acil.html /home/reader.html; do
  check "gzip_static: açılınca aynı / unpacks to the same page: $p" gz_same "$p"
done
check "gzip: Vary: Accept-Encoding" has "$(curl -s -o /dev/null -D - -H 'Accept-Encoding: gzip' "$BASE/home/has.js")" '^vary: accept-encoding'
# Kiwix içerik sayfalarının istediği simge: 404 yerine boş cevap (konsolda hata yok) / no 404 for the icon Kiwix pages ask for
check "favicon.ico: 204" test "$(code "$BASE/favicon.ico")" = 204
check "services.json JSON türünde / served as JSON" has "$(curl -sI "$BASE/home/services.json")" '^content-type: application/json'
ahdr=$(curl -sI "$BASE/admin/")
check "panel: X-Frame-Options DENY" has "$ahdr" '^x-frame-options: deny'
check "panel: Cache-Control no-store" has "$ahdr" '^cache-control: no-store'
check "panel: CSP frame-ancestors 'none'" has "$ahdr" "^content-security-policy: .*frame-ancestors 'none'"

# Sayfalar dışarıdan kaynak (betik, stil, yazı tipi) yüklememeli: afette internet yok.
# Pages must not load outside resources (scripts, styles, fonts): there is no internet in a disaster.
for p in /home/ /home/acil.html /home/reader.html /admin/; do
  html=$(curl -s "$BASE$p")
  ext=$(grep -oiE "(src|<link[^>]*href)=[\"']https?://[^\"']*|url\\([\"']?https?://[^)]*|@import" <<<"$html" | head -3)
  if [ -z "$ext" ]; then ok "çevrimdışı, dış kaynak yok / offline, no outside resources: $p"; else bad "dış kaynak / outside resource in $p: $ext"; fi
  # Tema ve metinler ortak betikte / theme and texts come from the shared script
  if [[ $html == *'src="/home/has.js"'* && $html == *'class="theme"'* ]]; then ok "tema seçimi / theme choice: $p"; else bad "tema seçimi yok / no theme choice: $p"; fi
done
hasjs=$(curl -s "$BASE/home/has.js")
check "has.js: tema ve dil / theme and language" has "$hasjs" 'has-theme.*|has-lang'
oku=$(curl -s "$BASE/home/reader.html")
for id in lib book books q random theme frame; do
  if [[ $oku == *"id=\"$id\""* ]]; then ok "okuyucu çubuğu / reader bar: #$id"; else bad "okuyucuda #$id yok / reader lacks #$id"; fi
done
check "ana sayfada TR/EN seçimi / homepage has TR/EN choice" has "$(curl -s "$BASE/home/")" 'data-lang="en"'
check "ana sayfa servis listesini okur / homepage reads services.json" has "$(curl -s "$BASE/home/")" 'services\.json'
check "acil sayfasında 112 / emergency page lists 112" has "$(curl -s "$BASE/home/acil.html")" '112'
# Panelin her hata kodu için Türkçe ve İngilizce metni olmalı (API error_code döner, sayfa çevirir).
# The panel needs Turkish and English text for every error code (the API returns error_code, the page translates).
page=$(curl -s "$BASE/home/has.js") # metinler ortak dosyada / texts live in the shared file
missing=""
for c in $(sed -n '/errorMessages = map/,/^}/p' "$REPO/admin/handlers.go" | grep -o '"[a-z_]*":' | tr -d '":'); do
  n=$(grep -o "$c" <<<"$page" | wc -l)
  [ "$n" -ge 2 ] || missing+=" $c"
done
if [ -z "$missing" ]; then ok "her hata kodunun TR + EN metni var / every error code has TR + EN text"; else bad "çevirisi eksik / untranslated:$missing"; fi

# ---------------------------------------------------------------- ilk kurulum / first-run setup
section "ilk kurulum / first-run setup"
req GET /session; expect "oturum: kurulum bekleniyor / session: setup pending" 200 '"setup":true'
req GET /status; expect "girişsiz durum reddedilir / status needs login" 401 login_required
expect "hata biçimi error_code + message / error format" 401 '"message":"'
req GET /job; expect "girişsiz iş durumu reddedilir / job needs login" 401 login_required
req POST /verify '{}'; expect "girişsiz doğrulama reddedilir / verify needs login" 401 login_required
req POST /download "{\"prefixes\":[\"$ZIM\"]}"; expect "girişsiz indirme reddedilir / download needs login" 401 login_required
req POST /delete '{"file":"x.zim","password":"x"}'; expect "girişsiz silme reddedilir / delete needs login" 401 login_required
req POST /job/stop '{}'; expect "girişsiz durdurma reddedilir / stop needs login" 401 login_required
# Yanlış yöntem 405, bilinmeyen uç 404, 64 KB'tan büyük gövde 413 (nginx) / wrong method 405, unknown endpoint 404, body over 64 KB 413 (nginx)
for p in /delete /download /verify /job/stop; do
  check "GET $p reddedilir / is refused (405)" test "$(code "$API$p")" = 405
done
check "bilinmeyen uç / unknown endpoint 404" test "$(code "$API/yok")" = 404
# Gövde dosyadan: Windows'ta komut satırı 32 KB ile sınırlı / body from a file: the command line is limited to 32 KB on Windows
printf '{"user":"%s"}' "$(head -c 70000 /dev/zero | tr '\0' a)" >"$WORK/big.json"
check "64 KB'tan büyük gövde / body over 64 KB (413)" test "$(code -X POST -H 'Content-Type: application/json' --data-binary @"$WORK/big.json" "$API/login")" = 413
CODE=$(docker logs "$NAME" 2>&1 | sed -n 's/.*first-run setup code: //p' | tail -1 | tr -d '\r')
check "setup-code komutu kayıttakiyle aynı / CLI matches the log" test "$(docker exec "$NAME" has-admin setup-code | tr -d '\r')" = "$CODE"
req POST /setup "{\"code\":\"yanlis\",\"user\":\"$ADMIN\",\"password\":\"$PASS\"}"; expect "yanlış kurulum kodu / wrong setup code" 403 wrong_setup_code
req POST /setup "{\"code\":\"$CODE\",\"user\":\"$ADMIN\",\"password\":\"kisa\"}"; expect "kısa şifre / short password" 400 short_password
req POST /setup "{\"code\":\"$CODE\",\"user\":\"a b/../x\",\"password\":\"$PASS\"}"; expect "geçersiz kullanıcı adı / invalid user name" 400 invalid_name
req POST /setup '{bozuk'; expect "bozuk JSON / broken JSON" 400 bad_request
req POST /setup "{\"code\":\"$CODE\",\"user\":\"$ADMIN\",\"password\":\"$PASS\"}" -D "$WORK/h"; expect "ilk kullanıcı / first user" 200 "\"user\":\"$ADMIN\""
setcookie=$(grep -i '^set-cookie:' "$WORK/h")
check "çerez HttpOnly / cookie HttpOnly" has "$setcookie" 'httponly'
check "çerez SameSite=Strict / cookie SameSite=Strict" has "$setcookie" 'samesite=strict'
check "çerez yolu /admin, 12 sa / cookie path /admin, 12 h" has "$setcookie" 'path=/admin.*max-age=43200|max-age=43200.*path=/admin'
check "kurulum kodu dosyası silindi / setup code file removed" test "$(docker exec "$NAME" sh -c 'test -e /library/has-admin/setup-code && echo var || echo yok')" = yok
req POST /setup "{\"code\":\"$CODE\",\"user\":\"x2\",\"password\":\"$PASS\"}"; expect "ikinci kurulum reddedilir / setup only once" 409 setup_done
req GET /session; expect "oturum açık / logged in" 200 "\"user\":\"$ADMIN\""
req GET /status; expect "durum / status" 200 '"content":['
st=$BODY
check "durum: disk boyutu / status: disk size" has "$st" '"disk":\{"free":[1-9][0-9]*,"total":[1-9]'
check "durum: servisler / status: services" has "$st" '"services":\{"checked"'
nconf=$(grep -cvE '^[[:space:]]*(#|$)' "$REPO/config/content.conf")
check "durum: content.conf'un tüm satırları / every content.conf entry ($nconf)" test "$(grep -o '"prefix":' <<<"$st" | wc -l)" = "$nconf"
check "durum: içerikte dil kodu / status: language per item (tr)" has "$st" '"prefix":"wikipedia_tr_all_maxi"[^}]*"lang":"tr"'
check "durum: içerikte dil kodu / status: language per item (en)" has "$st" '"prefix":"zimgit-water_en"[^}]*"lang":"en"'
check "users.json izni 600 / mode 600" test "$(mode /library/has-admin/users.json)" = 600
check "sessions.json izni 600 / mode 600" test "$(mode /library/has-admin/sessions.json)" = 600
no_plain_password() { local u; u=$(docker exec "$NAME" cat /library/has-admin/users.json); [[ $u != *"$PASS"* ]]; }
check "şifre düz metin saklanmaz / password not stored in plain text" no_plain_password
cookie_value=$(awk '$6 == "has_admin" {print $7}' "$JAR" | tail -1)
no_plain_cookie() { local s; s=$(docker exec "$NAME" cat /library/has-admin/sessions.json); [[ -n $cookie_value && $s != *"$cookie_value"* ]]; }
check "oturum dosyasında çerez değil özeti var / sessions.json holds a hash, not the cookie" no_plain_cookie

# ---------------------------------------------------------------- CSRF ve girdi / CSRF and input
section "CSRF ve girdi / CSRF and input"
CT=text/plain req POST /login "{\"user\":\"$ADMIN\",\"password\":\"$PASS\"}"; expect "JSON olmayan istek / non-JSON body" 415 json_required
CT=application/x-www-form-urlencoded req POST /login "user=$ADMIN&password=$PASS"; expect "form gövdesi / form body" 415 json_required
req POST /login "{\"user\":\"$ADMIN\",\"password\":\"$PASS\"}" -H 'Sec-Fetch-Site: cross-site' -H 'Origin: http://evil.example'; expect "başka siteden istek / cross-site request" 403 cross_origin
# Tarayıcı kutuya başka ad/portla gelir (box.lan, yönlendirilmiş port): kabul edilmeli (11-28 hatası).
# The browser reaches the box by another name/port (box.lan, forwarded port): must be accepted (11-28 bug).
req POST /login "{\"user\":\"$ADMIN\",\"password\":\"$PASS\"}" -H 'Sec-Fetch-Site: same-origin' -H 'Origin: http://box.lan:8888'; expect "aynı site, başka ad/port / same-origin via another name and port" 200 "\"user\":\"$ADMIN\""
no_cors() { local h; h=$(curl -s -m 30 -D - -o /dev/null -X OPTIONS -H 'Origin: http://evil.example' -H 'Access-Control-Request-Method: POST' "$API/login"); ! has "$h" '^access-control-allow-origin'; }
check "CORS izni yok / no CORS allowance" no_cors
req GET /login; expect "GET ile giriş yok / no login via GET" 405
NOJAR=1 req POST /login "{\"user\":\"$ADMIN\",\"password\":\"yanlis-sifre-00\"}"; expect "yanlış şifre / wrong password" 401 wrong_login
NOJAR=1 req POST /login "{\"user\":\"olmayan\",\"password\":\"$PASS\"}"; expect "olmayan kullanıcıda aynı hata / unknown user, same error" 401 wrong_login
NOJAR=1 req GET /session -H 'Cookie: has_admin=uydurma'; expect "uydurma çerez geçmez / forged cookie rejected" 200 '"user":""'
req POST /download '{"prefixes":[]}'; expect "boş seçim / empty selection" 400 choose_content
req POST /download '{"prefixes":["../../etc/passwd"]}'; expect "listede olmayan içerik / not in content.conf" 400 not_in_list
req POST /download "{\"prefixes\":[\"$ZIM\",\"uydurma\"]}"; expect "bir yanlış öğe hepsini reddeder / one unknown entry rejects all" 400 not_in_list
req POST /delete "{\"file\":\"../users.json\",\"password\":\"$PASS\"}"; expect "geçersiz dosya adı / invalid file name" 400 invalid_file
req POST /delete "{\"file\":\"../../has-admin/x.zim\",\"password\":\"$PASS\"}"; expect "yol içeren .zim / .zim with a path" 400 invalid_file
req POST /delete '{"file":"yok.zim","password":"yanlis-sifre-00"}'; expect "silmede yanlış şifre / wrong password on delete" 403 wrong_password
req POST /delete '{"file":"yok.zim","password":""}'; expect "silmede boş şifre / empty password on delete" 403 wrong_password
req POST /delete "{\"file\":\"yok.zim\",\"password\":\"$PASS\"}"; expect "olmayan dosya / missing file" 404 file_not_found
req POST /verify '{"files":[]}'; expect "seçili doğrulamada boş liste / empty list for selective verify" 400 choose_content
req POST /verify '{"files":["../users.json"]}'; expect "seçili doğrulamada geçersiz ad / invalid name for selective verify" 400 invalid_file
req POST /verify '{"files":["yok.zim"]}'; expect "seçili doğrulamada olmayan dosya / missing file for selective verify" 404 file_not_found

# Boş kütüphanede doğrulama işi çalışır, iş kaydı yalnız root okur.
# A verify job runs on an empty library; the job log is root-only.
req POST /verify '{}'; expect "doğrulama başladı / verify started" 202 started
wait_job verify; check "doğrulama işi bitti / verify job ended" test -n "$JOB_EXIT"
check "iş kaydı 600 / job log mode 600" test "$(mode /library/has-admin/last-job.log)" = 600
req GET /job; expect "iş durumu / job status" 200 '"name":"verify"'

# Katalog bağlantısı .zim de olabilir eski .zim.meta4 de; ikisi de tanınmalı (internet istemez).
# Catalog links may be .zim or the older .zim.meta4; both must be recognised (no internet needed).
catalog_link() {
  local out
  out=$(docker exec "$NAME" sh -c 'd=$(mktemp -d) && cd "$d" &&
    echo "zimit $1 x" >list.conf &&
    echo "<link href=\"https://lb.download.kiwix.org/zim/zimit/$1_2026-12.zim$2\" length=\"12345\" />" >cat.xml &&
    CATALOG_FILE=cat.xml SIZES_OUT=sizes.json bash /opt/has/scripts/catalog-sizes.sh list.conf >/dev/null && cat sizes.json; rm -rf "$d"' sh "$ZIM" "$1")
  [[ $out == *"\"$ZIM\":{\"file\":\"${ZIM}_2026-12.zim\",\"bytes\":12345}"* ]]
}
check "katalogda .zim bağlantısı / .zim link in the catalog" catalog_link ""
check "katalogda eski .zim.meta4 bağlantısı / older .zim.meta4 link" catalog_link .meta4
other_link_ignored() { ! catalog_link .torrent; }
check "başka uzantı alınmaz / other extensions are ignored" other_link_ignored

# ---------------------------------------------------------------- indirme / download
F=""
if [ "$DOWNLOAD" = 1 ]; then
  section "indirme / download"
  req POST /download "{\"prefixes\":[\"$ZIM\"]}"; expect "indirme başladı / download started" 202 started
  req POST /verify '{}'; busy_status=$STATUS busy_body=$BODY
  req GET /job
  if [[ $BODY == *'"running":true'* ]]; then
    STATUS=$busy_status BODY=$busy_body; expect "iş sürerken ikinci iş reddedilir / second job rejected while busy" 409 busy
    # Durdur ve kaldığı yerden sürdür (indirme çok hızlı biterse bu adım atlanır).
    # Stop and resume (skipped when the download finishes too fast).
    req POST /job/stop '{}'; expect "durdur / stop" 200 '"stopped":'
    wait_job download; check "durdurulan iş hata koduyla biter / stopped job ends non-zero (exit $JOB_EXIT)" test "${JOB_EXIT:-0}" != 0
    req POST /download "{\"prefixes\":[\"$ZIM\"]}"; expect "kaldığı yerden / resume" 202 started
  else
    ok "indirme çok hızlı bitti, durdur/sürdür atlandı / download too fast, stop/resume skipped"
  fi
  wait_job download; check "indirme bitti / download finished (exit $JOB_EXIT)" test "$JOB_EXIT" = 0
  req GET /job; expect "iş çıktısı / job output lines" 200 '"lines":["'
  req GET /status; expect "ZIM ve .sha256 diskte / ZIM and .sha256 on disk" 200 '"sha256":true'
  F=$(grep -o "\"name\":\"${ZIM}_[^\"]*\.zim\"" <<<"$BODY" | head -1 | cut -d'"' -f4)
  check "durumda kurulu görünür / shown as installed: $F" has "$BODY" "\"prefix\":\"$ZIM\",\"note\":\"[^\"]*\",\"installed\":\"$F\""
  sha_ok() { docker exec "$NAME" sh -c "cd /library/zims/content && echo \"\$(cat '$F.sha256')  $F\" | sha256sum -c --status"; }
  check "SHA-256 eşleşiyor / SHA-256 matches" sha_ok
  check "Kiwix kataloğunda / in the Kiwix catalog" catalog_has yes
  B=${F%.zim}
  check "kitap açılıyor / book opens: /kiwix/content/$B/" test "$(code -L "$BASE/kiwix/content/$B/")" = 200
  check "Kiwix araması / Kiwix search" test "$(code "$BASE/kiwix/search?content=$B&pattern=pain")" = 200
  check "rastgele sayfa / random page" test "$(code "$BASE/kiwix/random?content=$B")" = 302
  req POST /verify '{}'; expect "doğrulama başladı / verify started" 202 started
  wait_job verify; check "doğrulama / verify (exit $JOB_EXIT)" test "$JOB_EXIT" = 0
  req POST /verify "{\"files\":[\"$F\"]}"; expect "seçili doğrulama başladı / selective verify started" 202 started
  wait_job verify; check "seçili doğrulama / selective verify (exit $JOB_EXIT)" test "$JOB_EXIT" = 0
  req GET /job; expect "seçili doğrulama yalnız o dosyaya bakar / selective verify checks that file" 200 "$F"
fi

# ---------------------------------------------------------------- yeniden başlatma / restart
section "yeniden başlatma / restart"
docker restart "$NAME" >/dev/null
if wait_healthy; then ok "yeniden başlatma / restart: healthy"; else bad "yeniden başlatma / restart"; exit 1; fi
req GET /session; expect "oturum yeniden başlatmada kalır / session survives restart" 200 "\"user\":\"$ADMIN\""
NOJAR=1 req GET /session; expect "kullanıcı kalıcı / user persists" 200 '"setup":false'
check "yeniden başlatmada kurulum kodu yok / no setup code after restart" test "$(docker exec "$NAME" sh -c 'test -e /library/has-admin/setup-code && echo var || echo yok')" = yok
if [ -n "$F" ]; then
  check "içerik yeniden başlatmada kalır / content survives restart" catalog_has yes
  # library.xml silinirse açılışta ZIM'lerden yeniden kurulur (elle kopyalanan ZIM'ler için).
  # If library.xml is gone it is rebuilt from the ZIMs at start (for ZIMs copied by hand).
  docker exec "$NAME" rm -f /library/zims/library.xml
  docker restart "$NAME" >/dev/null
  wait_healthy
  check "kütüphane ZIM'lerden yeniden kuruldu / library rebuilt from the ZIMs" catalog_has yes
  # Seçilenlerden biri yoksa hiçbiri silinmez / if one of the selection is missing, none is deleted
  req POST /delete "{\"files\":[\"$F\",\"yok_2026-01.zim\"],\"password\":\"$PASS\"}"; expect "seçilenlerde olmayan dosya / missing file in the selection" 404 file_not_found
  check "hatalı seçimde dosya kaldı / file kept after the failed request" catalog_has yes
  req POST /delete "{\"files\":[\"$F\"],\"password\":\"$PASS\"}"; expect "seçilenleri şifreyle silme / delete selected with password" 200 removed
  wait_job library
  req GET /status
  # Yalnız diskteki ZIM listesine bakılır; "latest" alanı katalogdaki aynı adı taşıyabilir.
  # Only the ZIM list on disk is checked; the "latest" field may carry the same name from the catalog.
  if [[ $BODY != *"\"name\":\"$F\""* && $BODY != *"\"installed\":\"$F\""* ]]; then ok "silinen dosya listede yok / deleted file gone"; else bad "silinen dosya hâlâ listede / still listed: $F"; fi
  check ".sha256 de silindi / .sha256 removed too" test "$(docker exec "$NAME" sh -c 'ls /library/zims/content | grep -c sha256 || true')" = 0
  check "Kiwix kataloğundan çıktı / removed from the Kiwix catalog" catalog_has no
fi

# ---------------------------------------------------------------- komut satırından şifre / CLI password reset
section "komut satırı / CLI"
reset_out=$(printf '%s\n' "$PASS2" | docker exec -i "$NAME" has-admin reset-password "$ADMIN" --stdin 2>&1)
reset_rc=$?
if [ "$reset_rc" = 0 ] && [[ $reset_out == *'password changed'* ]]; then ok "reset-password --stdin"
else bad "reset-password --stdin (çıkış / exit $reset_rc: $reset_out)"; fi
check "--stdin şifreyi ekrana yazmaz / --stdin does not print the password" test "${reset_out/$PASS2/}" = "$reset_out"
printf 'kisa\n' | docker exec -i "$NAME" has-admin reset-password "$ADMIN" --stdin >/dev/null 2>&1
short_rc=$?
check "CLI kısa şifreyi reddeder / CLI rejects a short password" test "$short_rc" != 0
check "CLI bilinmeyen komutu reddeder / CLI rejects an unknown command" test "$(docker exec "$NAME" has-admin yok-boyle >/dev/null 2>&1; echo $?)" != 0
req GET /session; expect "şifre değişince eski oturum kapanır / old session ends" 200 '"user":""'
NOJAR=1 req POST /login "{\"user\":\"$ADMIN\",\"password\":\"$PASS\"}"; expect "eski şifre geçmez / old password rejected" 401 wrong_login
rand_out=$(docker exec "$NAME" has-admin reset-password "$ADMIN" 2>&1)
RANDPW=$(sed -n 's/.*): \([a-z0-9-]*\)[[:space:]]*$/\1/p' <<<"$rand_out" | head -1)
check "rastgele şifre üretildi / random password printed (${#RANDPW} karakter / chars)" test "${#RANDPW}" -ge 20
NOJAR=1 req POST /login "{\"user\":\"$ADMIN\",\"password\":\"$PASS2\"}"; expect "--stdin şifresi de geçersiz oldu / the --stdin password is replaced" 401 wrong_login
req POST /login "{\"user\":\"$ADMIN\",\"password\":\"$RANDPW\"}"; expect "rastgele şifreyle giriş / login with the random password" 200 "\"user\":\"$ADMIN\""
saved=$(awk '$6 == "has_admin" {print $7}' "$JAR" | tail -1)
req POST /logout '{}'; expect "çıkış / logout" 200 '"ok":true'
req GET /status; expect "çıkıştan sonra durum kapalı / status closed after logout" 401 login_required
NOJAR=1 req GET /status -H "Cookie: has_admin=$saved"; expect "eski çerez sunucuda da geçersiz / old cookie invalid on the server" 401 login_required

# ---------------------------------------------------------------- güvenlik / security
section "güvenlik / security"
ps_out=$(docker exec "$NAME" ps -o user,args)
listen=$(docker exec "$NAME" netstat -ltn 2>/dev/null | awk 'NR>2 {print $4}')
# QEMU altında ps ikinci sütunu {nginx} gösterir; desen bu yüzden başa sabitlenmez.
# Under QEMU ps shows {nginx} in the second column, so the pattern is not anchored.
kiwix_not_root() { awk '$2 ~ /kiwix-serve/ {n++; if ($1 == "root") r++} END {exit !(n > 0 && r == 0)}' <<<"$ps_out"; }
nginx_not_root() { awk '$2 ~ /nginx/ {n++; if ($1 == "root") r++} END {exit !(n > 0 && r == 0)}' <<<"$ps_out"; }
only_8080_outside() {
  awk '/:8080$/ {p++; next} !/^127\.0\.0\.1:[0-9]+$/ {o++} END {exit !(p > 0 && o == 0)}' <<<"$listen"
}
root_fs_read_only() { ! docker exec "$NAME" touch /opt/has/yazilabilir 2>/dev/null; }
no_caps() { local c; c=$(docker exec -u has "$NAME" sh -c 'grep CapEff /proc/self/status'); has "$c" 'CapEff:[[:space:]]+0+$'; }
no_new_privs() { local c; c=$(docker exec "$NAME" sh -c 'grep NoNewPrivs /proc/1/status'); has "$c" 'NoNewPrivs:[[:space:]]+1'; }
check "kiwix-serve root değil / not root" kiwix_not_root
check "nginx süreçleri root değil / nginx not root" nginx_not_root
check "yalnız 8080 dışa açık / only 8080 listens outside ($(echo $listen))" only_8080_outside
check "kök dosya sistemi salt okunur / read-only root fs" root_fs_read_only
check "has kullanıcısında yetki yok / no capabilities for has" no_caps
check "no-new-privileges" no_new_privs

# Panel durursa ana sayfa ve Kiwix açık kalmalı, panel kendiliğinden geri gelmeli.
# If the panel stops, the homepage and Kiwix must stay up and the panel must come back by itself.
docker exec "$NAME" pkill -x has-admin
sleep 2
check "panel durunca ana sayfa açık / homepage up while the panel is down" test "$(code "$BASE/home/")" = 200
check "panel durunca Kiwix açık / Kiwix up while the panel is down" test "$(code "$BASE/kiwix/?has=1")" = 200
back=0
for _ in $(seq 1 60); do
  if [ "$(code "$API/session")" = 200 ]; then back=1; break; fi
  sleep 1
done
check "panel kendiliğinden geri geldi / panel restarted by itself" test "$back" = 1

# Hatalı denemede bekleme (bu adresi bir dakika kilitler, girişli kontrollerden sonra).
# Growing wait after failed attempts (locks this address for a minute, so after the logged-in checks).
for _ in 1 2 3 4 5; do NOJAR=1 req POST /login "{\"user\":\"$ADMIN\",\"password\":\"yanlis-sifre-00\"}"; done
NOJAR=1 req POST /login "{\"user\":\"$ADMIN\",\"password\":\"$RANDPW\"}"; expect "5 hatadan sonra doğru şifre de bekler / even the right password waits after 5 failures" 429 too_many_attempts
expect "bekleme süresi yanıtta / wait time in the response" 429 '"wait":'

# ---------------------------------------------------------------- kaynak ve kapanış / resources and shutdown
section "kaynak ve kapanış / resources and shutdown"
mem=$(docker stats --no-stream --format '{{.MemUsage}}' "$NAME" 2>/dev/null | cut -d/ -f1 | tr -d ' ')
ok "bellek / memory: ${mem:-?}"
t0=$(date +%s)
docker stop -t 20 "$NAME" >/dev/null
took=$(($(date +%s) - t0))
check "düzgün kapanış, 15 sn'den kısa / clean stop under 15 s (${took} sn / s)" test "$took" -lt 15

# ---------------------------------------------------------------- özet / summary
size=$(docker image inspect "$IMAGE" -f '{{.Size}}' 2>/dev/null || echo 0)
versions=$(docker run --rm --entrypoint sh ${PLATFORM:+--platform "$PLATFORM"} "$IMAGE" -c 'kiwix-serve --version 2>&1 | head -1; nginx -v 2>&1; echo "alpine $(cat /etc/alpine-release)"' 2>/dev/null | tr '\n' ' ')
echo
echo "# boyut / size: $((size / 1000000)) MB · bellek / memory: ${mem:-?} · $versions"
echo "# sonuç / result: $passed ok, $failed hata / failed"
if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
  {
    echo "### ${PLATFORM:-local}: $passed ok, $failed failed"
    echo "Image size $((size / 1000000)) MB · memory ${mem:-?} · $versions"
  } >>"$GITHUB_STEP_SUMMARY"
fi
[ "$failed" = 0 ]
