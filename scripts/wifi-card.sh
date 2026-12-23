#!/usr/bin/env bash
# Kutuya yapıştırılacak tek sayfalık (A4) kartı üretir: Wi-Fi'a katılma ve ana sayfayı açma QR kodları, ikisi de yazıyla.
# Makes a one-page A4 card to stick on the box: QR codes to join the Wi-Fi and open the homepage, both also as text.
#
# Kullanım / usage:  ./scripts/wifi-card.sh [çıktı.html / output.html]   (varsayılan / default: ~/HAS-kart.html)
# Ortam / environment:  HOSTAPD_CONF=/etc/hostapd/hostapd.conf
set -euo pipefail
export LC_ALL=C   # ayar değerleri bayt bayt okunsun / treat config values as raw bytes

CONF="${HOSTAPD_CONF:-/etc/hostapd/hostapd.conf}"
URL=http://box.lan/home

usage(){
  printf 'Kullanım / usage: %s [çıktı.html / output.html]\n' "$0"
  printf 'Varsayılan / default: %s\n' "$HOME/HAS-kart.html"
}
die(){ printf '!! %s\n' "$*" >&2; exit 1; }

if [ "$#" -gt 1 ]; then usage >&2; exit 2; fi
case "${1:-}" in -h|--help) usage; exit 0;; -*) usage >&2; exit 2;; esac
out="${1:-$HOME/HAS-kart.html}"
[[ "$out" = /* ]] || out="$PWD/$out"
[ ! -d "$out" ] || die "Çıktı bir klasör olamaz / output must not be a directory: $out"

command -v qrencode >/dev/null || die "qrencode bulunamadı / not found. Kurulum / install: sudo apt install qrencode"
[ -f "$CONF" ] && [ -r "$CONF" ] || die "Wi-Fi ayarı okunamadı / cannot read hotspot config: $CONF. Kurulum / run: sudo ./install.sh"

# hostapd gibi: anahtar satır başında olmalı, son geçen kazanır / as hostapd: key at line start, last one wins
get(){ sed -n "s/^$1=//p" "$CONF" | tail -n 1; }
ssid=$(get ssid)
pass=$(get wpa_passphrase)
wpa=$(get wpa)
[ -n "$ssid" ] || die "Ağ adı yok / no network name (ssid) in $CONF. Kurulum / run: sudo ./install.sh"

# sed: bash 5.2, ${v//a/b} içindeki & karakterini özel yorumlar / bash 5.2 treats & specially in ${v//a/b}
qr_esc(){ printf '%s' "$1" | sed 's/[\;,:"]/\\&/g'; }
html_esc(){ printf '%s' "$1" | sed 's/&/\&amp;/g; s/</\&lt;/g; s/>/\&gt;/g; s/"/\&quot;/g'; }

# Ağın şifreli olup olmadığını wpa= belirler, şifre satırı değil / wpa= decides whether the network is secured
if [ "${wpa:-0}" != 0 ]; then
  [ -n "$pass" ] || die "Ağ şifreli ama şifre okunamadı / network is secured but there is no wpa_passphrase in $CONF"
  payload="WIFI:T:WPA;S:$(qr_esc "$ssid");P:$(qr_esc "$pass");;"
  pass_html="<p>Şifre / Password</p><p class=\"value\">$(html_esc "$pass")</p>"
else
  payload="WIFI:T:nopass;S:$(qr_esc "$ssid");;"
  pass_html='<p><b>Şifre yok / no password</b></p>'
fi

# Veri stdin'den gider, şifre ps çıktısında görünmez / data goes via stdin so the password stays out of ps
svg(){ printf '%s' "$1" | qrencode -t SVG --inline --svg-path -l M -o -; }
wifi_qr=$(svg "$payload") && url_qr=$(svg "$URL") || die "QR kodu üretilemedi / could not make the QR code"

tmp=$(mktemp "$(dirname "$out")/.HAS-kart.XXXXXX" 2>/dev/null) || die "Yazılamadı / cannot write: $out"
trap 'rm -f "$tmp"' EXIT
cat > "$tmp" <<EOF || die "Yazılamadı / cannot write: $out"
<!doctype html>
<html lang="tr">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>HAS_PrepperDisk :: Wi-Fi kartı / card</title>
<style>
  @page{size:A4;margin:12mm}
  body{max-width:186mm;margin:0 auto;padding:12px;background:#fff;color:#000;font:12pt/1.35 Verdana,Tahoma,Arial,sans-serif}
  h1{margin:0;font-size:24pt;overflow-wrap:anywhere}
  h2{width:100%;margin:0;font-size:15pt}
  p{margin:5px 0}
  section{display:flex;flex-wrap:wrap;align-items:center;gap:12px;border:2px solid #000;padding:10px;margin-top:12px}
  section svg{width:60mm;height:60mm;max-width:100%;margin:0 auto}
  section div{flex:1 1 200px;min-width:0;overflow-wrap:anywhere}
  .value{font:bold 17pt/1.3 Menlo,Consolas,"DejaVu Sans Mono",monospace;font-variant-ligatures:none;white-space:pre-wrap}
  .sos{border-width:5px;display:block;text-align:center}
  @media print{body{max-width:none;padding:0}}
</style>
</head>
<body>
<h1>HAS_PrepperDisk</h1>
<p>Çevrimdışı bilgi arşivi: internet gerekmez<br><span lang="en">Offline knowledge archive: no internet needed</span></p>

<section>
<h2>1. Wi-Fi'a bağlan / <span lang="en">Join the Wi-Fi</span></h2>
$wifi_qr
<div>
<p>Telefonunun kamerasını karekoda tut.<br><span lang="en">Point your phone camera at the QR code.</span></p>
<p>Ağ adı / Network</p><p class="value">$(html_esc "$ssid")</p>
$pass_html
</div>
</section>

<section>
<h2>2. Sayfayı aç / <span lang="en">Open the page</span></h2>
$url_qr
<div>
<p>Bağlandıktan sonra karekodu okut ya da adresi tarayıcıya yaz.<br><span lang="en">Once connected, scan the QR code or type the address into the browser.</span></p>
<p class="value">$URL</p>
<p>Açılmazsa / <span lang="en">if it doesn't open:</span><br><b>http://10.10.10.10/home</b></p>
</div>
</section>

<p>Telefon “internet yok” diyebilir: bağlı kal. Sayfa açılmazsa mobil veriyi kapat.</p>
<p lang="en">Your phone may say “no internet”: stay connected. If the page does not open, turn off mobile data.</p>

<section class="sos">
<p>Acil durum sayfası / <span lang="en">Emergency page:</span> <b>$URL/acil.html</b></p>
<p><b>Hayati tehlike varsa ve telefon çalışıyorsa: 112</b><br><b lang="en">If life is in danger and the phone works: 112</b></p>
</section>
</body>
</html>
EOF
{ chmod 600 "$tmp" && mv -f "$tmp" "$out"; } || die "Yazılamadı / cannot write: $out"

if [ -t 1 ]; then
  echo "Telefonla okut, ağa bağlan / scan to join the Wi-Fi:"
  printf '%s' "$payload" | qrencode -t ANSIUTF8 -l M -m 2 -o - || true
fi
printf '>> Kart hazır / card ready: %s\n' "$out"
printf '   Bilgisayarına kopyala ve yazdır / copy to your computer and print:\n'
printf '   scp "%s@box.local:%s" .\n' "$(id -un)" "$out"
printf '   Dikkat: dosyada Wi-Fi şifresi var / note: the file contains the Wi-Fi password.\n'
