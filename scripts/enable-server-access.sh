#!/usr/bin/env bash
# HAS_PrepperDisk sunucusunu yerel ağ ve hotspot üzerinden erişilebilir yapar.
# Makes the HAS_PrepperDisk server available on the local network and hotspot.
set -euo pipefail

die(){ echo "HATA / ERROR: $*" >&2; exit 1; }
[ "$EUID" -eq 0 ] || die "sudo ile çalıştır / run with sudo: sudo ./scripts/enable-server-access.sh"

if command -v apt-get >/dev/null 2>&1 && ! dpkg -s avahi-daemon >/dev/null 2>&1; then
  DEBIAN_FRONTEND=noninteractive apt-get install -y avahi-daemon >/dev/null 2>&1 || true
fi

mkdir -p /etc/dnsmasq.d
cat > /etc/dnsmasq.d/has-prepperdisk.conf <<'EOF'
# Local name for HAS_PrepperDisk clients.
address=/box.lan/10.10.10.10
EOF

if ! grep -Eq '^[[:space:]]*127\.0\.1\.1[[:space:]]+box([[:space:]]|$)' /etc/hosts; then
  sed -i '/[[:space:]]box\([[:space:]]\|$\)/d' /etc/hosts
  printf '127.0.1.1 box box.lan\n' >> /etc/hosts
fi

if command -v ufw >/dev/null 2>&1 && ufw status 2>/dev/null | grep -qi 'Status: active'; then
  ufw allow 80/tcp >/dev/null
  ufw allow 443/tcp >/dev/null
fi

for svc in avahi-daemon dnsmasq nginx hostapd; do
  if systemctl list-unit-files "$svc.service" --no-legend 2>/dev/null | grep -q .; then
    systemctl enable "$svc" >/dev/null 2>&1 || true
    systemctl restart "$svc" >/dev/null 2>&1 || true
  fi
done

if systemctl is-active --quiet nginx; then
  code=$(curl -fsS -o /dev/null -m 5 -w '%{http_code}' http://127.0.0.1/home/ 2>/dev/null || true)
  [ "$code" = "200" ] || die "Nginx çalışıyor ancak ana sayfa yanıt vermiyor / nginx is running but the homepage is not responding"
else
  die "Nginx servis başlatılamadı / nginx service could not be started"
fi

hostnamectl set-hostname box >/dev/null 2>&1 || true

IP=$(hostname -I | awk '{print $1}' 2>/dev/null || true)
echo "Sunucu erişilebilir / server accessible:"
echo "  http://box.lan/home"
echo "  http://10.10.10.10/home"
[ -n "$IP" ] && echo "  http://$IP/home"
