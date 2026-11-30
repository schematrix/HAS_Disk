# syntax=docker/dockerfile:1
# HAS_PrepperDisk Docker imajı: ana sayfa + Kiwix (kiwix-serve), Raspberry Pi olmayan cihazlar için.
# HAS_PrepperDisk Docker image: homepage + Kiwix (kiwix-serve), for devices without a Raspberry Pi.
#
# Platformlar / platforms: linux/amd64, linux/arm64, linux/arm/v7, linux/arm/v6, linux/386
# Taban imaj sürüme, Kiwix ikili dosyaları sürüm + SHA-256 ile sabit.
# The base image is pinned by version, the Kiwix binaries by version + SHA-256.

# ---------------------------------------------------------------- kiwix-tools (resmî, statik / official, static)
# Yalnız indirip açar, hedef ikiliyi çalıştırmaz: derleyicinin mimarisinde (QEMU'suz) çalışır.
# Only downloads and unpacks, never runs the target binaries: runs on the build machine's arch (no QEMU).
FROM --platform=$BUILDPLATFORM alpine:3.24.4 AS kiwix
ARG TARGETARCH
ARG TARGETVARIANT
ARG KIWIX_VERSION=3.8.2
# hadolint ignore=DL3018
RUN apk add --no-cache curl tar
# SHA-256 değerleri download.kiwix.org'daki arşivlerden hesaplandı (yayımlanan .md5 ile de eşleşiyor).
# SHA-256 values computed from the archives on download.kiwix.org (they also match the published .md5).
RUN set -eu; \
    case "${TARGETARCH}${TARGETVARIANT:+/${TARGETVARIANT}}" in \
      amd64)          a=x86_64;  s=b0ae98dd344aa0469a15ab42feff6d5aafb79541a82fb4e2647c74b073123815 ;; \
      arm64|arm64/v8) a=aarch64; s=a9898fc5363437327350db669bbc03dcc7ecfd498dae727d7184bebe77019514 ;; \
      arm/v7|arm/v6)  a=armv6;   s=a5f24ea7ae1e9f7bee1b1e73d14639f3b77dc9583922ab902c84856d8d567c61 ;; \
      386)            a=i586;    s=1083134a4b81364508f60babaeee1d359ebf8597a6e6a6ed128fd75055b9f3cc ;; \
      *) echo "desteklenmeyen mimari / unsupported platform: ${TARGETARCH} ${TARGETVARIANT}" >&2; exit 1 ;; \
    esac; \
    d="kiwix-tools_linux-${a}-${KIWIX_VERSION}"; \
    curl -fsSL -o /tmp/kiwix.tar.gz "https://download.kiwix.org/release/kiwix-tools/${d}.tar.gz"; \
    printf '%s  %s\n' "${s}" /tmp/kiwix.tar.gz > /tmp/kiwix.sha256; \
    sha256sum -c /tmp/kiwix.sha256; \
    mkdir /out; \
    tar -xzf /tmp/kiwix.tar.gz -C /out --strip-components=1 "${d}/kiwix-serve" "${d}/kiwix-manage"

