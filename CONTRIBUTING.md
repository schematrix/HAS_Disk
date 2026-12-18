# Katkı / Contributing

- [English](#english): [adding content](#adding-content-zim), [adding a service](#adding-a-service), [code style](#code-style), [tests](#tests)
- [Türkçe](#türkçe): [içerik ekleme](#zim-içerik-ekleme), [servis ekleme](#servis-ekleme), [kod biçimi](#kod-biçimi), [testler](#testler)

## English

Before starting, write "I'm taking this" under the issue so two people do not work on the same thing. Keep pull
requests small and about one topic.

### Adding content (ZIM)

1. **Find the name.** Look the file up in the Kiwix catalog (<https://download.kiwix.org/zim/> or
   <https://library.kiwix.org>). The *prefix* is the file name without the date: `wikibooks_tr_all_maxi_2026-09.zim`
   → `wikibooks_tr_all_maxi`. The *folder* is the directory under `download.kiwix.org/zim/` (`wikibooks`, `other`,
   `zimit`, `stack_exchange`, ...).
2. **`config/content.conf`:** add one line, `<folder> <prefix> # Turkish note / English note`.
   `scripts/download-content.sh` downloads the newest version of every line, on the Pi and in Docker alike. The
   note after `#` is shown in the admin panel; the panel groups by the language code in the prefix (`_tr_`, `_en_`,
   `_mul_`). A line that starts with `#` is skipped: put large or optional content there.
   The default list should only contain content that allows commercial use; NC-licensed content goes in as a
   commented-out line.
3. **Homepage, `www/home/index.html`:** add an item to the right category in `CATS`:

   ```js
   { name:{tr:"Vikikitap", en:"Wikibooks (Turkish)"}, desc:{tr:"Açık ders kitapları.", en:"Open textbooks."},
     lang:"TR", size:"~27 MB", zim:"wikibooks_tr_all" },
   ```

   `zim` is matched as a prefix (an installed `wikibooks_tr_all_maxi_2026-09.zim` matches `wikibooks_tr_all`).
   `name` and `desc` take `{tr, en}`, or a plain string when the name is the same in both. `size` is only a fallback:
   the exact size comes from `sizes.json` (next step), the size of an installed file from the disk.
4. **Sizes, `config/sizes.json`:** regenerate the starter list so a box that has never been online shows the new size:

   ```sh
   SIZES_OUT=config/sizes.json scripts/catalog-sizes.sh   # needs internet, fetches the 4.4 MB Kiwix catalog
   ```

   The Docker build does this by itself; online, the box refreshes it at install, after downloads and (in Docker)
   every 6 hours. The file is
   generated, so Prettier skips it. Regenerate it now and then even without new content: sizes change with every
   Kiwix release.
5. **Texts:** labels for buttons and messages live in `www/home/has.js` (`TEXT[section][tr|en]`; a key missing in
   another language falls back to Turkish). The panel's error codes must exist in both languages; `go test` checks it.
6. **Check:** build the image, run `docker/test.sh` (see [tests](#tests)), open `/admin` and see the new line in the
   content list.

Vital information (first aid, the emergency page) must match its source word for word; give the source in the commit.

### Adding a service

Map, Kolibri and the panel are modules: one file per service in `scripts/services.d/<name>.sh`.
`scripts/services.sh` runs them (at install, on every container start) and writes `services.json`, which the homepage
and the panel read.

```sh
# shellcheck shell=bash disable=SC2034  # sourced by services.sh
label_tr="Harita"; label_en="Map"; url="/maps"
check(){ [ -f /library/www/maps/index.html ]; }       # 0 when installed
size(){ du -sbL /library/www/maps | cut -f1; }        # optional: bytes on disk when installed
typical=178257920                                     # optional: approximate bytes when not installed (give the source)
```

`check` and `size` run on every start: keep them fast and offline. On the homepage, a `CATS` item with
`url:"/maps", service:"maps"` turns on when the service is installed; a top menu link uses
`data-service="maps"` (several names: the first installed one wins). Example: `scripts/services.d/maps.sh`.

### Code style

- **All files:** `.editorconfig` (UTF-8, LF, final newline, two-space indent; tabs in Go).
- **Comments and messages:** every comment has a Turkish and an English line; text the user sees exists in both
  languages.
- **JavaScript, JSON, YAML:** Prettier 3.10.0 with `.prettierrc.json` (120 columns, single quotes under `e2e/`):
  `npx prettier@3.10.0 --check .`
- **HTML pages** (`www/home/`, `admin/web/`) are kept by hand (inline script and style, `.prettierignore`). They must
  not load anything from outside (scripts, styles, fonts): there is no internet in a disaster, and `docker/test.sh`
  checks it. They must keep working in the oldest browsers the tests cover (Chrome 102, Firefox 99, Safari 15.4).
- **Shell:** bash with `set -euo pipefail` (or `-uo` where the script handles errors itself), clean under
  ShellCheck 0.10.0 `--severity=warning`. Under `pipefail` do not write `cmd | grep -q`: grep exiting early kills
  the left side with SIGPIPE and the check fails at random; capture the output first. Anything downloaded is pinned
  to a version and a SHA-256.
- **Go** (`admin/`): standard library only, `gofmt`, `go vet ./...`, `go test ./...` (the Docker build runs both).
- **Commits:** a short English subject, preferably in the Conventional Commits form (`feat:`, `fix:`, `docs:`,
  `perf:`, `ci:`, ...); the body says why, in English and then Turkish. Measured changes carry the numbers.

### Tests

```sh
docker build -f docker/Dockerfile -t has-disk:test .
docker/test.sh has-disk:test                 # homepage, Kiwix, panel, persistence, security
docker/test.sh has-disk:test --download      # also downloads a real ZIM through the panel (~15 MB, internet)
docker/test.sh has-disk:test --platform linux/arm/v7   # another architecture, through QEMU
```

Browser tests: [e2e/README.md](e2e/README.md). On every push `.github/workflows/docker.yml` builds the image for five
architectures, runs `docker/test.sh` on each and the browser tests on seven browser versions.

## Türkçe

İşe başlamadan issue'nun altına "bunu ben alıyorum" yaz, iki kişi aynı işi yapmasın. PR'lar küçük ve tek konulu
olsun.

### ZIM içerik ekleme

1. **Adı bul.** Dosyayı Kiwix kataloğunda bul (<https://download.kiwix.org/zim/> ya da <https://library.kiwix.org>).
   *Ön ek*, dosya adının tarihsiz kısmıdır: `wikibooks_tr_all_maxi_2026-09.zim` → `wikibooks_tr_all_maxi`.
   *Klasör*, `download.kiwix.org/zim/` altındaki dizindir (`wikibooks`, `other`, `zimit`, `stack_exchange`, ...).
2. **`config/content.conf`:** bir satır ekle: `<klasör> <ön ek> # Türkçe not / English note`.
   `scripts/download-content.sh` her satırın en yeni sürümünü indirir; Pi'de de Docker'da da aynı. `#` sonrasındaki
   not yönetim panelinde görünür; panel ön ekteki dil koduna göre gruplar (`_tr_`, `_en_`, `_mul_`). `#` ile başlayan
   satır atlanır: büyük ya da isteğe bağlı içerik böyle girer.
   Varsayılan listede yalnız ticari kullanıma açık lisanslı içerik olsun; NC lisanslı içerik yorum satırı olarak
   girer.
3. **Ana sayfa, `www/home/index.html`:** `CATS` içinde doğru kategoriye bir öğe ekle:

   ```js
   { name:{tr:"Vikikitap", en:"Wikibooks (Turkish)"}, desc:{tr:"Açık ders kitapları.", en:"Open textbooks."},
     lang:"TR", size:"~27 MB", zim:"wikibooks_tr_all" },
   ```

   `zim` ön ek olarak eşlenir (kurulu `wikibooks_tr_all_maxi_2026-09.zim`, `wikibooks_tr_all` ile eşleşir).
   `name` ve `desc` `{tr, en}` alır; ad iki dilde aynıysa düz metin de olur. `size` yalnız yedektir: kesin boyut
   `sizes.json`'dan (sonraki adım), kurulu dosyanın boyutu diskten gelir.
4. **Boyutlar, `config/sizes.json`:** hiç internet görmemiş kutuda da yeni boyut görünsün diye başlangıç listesini
   yeniden üret:

   ```sh
   SIZES_OUT=config/sizes.json scripts/catalog-sizes.sh   # internet ister, 4,4 MB'lık Kiwix kataloğunu indirir
   ```

   Docker derlemesi bunu kendisi yapar; internet varsa kutu kurulumda, indirmeden sonra ve (Docker'da) 6 saatte
   bir tazeler. Dosya betikle
   üretildiği için Prettier ona dokunmaz. Yeni içerik olmasa da ara sıra yeniden üret: boyutlar her Kiwix sürümüyle
   değişir.
5. **Metinler:** düğme ve mesaj metinleri `www/home/has.js`'de (`TEXT[bölüm][tr|en]`; başka dilde eksik anahtar
   Türkçeden gelir). Panelin hata kodları iki dilde de olmalı; `go test` buna bakar.
6. **Dene:** imajı derle, `docker/test.sh`'yi çalıştır ([testler](#testler)), `/admin`'i aç ve yeni satırı içerik
   listesinde gör.

Hayati bilgi (ilk yardım, acil sayfası) kaynağıyla birebir olmalı; kaynağı commit'te ver.

### Servis ekleme

Harita, Kolibri ve panel birer modül: her servis için `scripts/services.d/<ad>.sh` dosyası. `scripts/services.sh`
bunları çalıştırır (kurulumda, her konteyner açılışında) ve ana sayfayla panelin okuduğu `services.json`'u yazar.

```sh
# shellcheck shell=bash disable=SC2034  # services.sh içine alınır
label_tr="Harita"; label_en="Map"; url="/maps"
check(){ [ -f /library/www/maps/index.html ]; }       # kuruluysa 0
size(){ du -sbL /library/www/maps | cut -f1; }        # isteğe bağlı: kuruluysa diskteki bayt
typical=178257920                                     # isteğe bağlı: kurulu değilken yaklaşık bayt (kaynağını yaz)
```

`check` ve `size` her açılışta çalışır: hızlı ve internetsiz olsun. Ana sayfada `url:"/maps", service:"maps"` olan
`CATS` öğesi servis kurulunca açılır; üst menü bağlantısı `data-service="maps"` kullanır (birden çok ad: ilk kurulu
olan). Örnek: `scripts/services.d/maps.sh`.

### Kod biçimi

- **Tüm dosyalar:** `.editorconfig` (UTF-8, LF, dosya sonu satırı, iki boşluk girinti; Go'da sekme).
- **Yorumlar ve mesajlar:** her yorumun bir Türkçe, bir İngilizce satırı var; kullanıcının gördüğü metin iki dilde.
- **JavaScript, JSON, YAML:** Prettier 3.10.0, `.prettierrc.json` ile (120 sütun, `e2e/` altında tek tırnak):
  `npx prettier@3.10.0 --check .`
- **HTML sayfaları** (`www/home/`, `admin/web/`) elle düzenlenir (satır içi betik ve stil, `.prettierignore`).
  Dışarıdan hiçbir şey (betik, stil, yazı tipi) yüklememeli: afette internet yok, `docker/test.sh` buna bakar.
  Testlerin kapsadığı en eski tarayıcılarda (Chrome 102, Firefox 99, Safari 15.4) çalışmaya devam etmeli.
- **Kabuk:** bash, `set -euo pipefail` (betik hatayı kendisi ele alıyorsa `-uo`), ShellCheck 0.10.0
  `--severity=warning` temiz. `pipefail` altında `komut | grep -q` yazma: grep erken çıkınca soldaki komut SIGPIPE
  alır, kontrol rastgele düşer; çıktıyı önce değişkene al. İndirilen her şey sürüme ve SHA-256'ya sabit.
- **Go** (`admin/`): yalnız standart kitaplık, `gofmt`, `go vet ./...`, `go test ./...` (Docker derlemesi ikisini de
  çalıştırır).
- **Commit:** kısa İngilizce başlık, tercihen Conventional Commits biçiminde (`feat:`, `fix:`, `docs:`, `perf:`,
  `ci:`, ...); gövde nedenini önce İngilizce, sonra Türkçe anlatır. Ölçülen değişiklikte sayılar yazılır.

### Testler

```sh
docker build -f docker/Dockerfile -t has-disk:test .
docker/test.sh has-disk:test                 # ana sayfa, Kiwix, panel, kalıcılık, güvenlik
docker/test.sh has-disk:test --download      # panelden gerçek bir ZIM de indirir (~15 MB, internet)
docker/test.sh has-disk:test --platform linux/arm/v7   # başka mimari, QEMU ile
```

Tarayıcı testleri: [e2e/README.md](e2e/README.md). Her push'ta `.github/workflows/docker.yml` imajı beş mimari için
derler, her birinde `docker/test.sh`'yi, yedi tarayıcı sürümünde tarayıcı testlerini çalıştırır.
