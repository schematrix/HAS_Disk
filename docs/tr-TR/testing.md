# Testler

[English](../en-US/testing.md) · [Tüm belgeler](../README.md)

Üç katman var; hepsi kendi makinenizde çalışır, CI her push'ta hepsini çalıştırır:

| Katman | Neye bakar | Nerede |
|---|---|---|
| İmaj testi | Konteynerin bütünü: açılış, ana sayfa, Kiwix, panel, kalıcılık, güvenlik ayarları | `docker/test.sh` |
| Tarayıcı testleri | Sayfalar gerçek tarayıcılarda: masaüstü, telefon, tablet; eski ve yeni sürümler | `e2e/` |
| Kod denetimleri | Go testleri, ShellCheck, hadolint, actionlint, Prettier | `admin/`, betikler, iş akışları |

## İmaj testi (`docker/test.sh`)

```bash
docker build -f docker/Dockerfile -t has-disk:test .
docker/test.sh has-disk:test                            # yaklaşık 2 dk
docker/test.sh has-disk:test --download                 # panelden gerçek bir ZIM de indirir (~15 MB, internet)
docker/test.sh has-disk:test --platform linux/arm/v7    # başka mimari, QEMU ile (yavaş)
```

Konteyneri `compose.yaml`'daki güvenlik ayarlarıyla (salt okunur kök, yetkilerin çoğu kapalı, `no-new-privileges`) 18090 portunda açar ve bölüm bölüm denetler: imaj bilgileri, açılış, web sunucusu (yönlendirmeler, başlıklar, gzip, sunulmaması gereken dosyalar, yol aşımı), ilk kurulum, CSRF ve hatalı girdi, indirme ve doğrulama (`--download`), yeniden başlatma ve kalıcılık, komut satırı (`has-admin`), güvenlik (root süreç yok, yalnız 8080 açık, yetki yok), bellek ve kapanış süresi.

```
## web
ok   - / → /home/
ok   - gzip_static: açılınca aynı / unpacks to the same page: /home/
FAIL - … 
…
# boyut / size: 74 MB · bellek / memory: 11.3MiB · kiwix-tools 3.8.2 nginx version: nginx/1.30.8 alpine 3.24.4
# sonuç / result: 153 ok, 0 hata / failed
```

Her satır `ok` ya da `FAIL` ve neyin denendiği (Türkçe ve İngilizce). Hiçbir şey düşmediyse çıkış kodu `0`. Bir şey düşerse konteyner kaydının son 80 satırı yazılır; `HAS_TEST_LOGS=<dosya>` kaydın tamamını saklar.

| Değişken | Varsayılan | Anlamı |
|---|---|---|
| `HAS_TEST_PORT` | `18090` | Test konteynerinin portu |
| `HAS_TEST_TIMEOUT` | `240` | Açılış için beklenecek saniye (QEMU daha uzun ister) |
| `HAS_TEST_LOGS` | — | Konteyner kaydının kopyalanacağı dosya |

## Tarayıcı testleri (`e2e/`)

Resmî Playwright Docker imajında çalışır; makinenize bir şey kurulmaz.

```bash
docker build -f docker/Dockerfile -t has-disk:test .
e2e/prepare.sh has-disk:test          # kendi ağında konteyner, bir hesap ve iki küçük ZIM (internet)
e2e/run.sh                            # en güncel tarayıcılar, bütün cihazlar
e2e/run.sh 1.22.2 focal               # Chrome 102, Firefox 99, Safari 15.4
e2e/run.sh "" noble --project=iphone-se tests/reader.spec.js   # tek cihaz, tek dosya
e2e/run.sh "" noble --shard=1/2       # testlerin yarısı (CI'daki gibi)
```

- **Cihazlar:** masaüstünde Chromium, Firefox, WebKit; Android telefon (Pixel, Galaxy S9+) ve tablet (Galaxy Tab S4); iPhone SE (320 px, en dar), büyük iPhone, iPad Mini; telefon genişliğinde Firefox.
- **Tarayıcı kuşakları** (`.github/workflows/docker.yml`): en güncel, Chrome 139 / Firefox 140 ESR / Safari 26, Chrome 130 / Firefox 131 / Safari 18, Chrome 128 / Firefox 128 ESR, Chrome 116 / Firefox 115 ESR / Safari 17, Chrome 109 / Firefox 107 / Safari 16.4, Chrome 102 / Firefox 99 / Safari 15.4. Eski Playwright sürümleri `e2e/package.json`'da takma adla kilitli; `run.sh` doğrusunu bağlar.
- **Dosyalar:** `home.spec.js` (ana sayfa, acil sayfası), `reader.spec.js` (HAS okuyucusu), `admin.spec.js` (panel), `a11y.spec.js` (axe-core, WCAG 2.2 A/AA, açık ve koyu tema; klavye), `browsers.spec.js`.
- Testler sırayla koşar (tek sunucu, ortak iş kuyruğu ve giriş sınırı). Gerçek sunucuya hiç yanlış şifre gönderilmez; panelin hata metinleri taklit edilen sunucu cevabıyla denenir.
- CI'da düşen test bir kez yeniden denenir; yalnız ikinci denemede geçen test **flaky** olarak raporlanır, koşu özeti bunu gösterir. Flaky testleri hata sayın.
- Sonuçlar: `e2e/playwright-report/` (HTML); düşen testler için `e2e/test-results/` içinde ekran görüntüsü ve iz dosyası (`npx playwright show-trace trace.zip`).

## Kod denetimleri

```bash
docker run --rm -v "$PWD/admin:/src" -w /src golang:1.27.3-alpine3.24 sh -c 'gofmt -l . ; go vet ./... && go test ./...'
docker run --rm -v "$PWD:/mnt" -w /mnt koalaman/shellcheck:v0.10.0 --severity=warning $(git ls-files '*.sh')
docker run --rm -i hadolint/hadolint:v2.15.1 < docker/Dockerfile
docker run --rm -v "$PWD:/repo" -w /repo rhysd/actionlint:1.7.7
npx prettier@3.10.0 --check .
```

Docker derlemesi de `go vet` ve `go test` çalıştırır; düşerlerse imaj derlenmez.

## CI (`.github/workflows/docker.yml`)

Her dala push'ta, PR'larda, haftada bir ve elle:

1. **Dockerfile + compose:** hadolint ve `docker compose config`.
2. **linux/amd64 derleme:** amd64 imajını bir kez derler, artifact olarak sonraki işlere verir.
3. **Mimari başına test:** `docker/test.sh` amd64'te (`--download` ve compose ile açılışla), arm64'te (ARM makinesinde), arm/v7 ve arm/v6'da (QEMU) ve 386'da. Her iş adında mimari, işletim sistemi ve Docker sürümü olan bir rapor bırakır (`environment.txt`, `packages.txt`, `test.txt`, konteyner kaydı).
4. **E2E:** yedi tarayıcı kuşağı × iki parça = 14 iş; yalnız amd64 imajını bekler.
5. **Yayın:** yalnız `main`'den ya da `v*` etiketinden ve her şey geçince: çok mimarili imajı `ghcr.io`'ya gönderir.

Bir koşu yaklaşık 8 dakika sürer.