# ---------------------------------------------------------------- yönetim paneli (Go) / admin panel (Go)
# Derleyicinin kendi mimarisinde çalışır, hedef mimariye çapraz derler (QEMU gerekmez).
# Runs on the build machine's architecture and cross-compiles for the target (no QEMU needed).
FROM --platform=$BUILDPLATFORM golang:1.27.3-alpine3.24 AS admin
ARG TARGETARCH
ARG TARGETVARIANT
WORKDIR /src/admin
COPY admin/ ./
# Panelin metinleri ortak dosyada; testler hata kodlarının iki dilde olduğuna bakar.
# The panel's texts are in the shared file; the tests check every error code exists in both languages.
COPY www/home/has.js /src/www/home/has.js
# Derlemeden önce testler / tests before the build
RUN go vet ./... && go test ./...
RUN CGO_ENABLED=0 GOOS=linux GOARCH=${TARGETARCH} GOARM=${TARGETVARIANT#v} \
    go build -trimpath -ldflags "-s -w" -o /out/has-admin .

# ---------------------------------------------------------------- boyutlar / sizes
# İmaj derlenirken Kiwix kataloğundan güncel kesin boyutlar (config/sizes.json'un yerine); haftalık derleme
# tazeler. Katalog erişilemezse repodaki liste kalır. Derleyicinin mimarisinde bir kez çalışır.
# Current exact sizes from the Kiwix catalog at build time (replacing config/sizes.json); the weekly build keeps
# them fresh. If the catalog is unreachable, the list in the repo stays. Runs once, on the build machine's arch.
# Ayrı aşama: hedef mimariden bağımsız olduğu için beş mimari için tek kez (4,4 MB katalog) indirilir ve önbellekte kalır.
# Separate stage: it does not depend on the target, so the 4.4 MB catalog is fetched once for all five platforms and cached.
FROM --platform=$BUILDPLATFORM alpine:3.24.4 AS sizes
# hadolint ignore=DL3018
RUN apk add --no-cache bash curl
COPY config/ /src/config/
COPY scripts/catalog-sizes.sh /src/scripts/
RUN SIZES_OUT=/src/config/sizes.json bash /src/scripts/catalog-sizes.sh || true

# ---------------------------------------------------------------- imaj / image
FROM alpine:3.24.4
# apk upgrade: taban imajdan sonra çıkan güvenlik düzeltmeleri her derlemede gelir.
# apk upgrade: security fixes released after the base image are picked up on every build.
# apk paketleri bilerek sabitlenmedi: sabit sürüm Alpine deposundan kalkınca derleme bozulur, güvenlik düzeltmesi gelmez.
# apk packages are deliberately not pinned: a pinned version breaks the build once Alpine drops it and blocks security fixes.
# hadolint ignore=DL3018
RUN apk upgrade --no-cache \
 && apk add --no-cache bash coreutils curl findmnt nginx su-exec tini \
 && adduser -D -H -u 1000 -s /sbin/nologin has

COPY --from=kiwix --chmod=0755 /out/kiwix-serve /out/kiwix-manage /usr/local/bin/
COPY --from=admin --chmod=0755 /out/has-admin /usr/local/bin/has-admin
COPY config/ /opt/has/config/
COPY --from=sizes /src/config/sizes.json /opt/has/config/sizes.json
COPY scripts/ /opt/has/scripts/
COPY www/ /opt/has/www/
COPY docker/nginx.conf /etc/nginx/nginx.conf
COPY --chmod=0755 docker/entrypoint.sh /usr/local/bin/has-entrypoint
COPY --chmod=0755 docker/kiwix-library.sh /usr/local/bin/kiwix-library
# Windows'ta CRLF ile çıkarılmış bir kopyadan derlenirse betikler "bash\r" hatası verir; satır sonları LF'ye çevrilir.
# When built from a Windows checkout with CRLF line endings the scripts fail with "bash\r"; line endings are normalized to LF.
RUN find /opt/has /etc/nginx/nginx.conf /usr/local/bin/has-entrypoint /usr/local/bin/kiwix-library -type f \
      \( -name '*.sh' -o -name '*.conf' -o -name '*.html' -o -name 'has-entrypoint' -o -name 'kiwix-library' \) \
      -exec sed -i 's/\r$//' {} + \
 && chmod 0755 /opt/has/scripts/*.sh

# download-content.sh indirme sonunda Kiwix kütüphanesini bu komutla yeniler (IIAB'de iiab-make-kiwix-lib).
# download-content.sh rebuilds the Kiwix library with this command at the end (iiab-make-kiwix-lib on IIAB).
ENV KIWIX_LIB_CMD=kiwix-library
WORKDIR /opt/has
VOLUME /library
EXPOSE 8080
HEALTHCHECK --interval=60s --timeout=5s --start-period=20s \
  CMD ["/bin/sh", "-c", "curl -fsS -o /dev/null http://127.0.0.1:8080/home/ || exit 1"]
ENTRYPOINT ["/sbin/tini", "-g", "--", "has-entrypoint"]
