#!/usr/bin/env bash
# HAS Fener Kriz Masası'nı kurar ve fenerleri yönetir. Tekrar çalıştırmak güvenlidir.
# Installs the HAS Fener crisis board and manages feners. Safe to re-run.
#
# Kullanım / usage:  sudo ./scripts/fener.sh kur [seri port]
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
APP=/usr/local/lib/has-fener
STATE=/var/lib/has-fener
ENVF=/etc/default/has-fener
KEYDIR=/etc/has-fener
UNIT=/etc/systemd/system/has-fener.service
DROPIN=/etc/systemd/system/has-fener.service.d
MODS=/etc/modules-load.d/has-fener.conf
SNIP=/etc/nginx/conf.d/has-fener-nginx.conf
WEB=/library/www/html/home

die(){ echo "HATA / ERROR: $*" >&2; exit 1; }
need_root(){ [ "$EUID" -eq 0 ] || die "sudo ile çalıştır / run with sudo"; }
usage(){
  cat >&2 <<'USAGE'
Kullanım / usage:  sudo ./scripts/fener.sh <komut / command>
  kur [seri port]           kur ya da güncelle; takılı fener "merkez" olur / install; the plugged fener becomes the gateway
  ekle "Ad" [enlem boylam] [--port P]
                            yeni fener eşle / pair another fener (plug it into a free USB port)
  liste                     fenerleri göster / list feners
  pin                       Kriz Masası için yeni PIN / new board PIN
  csv                       bütün çağrıları CSV olarak yaz / print all calls as CSV
  sil <fener no>            feneri listeden sil / remove a fener from the list
  kapat | ac                servisi durdur, başlat / stop or start the service
  kaldir                    kaldır, kayıtlar kalır / uninstall, records are kept
  yaz <port> <bin klasörü>  fenere yazılım yükle / flash firmware
USAGE
  exit 1
}

