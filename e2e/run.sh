#!/usr/bin/env bash
# Playwright testlerini resmî Playwright imajında, HAS konteyneriyle aynı Docker ağında çalıştırır.
# Tarayıcılar ve sistem kütüphaneleri imajda; makineye bir şey kurulmaz.
# Runs the Playwright tests in the official Playwright image, on the same Docker network as the HAS container.
# The browsers and their system libraries come with the image; nothing is installed on the machine.
#
# Kullanım / usage: e2e/run.sh [SÜRÜM / VERSION] [IMAJ / IMAGE: noble|jammy|focal] [playwright test seçenekleri / options]
#   e2e/run.sh                               # package-lock.json'daki sürüm / the version in package-lock.json
#   e2e/run.sh 1.22.2 focal                  # eski tarayıcılar: Chrome 102, Firefox 99, Safari 15.4 / older browsers
#   e2e/run.sh "" noble --project=iphone-se  # tek cihaz / one device
#
# Eski sürümler aynı package.json'da takma adla kilitli ("playwright-1.22.2": "npm:@playwright/test@1.22.2");
# imajda node_modules/playwright-<sürüm> node_modules/@playwright/test'in yerine bağlanır (bağımlılıkları kendi içinde).
# Older versions are locked in the same package.json under an alias ("playwright-1.22.2": "npm:@playwright/test@1.22.2");
# inside the image node_modules/playwright-<version> is mounted over node_modules/@playwright/test (its deps are nested in it).
set -euo pipefail
docker() { MSYS_NO_PATHCONV=1 command docker "$@"; }

DIR=$(cd "$(dirname "$0")" && pwd)
win() { if command -v cygpath >/dev/null; then cygpath -w "$1"; else echo "$1"; fi; }
# Dosya yolu node'a argüman olarak verilir (Windows'ta çevrilmiş) / the path goes to node as an argument (converted on Windows)
LATEST=$(node -p "require(process.argv[1]).packages['node_modules/@playwright/test'].version" "$(win "$DIR/package-lock.json")")
VERSION=${1:-$LATEST}
FLAVOR=${2:-noble}
shift $(($# < 2 ? $# : 2))
NET=${HAS_E2E_NET:-has-e2e}

[ -f "$DIR/.env" ] || { echo "önce / first: e2e/prepare.sh IMAGE" >&2; exit 1; }

[ -d "$DIR/node_modules/@playwright/test" ] || (cd "$DIR" && PLAYWRIGHT_SKIP_BROWSER_DOWNLOAD=1 npm ci --no-audit --no-fund)
mounts=(-v "$(win "$DIR"):/e2e")
if [ "$VERSION" != "$LATEST" ]; then
  R="$DIR/node_modules/playwright-$VERSION"
  [ "$(node -p "require(process.argv[1]).version" "$(win "$R/package.json")" 2>/dev/null)" = "$VERSION" ] ||
    { echo "package.json'da yok / not in package.json: \"playwright-$VERSION\": \"npm:@playwright/test@$VERSION\"" >&2; exit 1; }
  mounts+=(-v "$(win "$R"):/e2e/node_modules/@playwright/test:ro")
fi

echo "Playwright $VERSION ($FLAVOR)"
docker run --rm --network "$NET" --ipc=host --env-file "$(win "$DIR/.env")" -e CI="${CI:-}" \
  "${mounts[@]}" -w /e2e "mcr.microsoft.com/playwright:v$VERSION-$FLAVOR" \
  node node_modules/@playwright/test/cli.js test "$@"
