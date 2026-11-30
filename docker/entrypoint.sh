#!/usr/bin/env bash
# Konteyner başlangıcı: Kiwix kütüphanesini hazırlar, kiwix-serve ve nginx'i root olmayan "has" kullanıcısıyla başlatır.
# Container start: prepares the Kiwix library, starts kiwix-serve and nginx as the non-root "has" user.
set -euo pipefail

# Dizin düzeni Pi/IIAB kurulumuyla aynı: içerik /library/zims, web /library/www/html.
# Aynı betikler (install-homepage.sh, download-content.sh, ...) iki kurulumda da değişmeden çalışır.
# Same layout as the Pi/IIAB install: content in /library/zims, web root /library/www/html.
# The same scripts (install-homepage.sh, download-content.sh, ...) run unchanged on both.
LIB=/library/zims/library.xml
mkdir -p /library/zims/content /library/www/html/home
# Ana sayfa her açılışta imajdaki sürümle güncellenir (Pi'de install-homepage.sh'yi elle çalıştırmakla aynı).
# The homepage is refreshed from the image on every start (same as running install-homepage.sh on the Pi).
# HAS_GZIP=1: sayfaların .gz kopyaları (nginx gzip_static) / .gz copies of the pages (nginx gzip_static)
HAS_GZIP=1 HAS_SIZES=0 /opt/has/scripts/install-homepage.sh >/dev/null  # boyutlar arka planda / sizes in the background
# Disk sağlığı (dolu, salt okunur, dosya sistemi hatası) ana sayfadaki uyarı için disk.json'a; Pi'deki
# has-disk-health.timer gibi açılışta ve 6 saatte bir. / Disk health (full, read-only, filesystem errors) goes to
# disk.json for the homepage warning; at start and every 6 hours, like has-disk-health.timer on the Pi.
# Kesin ZIM boyutları da (Kiwix kataloğu, internet varsa) / the exact ZIM sizes too (Kiwix catalog, when online)
( while :; do /opt/has/scripts/disk-health.sh >/dev/null 2>&1; /opt/has/scripts/catalog-sizes.sh >/dev/null 2>&1; sleep 21600; done ) &
# Kütüphane yoksa var olan ZIM'lerden oluştur (ilk açılış ya da elle kopyalanmış ZIM'ler).
# Build the library from existing ZIMs if it is missing (first start or ZIMs copied by hand).
[ -s "$LIB" ] || kiwix-library

# --monitorLibrary: download-content.sh kütüphaneyi yenileyince kiwix-serve yeniden başlatmadan görür.
# --monitorLibrary: kiwix-serve picks up the library rebuilt by download-content.sh without a restart.
su-exec has kiwix-serve --library --monitorLibrary --address=127.0.0.1 --port=8081 \
  --urlRootLocation=/kiwix "$LIB" &
# nginx işçileri: çekirdek sayısı, en çok 4; NGINX_WORKERS ile değiştirilebilir / workers: cores, at most 4; NGINX_WORKERS overrides
workers=${NGINX_WORKERS:-$(nproc 2>/dev/null || echo 1)}
[ -z "${NGINX_WORKERS:-}" ] && [ "$workers" -gt 4 ] && workers=4
su-exec has nginx -e stderr -g "daemon off; worker_processes $workers;" &
# Yönetim paneli root çalışır, çünkü indirme betiği root ister; yalnız 127.0.0.1'de, nginx arkasında dinler.
# The admin panel runs as root because the download script requires it; it only listens on 127.0.0.1 behind nginx.
# Panel durursa yalnız panel yeniden başlatılır; ana sayfa ve Kiwix açık kalır (afette içerik paneldan önemli).
# If the panel stops only the panel is restarted; the homepage and Kiwix stay up (content matters more than the panel).
(
  while :; do
    rc=0
    HAS_REPO=/opt/has has-admin || rc=$?
    echo "has-admin durdu (çıkış $rc), 10 sn sonra yeniden / has-admin stopped (exit $rc), restarting in 10 s" >&2
    sleep 10
  done
) &

# kiwix-serve ya da nginx durursa konteyner de durur, Docker yeniden başlatır (restart: unless-stopped).
# If kiwix-serve or nginx stops, the container stops and Docker restarts it (restart: unless-stopped).
set +e
wait -n
status=$?
mapfile -t pids < <(jobs -p)
kill "${pids[@]}" 2>/dev/null
exit "$status"
