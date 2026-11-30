# İçerik ekleme

[English](../en-US/adding-content.md) · [Tüm belgeler](../README.md)

İçerik, `config/content.conf`'taki Kiwix ZIM dosyalarının listesidir. Pi'de de Docker'da da aynı liste ve aynı betik kullanılır.

## Depoyu değiştirmeden bir şey indirmek

Bir ZIM'i denemek ya da kendi listenizi tutmak için aynı biçimde bir liste dosyası yazıp betiğe verin:

```bash
sudo ./scripts/download-content.sh /yol/benim-listem.conf                                   # Pi
docker compose exec has /opt/has/scripts/download-content.sh /library/benim-listem.conf    # Docker (dosya ./library içinde)
```

Yönetim paneli yalnız `config/content.conf`'taki satırları gösterir.

## Varsayılan listeye ZIM eklemek

1. **Adı bulun.** Dosyayı [download.kiwix.org/zim](https://download.kiwix.org/zim/) ya da [library.kiwix.org](https://library.kiwix.org)'da bulun. *Ön ek*, dosya adının tarihsiz kısmıdır: `wikibooks_tr_all_maxi_2026-09.zim` → `wikibooks_tr_all_maxi`. *Klasör*, `download.kiwix.org/zim/` altındaki dizindir (`wikibooks`, `other`, `zimit`, `stack_exchange`, …).
2. **Lisansa bakın.** Varsayılan listede yalnız ticari kullanıma izin veren içerik olur. Ticari olmayan (NC) lisanslı içerik yorum satırı olarak girer; isteyen açar. Lisans, kitabın Kiwix kitaplığı sayfasında ve ZIM meta verisinde yazar.
3. **`config/content.conf`:** bir satır ekleyin:

   ```
   wikibooks       wikibooks_tr_all_maxi                  # Vikikitap: açık ders ve el kitapları / open textbooks
   ```

   - `download-content.sh` her satırın en yeni sürümünü indirir.
   - `#` sonrasındaki not yönetim panelinde görünür. Türkçe ve İngilizce yazın.
   - Panel ön ekteki dil koduna göre gruplar (`_tr_`, `_en_`, `_mul_`).
   - `#` ile başlayan satır atlanır: büyük ya da isteğe bağlı içerik böyle girer.
4. **Ana sayfa, `www/home/index.html`:** `CATS` içinde doğru kategoriye bir öğe ekleyin:

   ```js
   { name:{tr:"Vikikitap", en:"Wikibooks (Turkish)"}, desc:{tr:"Açık ders kitapları.", en:"Open textbooks."},
     lang:"TR", size:"~27 MB", zim:"wikibooks_tr_all" },
   ```

   - `zim` ön ek olarak eşlenir: kurulu `wikibooks_tr_all_maxi_2026-09.zim`, `wikibooks_tr_all` ile eşleşir.
   - `name` ve `desc` `{tr, en}` alır; iki dilde aynıysa düz metin de olur.
   - `size` yalnız yedektir. Ana sayfa kesin boyutu `sizes.json`'dan (sonraki adım), kurulu dosyanın boyutunu diskten gösterir.
5. **Boyutlar, `config/sizes.json`:** hiç internet görmemiş kutuda da yeni boyut görünsün diye başlangıç listesini yeniden üretin:

   ```bash
   SIZES_OUT=config/sizes.json scripts/catalog-sizes.sh   # internet ister, 4,4 MB'lık Kiwix kataloğunu indirir
   ```

   Docker derlemesi bunu kendisi yapar; internete bağlı kutu kurulumda, indirmeden sonra ve (Docker'da) 6 saatte bir tazeler. Yeni içerik olmasa da ara sıra yeniden üretin: boyutlar her Kiwix sürümüyle değişir. Katalog alınamazsa eski dosya kalır.
6. **Deneyin.** İmajı derleyip imaj testini çalıştırın ([testler](./testing.md)), `/admin`'de yeni satıra bakın, indirin, sonra ana sayfadan açın.

Hayati bilgi (ilk yardım, acil sayfası) kaynağıyla birebir olmalı; kaynağı commit'te verin.

## Servis eklemek

Harita, Kolibri ve paneller birer modül: her servis için `scripts/services.d/<ad>.sh` dosyası. `scripts/services.sh` bunları çalıştırır (kurulumda ve her konteyner açılışında) ve ana sayfayla panelin okuduğu `services.json`'u yazar.

```bash
# shellcheck shell=bash disable=SC2034  # services.sh içine alınır
label_tr="Harita"; label_en="Map"; url="/maps"
check(){ [ -f /library/www/maps/index.html ]; }       # kuruluysa 0
size(){ du -sbL /library/www/maps | cut -f1; }        # isteğe bağlı: kuruluysa diskteki bayt
typical=178257920                                     # isteğe bağlı: kurulu değilken yaklaşık bayt (kaynağını yazın)
```

- `check` ve `size` her açılışta çalışır: hızlı ve internetsiz olsun.
- Ana sayfada `url:"/maps", service:"maps"` olan `CATS` öğesi servis kurulunca açılır.
- Üst menü bağlantısı `data-service="maps"` kullanır; birden çok ad varsa ilk kurulu olan seçilir (ör. `data-service="has-admin iiab-admin"`).
- Örnek: `scripts/services.d/maps.sh`.

## Metinler

Düğme ve mesaj metinleri `www/home/has.js`'de (`TEXT[bölüm][tr|en]`); başka dilde eksik anahtar Türkçeden gelir. Panelin hata kodları iki dilde de olmalı; `go test` buna bakar.