# USB seri aygıtları; her aygıt için tek, kalıcı ad. Hiçbiri açılmaz: biri Meshtastic telsizi olabilir.
# USB serial devices, one stable name each. None is ever opened here: one may be a Meshtastic radio.
adaylar(){
  local LC_ALL=C l hedef gorulen=" "
  for l in /dev/serial/by-path/* /dev/ttyUSB* /dev/ttyACM*; do
    [ -e "$l" ] || continue
    hedef=$(readlink -f "$l")
    case "$hedef" in /dev/ttyUSB*|/dev/ttyACM*) ;; *) continue ;; esac
    [[ $gorulen == *" $hedef "* ]] && continue
    gorulen+="$hedef "
    printf '%s\n' "$l"
  done
}

tanit(){   # listedeki portun USB adı, seçmeye yardım için / USB name to help choosing
  local l hedef ad=""
  hedef=$(readlink -f "$1")
  for l in /dev/serial/by-id/*; do
    if [ -e "$l" ] && [ "$(readlink -f "$l")" = "$hedef" ]; then ad=$(basename "$l"); break; fi
  done
  printf '  %s  (%s %s)\n' "$1" "$hedef" "$ad"
}

ayni_aygit(){ [ -n "$1" ] && [ -n "$2" ] && [ -e "$1" ] && [ -e "$2" ] && [ "$(readlink -f "$1")" = "$(readlink -f "$2")" ]; }

# $1: verilen port ya da boş, $2: otomatik seçimde atlanacak port / port to skip when choosing
port_sec(){
  local verilen="$1" atla="${2:-}" a liste=()
  if [ -n "$verilen" ]; then
    [ -c "$verilen" ] || die "$verilen bir seri port değil / is not a serial port"
    while read -r a; do
      if ayni_aygit "$a" "$verilen"; then verilen="$a"; break; fi   # kalıcı ada çevir / prefer by-path
    done < <(adaylar)
  else
    while read -r a; do
      ayni_aygit "$a" "$atla" || liste+=("$a")
    done < <(adaylar)
    [ "${#liste[@]}" -gt 0 ] || die "USB'de fener bulunamadı; veri taşıyan bir kabloyla boş bir porta tak / no USB serial device found"
    if [ "${#liste[@]}" -gt 1 ]; then
      echo "Birden çok USB seri aygıt var / several USB serial devices:" >&2
      for a in "${liste[@]}"; do tanit "$a" >&2; done
      die "hangisi fener? portu komuta yaz / say which one is the fener"
    fi
    verilen="${liste[0]}"
  fi
  [[ $verilen =~ ^/dev/[A-Za-z0-9_.:/+-]+$ ]] || die "port adı beklenmedik / unexpected port name: $verilen"
  printf '%s\n' "$verilen"
}

ayarli_port(){ [ ! -f "$ENVF" ] || sed -n 's/^FENER_SERI="\(.*\)"$/\1/p' "$ENVF"; }

port_yaz(){
  printf 'FENER_SERI="%s"\n' "$1" >"$ENVF.tmp"
  chmod 644 "$ENVF.tmp"
  mv "$ENVF.tmp" "$ENVF"
}

# Ayarı yerine koyar; nginx -t geçmezse eskisine döner, kutunun web sunucusu bozulmaz.
# Installs the snippet; if nginx -t fails the previous state is restored, so the web server never breaks.
install_snippet(){
  local old=""
  if [ -f "$SNIP" ]; then
    old=$(mktemp)   # conf.d dışında: nginx oradaki her dosyayı okur / outside conf.d: nginx reads every file there
    cp -p "$SNIP" "$old"
  fi
  install -m 644 "$REPO/fener/kutu/has-fener-nginx.conf" "$SNIP"
  if ! nginx -t; then
    if [ -n "$old" ]; then mv "$old" "$SNIP"; else rm -f "$SNIP"; fi
    die "nginx -t başarısız, nginx ayarı eski haline döndürüldü / nginx -t failed, nginx config restored"
  fi
  [ -z "$old" ] || rm -f "$old"
}

basla_ve_bekle(){
  local out _
  systemctl reset-failed has-fener.service 2>/dev/null || true
  systemctl restart has-fener.service
  for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
    if out=$(curl -fsS --noproxy '*' --max-time 3 http://127.0.0.1:8098/fener/api/durum 2>/dev/null) \
       && [[ $out == *'"surum"'* ]]; then return 0; fi
    sleep 1
  done
  die "servis yanıt vermiyor / service does not answer: sudo journalctl -u has-fener -n 30"
}

# fener.py'yi kayıtların üzerinde çalıştırır / runs fener.py on the stored records.
fener_cli(){
  local dir rc=0
  [ -f "$APP/fener.py" ] || die "kurulu değil / not installed: sudo ./scripts/fener.sh kur"
  [ -f "$STATE/fener.db" ] || die "kayıt yok / no database yet: sudo ./scripts/fener.sh kur"
  dir=$(readlink -f "$STATE")
  STATE_DIRECTORY="$dir" python3 -I -X utf8 "$APP/fener.py" "$@" || rc=$?
  # root'un açtığı WAL dosyaları servisin geçici kullanıcısında kalmalı, yoksa servis yazamaz.
  # WAL files opened by root must stay owned by the service's dynamic user, or it cannot write.
  chown -R --reference="$dir" "$dir"
  return "$rc"
}

kur(){
  local c f port sinif
  for c in nginx python3 curl systemctl; do
    command -v "$c" >/dev/null || die "$c yok / not found. Önce Internet-in-a-Box'ı kur / install Internet-in-a-Box first"
  done
  [ -d "$WEB" ] || die "$WEB yok. Önce Internet-in-a-Box'ı kur / install Internet-in-a-Box first"
  getent group dialout >/dev/null || die "dialout grubu yok / group missing"
  for f in fener/kutu/fener.py fener/kutu/has-fener.service fener/kutu/has-fener-nginx.conf www/home/masa.html; do
    [ -f "$REPO/$f" ] || die "$f bulunamadı / missing from the repo"
  done
  # Port bir şey kurulmadan seçilir / choose the port before changing anything
  port="${1:-}"
  if [ -z "$port" ]; then   # önceki kurulumun portu hâlâ oradaysa o / keep the configured one if present
    port=$(ayarli_port)
    [ -c "$port" ] || port=""
  fi
  port=$(port_sec "$port")
  case "$(readlink -f "$port")" in
    /dev/ttyUSB*) sinif=ttyUSB ;;
    /dev/ttyACM*) sinif=ttyACM ;;
    *) die "$port bir USB seri port değil / is not a USB serial port" ;;
  esac

  # Repo genelde 0700 ev klasöründe, servisin kullanıcısı oradan okuyamaz.
  # The repo usually sits in a 0700 home directory the service user cannot read.
  install -d -m 755 "$APP"
  install -m 644 "$REPO/fener/kutu/fener.py" "$APP/fener.py"
  install -d -m 700 "$KEYDIR"
  # Kayıtlar gitmişse fener numaraları 1'den başlar. Eski anahtarla aynı numara iki kez kullanılırsa telsiz
  # şifrelemesi zayıflar: yeni anahtar üret (o kayıtlarla eşlenmiş fenerler zaten yeniden eşlenmeli).
  # Without the database, fener numbers restart at 1. Reusing a number under the old key would weaken the
  # radio encryption, so make a new key (feners paired from that database need pairing again anyway).
  if [ -f "$KEYDIR/anahtar" ] && [ ! -f "$STATE/fener.db" ] && [ ! -f /var/lib/private/has-fener/fener.db ]; then
    rm -f "$KEYDIR/anahtar"
    echo "Kayıtlar yok, ağ anahtarı yenileniyor: bütün fenerleri yeniden eşle / no database, new network key: pair all feners again"
  fi
  python3 -I -X utf8 "$APP/fener.py" anahtar   # yalnız root okur / readable by root only

  # Sürücü açılışta yüklü olmalı, yoksa fener sonradan takılınca systemd'nin aygıt izni işlemez.
  # The driver must be loaded at boot, or systemd's device rule misses a fener plugged in later.
  printf 'usbserial\ncdc_acm\n' >"$MODS"
  modprobe -a usbserial cdc_acm 2>/dev/null || true

  install_snippet
  install -m 644 "$REPO/fener/kutu/has-fener.service" "$UNIT"
  install -d -m 755 "$DROPIN"
  printf '[Service]\nDeviceAllow=char-%s rw\n' "$sinif" >"$DROPIN/port.conf"
  systemctl daemon-reload
  systemctl enable has-fener.service >/dev/null

  # Kayıt klasörünü servisin kendisi yaratsın (doğru sahiple) / let the service create its own state
  if [ ! -f "$STATE/fener.db" ]; then
    port_yaz ""
    basla_ve_bekle
  fi
  systemctl stop has-fener.service      # portu bıraksın / release the port
  if ! fener_cli ekle --merkez --port "$port"; then
    systemctl start has-fener.service || true
    die "merkez fener eşlenemedi. Fener takılı ve yazılımı yüklü mü? / gateway pairing failed. Is it plugged in and flashed?"
  fi
  port_yaz "$port"
  install -m 644 "$REPO/www/home/masa.html" "$WEB/masa.html"
  basla_ve_bekle
  systemctl reload nginx
  curl -fsS --noproxy '*' --max-time 5 http://localhost/fener/api/durum >/dev/null \
    || echo "Uyarı / warning: nginx üzerinden yanıt yok / no answer through nginx" >&2

  echo
  echo "HAS Fener kuruldu / installed.  Kriz Masası: http://box.lan/home/masa.html"
  echo "Merkez fener portu / gateway port: $port"
  fener_cli pin --yoksa   # en son: bir kez gösterilir, hata araya girip kaybettirmesin / last, shown once
}

ekle(){
  local port="" ana args=() rc=0
  while [ $# -gt 0 ]; do
    case "$1" in
      --port) [ $# -ge 2 ] || usage; port="$2"; shift 2 ;;
      *) args+=("$1"); shift ;;
    esac
  done
  [ "${#args[@]}" -eq 1 ] || [ "${#args[@]}" -eq 3 ] \
    || die 'ekle "Ad" [enlem boylam]  (adı tırnak içinde yaz / quote the name)'
  ana=$(ayarli_port)
  port=$(port_sec "$port" "$ana")
  # Merkezin portundaysa servis portu bırakmalı / the service must release its own port
  if ayni_aygit "$port" "$ana" && systemctl is-active --quiet has-fener.service; then
    trap 'systemctl start has-fener.service' EXIT
    systemctl stop has-fener.service
  fi
  echo "Port: $port"
  fener_cli ekle "${args[@]}" --port "$port" || rc=$?
  return "$rc"
}

yaz(){
  local port dir arac
  dir="$2"
  [ -d "$dir" ] || die "$dir klasör değil / is not a directory"
  if command -v esptool >/dev/null; then arac=(esptool)
  elif command -v esptool.py >/dev/null; then arac=(esptool.py)
  elif python3 -c 'import esptool' 2>/dev/null; then arac=(python3 -m esptool)
  else
    die "esptool yok. İnternet varken: sudo apt install esptool  (ya da: pipx install esptool) / esptool is not installed"
  fi
  port=$(port_sec "$1")
  if [ -f "$dir/flash_args" ]; then :                      # idf.py derleme klasörü / build directory
  elif [ -f "$dir/bootloader.bin" ] && [ -f "$dir/partition-table.bin" ] && [ -f "$dir/fener.bin" ]; then :
  else die "$dir içinde flash_args ya da bootloader.bin + partition-table.bin + fener.bin yok / no firmware there"
  fi
  if ayni_aygit "$port" "$(ayarli_port)" && systemctl is-active --quiet has-fener.service; then
    trap 'systemctl start has-fener.service' EXIT
    systemctl stop has-fener.service
  fi
  arac+=(--chip esp32s3 -p "$port" -b 460800 --before default_reset --after hard_reset write_flash)
  if [ -f "$dir/flash_args" ]; then (cd "$dir" && "${arac[@]}" @flash_args)
  else (cd "$dir" && "${arac[@]}" 0x0 bootloader.bin 0x8000 partition-table.bin 0x20000 fener.bin)
  fi
  echo "Yazılım yüklendi / flashed. Şimdi / next: sudo ./scripts/fener.sh ekle \"Ad\" --port $port"
}

kaldir(){
  systemctl disable --now has-fener.service >/dev/null 2>&1 || true
  rm -f "$UNIT" "$DROPIN/port.conf" "$SNIP" "$MODS" "$WEB/masa.html"
  [ ! -d "$DROPIN" ] || rmdir "$DROPIN" 2>/dev/null || true
  rm -rf "$APP"
  systemctl daemon-reload
  if nginx -t; then systemctl reload nginx
  else echo "Uyarı / warning: nginx -t başarısız, nginx yeniden yüklenmedi / failed, nginx not reloaded" >&2
  fi
  echo "HAS Fener kaldırıldı / removed."
  echo "Çağrı kayıtları ve ağ anahtarı duruyor / records and network key are kept: /var/lib/private/has-fener $KEYDIR"
  echo "Onları da silmek için (fenerler yeniden eşlenmeli) / to delete them too (feners need pairing again):"
  echo "  sudo rm -rf /var/lib/private/has-fener $STATE $KEYDIR $ENVF"
}

cmd="${1:-}"
[ $# -eq 0 ] || shift
case "$cmd" in
  kur)    [ $# -le 1 ] || usage
          need_root; kur "$@" ;;
  ekle)   [ $# -ge 1 ] || usage
          need_root; ekle "$@" ;;
  liste)  need_root; fener_cli liste ;;
  pin)    need_root; fener_cli pin ;;
  csv)    need_root; fener_cli csv ;;
  sil)    [ $# -eq 1 ] || usage
          need_root; fener_cli sil "$1" ;;
  kapat)  need_root; systemctl disable --now has-fener.service
          echo "Kriz Masası kapatıldı: çağrılar kutuya ULAŞMAZ, fenerlerde bekler / stopped: calls wait on the feners" ;;
  ac)     need_root; systemctl enable --now has-fener.service
          echo "Kriz Masası açıldı / started" ;;
  kaldir) need_root; kaldir ;;
  yaz)    [ $# -eq 2 ] || usage
          need_root; yaz "$@" ;;
  *)      usage ;;
esac
