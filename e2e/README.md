# Tarayıcı testleri / Browser tests (Playwright)

## Türkçe

Docker imajını açıp ana sayfayı, HAS okuyucusunu, acil sayfasını ve yönetim panelini gerçek tarayıcılarda dener.

**Cihazlar** (`playwright.config.js`): masaüstünde Chromium, Firefox, WebKit; Android telefon (Pixel, Galaxy S9+) ve tablet (Galaxy Tab S4); iPhone SE (320 px, en dar ekran), büyük iPhone, iPad Mini; Android'de Firefox (telefon genişliği).

**Tarayıcı sürümleri** (`.github/workflows/docker.yml`, `e2e` işi; Docker testlerinde derlenen amd64 imajını kullanır): her Playwright sürümü kendi tarayıcılarıyla gelir. En güncel sürümün yanında eski sürümler de çalışır: Chrome 139 / Firefox 140 ESR / Safari 26, Chrome 130 / Firefox 131 / Safari 18, Chrome 128 / Firefox 128 ESR, Chrome 116 / Firefox 115 ESR / Safari 17, Chrome 109 / Firefox 107 / Safari 16.4, Chrome 102 / Firefox 99 / Safari 15.4 (iPhone 6s ve 7'nin son Safari'si). Eski sürümler aynı `package.json`'da takma adla kilitli (`"playwright-1.22.2": "npm:@playwright/test@1.22.2"`); `run.sh` o klasörü imajda `@playwright/test`'in yerine bağlar.

**Neler deneniyor:** sayfalar açılıyor ve telefonda yatay taşmıyor, betik hatası yok; menü kurulu servislere göre; arama ve kitap bağlantıları okuyucuda açılıyor; okuyucuda içerikteki bağlantılar tıklanıyor, kaynaklar arası geçiş, arama, rastgele sayfa, dil, tema, kitaplık sayfası ve oradan kitap açma; panelde arayüzden giriş/çıkış, hata metninin seçili dilde görünmesi, dile göre gruplu içerik, grup seçimi ve gruplar arası seçim, seçimin yenilemede kalması, seçili doğrulama, silme onayı penceresi, tema.

```sh
docker build -f docker/Dockerfile -t has-disk:test .
e2e/prepare.sh has-disk:test          # konteyner, hesap, iki küçük ZIM (internet ister)
e2e/run.sh                            # en güncel tarayıcılar
e2e/run.sh 1.22.2 focal               # Chrome 102, Firefox 99, Safari 15.4
e2e/run.sh "" noble --project=iphone-se
```

Makineye tarayıcı kurulmaz; testler resmî Playwright Docker imajında çalışır. Testler sırayla koşar (tek sunucu, ortak iş kuyruğu ve giriş sınırı). Yanlış şifre gerçek sunucuda denenmez (ortak giriş sınırını tüketir), panelin hata metni sunucu cevabı taklit edilerek denenir; sunucu tarafı `docker/test.sh`'de.

## English

Starts the Docker image and tests the homepage, the HAS reader, the emergency page and the admin panel in real browsers.

**Devices** (`playwright.config.js`): Chromium, Firefox and WebKit on desktop; Android phones (Pixel, Galaxy S9+) and a tablet (Galaxy Tab S4); iPhone SE (320 px, the narrowest screen), a large iPhone, iPad Mini; Firefox on Android (phone width).

**Browser versions** (`.github/workflows/docker.yml`, the `e2e` job; it reuses the amd64 image built by the Docker tests): every Playwright version ships its own browsers. Next to the latest, older versions run too: Chrome 139 / Firefox 140 ESR / Safari 26, Chrome 130 / Firefox 131 / Safari 18, Chrome 128 / Firefox 128 ESR, Chrome 116 / Firefox 115 ESR / Safari 17, Chrome 109 / Firefox 107 / Safari 16.4, Chrome 102 / Firefox 99 / Safari 15.4 (the last Safari on the iPhone 6s and 7). The older versions are locked in the same `package.json` under an alias (`"playwright-1.22.2": "npm:@playwright/test@1.22.2"`); `run.sh` mounts that folder over `@playwright/test` inside the image.

**What is tested:** pages open without horizontal overflow on phones and without script errors; the menu follows the installed services; search and book links open in the reader; in the reader, links inside the content, switching sources, search, random page, language, theme, the library page and opening a book from it; in the panel, logging in and out through the page, error text in the selected language, content grouped by language, group selection and selection across groups, the selection surviving a refresh, verifying the selection, the delete confirmation dialog, theme.

Nothing is installed on the machine; the tests run in the official Playwright Docker image. Tests run one at a time (one server with a shared job queue and login limit). A wrong password is never sent to the real server (it would use up the shared login limit); the panel's error text is tested with a mocked server answer, the server side is in `docker/test.sh`.
