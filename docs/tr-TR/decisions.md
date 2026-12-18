# Kararlar

[English](../en-US/decisions.md) · [Tüm belgeler](../README.md)

İşlerin neden böyle olduğu ve arkasındaki ölçümler. Ölçümler Windows'ta Docker'da alındı, Pi'de değil; yöntem ve ham sayılar Docker PR'ında ([#66](https://github.com/schematrix/HAS_Disk/pull/66)).

## Yapı

**Docker bu depoda ve Pi ile aynı betikleri kullanıyor.** Ayrı bir fork geride kalır. İmaj Internet-in-a-Box'ın düzenini (`/library/zims`, `/library/www/html`) koruyor; `install-homepage.sh`, `download-content.sh` ve `verify-content.sh` ikisinde de değişmeden çalışıyor.

**Servisler modül (`scripts/services.d/`).** Ana sayfa harita, Kolibri ve yönetim panelini cihazda olmasalar da "Kurulu" gösteriyordu. Her servis artık kurulu olup olmadığını söyleyen küçük bir dosya; sonuç `services.json`'a yazılıyor. Dosya yoksa ana sayfa eskisi gibi davranıyor.

**Panel servis kurmuyor ya da kaldırmıyor (şimdilik).** Pi'de bu, Internet-in-a-Box kurulumunu web sayfasından root olarak çalıştırmak demek (uzun sürer, internet ister, yarıda kalırsa sistemi bozabilir); Docker'da paneli uzaktan program kuran bir araca çevirir. Harita, harita PR'ından sonra tek tıkla indirme olabilir (dosyadan ibaret); Kolibri'nin ayrı bir çözümü gerekir. Açık konu.

## Yönetim paneli

**Go, yalnız standart kütüphane.** Aynı uçta ölçüldü (`/api/status`, 300 ZIM satırı + disk), 3.000 istek, 50 eşzamanlı:

| | Go | Python |
|---|---|---|
| İstek/sn, 1 çekirdek | **1.918 istek/sn** | 49 istek/sn |
| İstek/sn, 0,25 çekirdek | **437 istek/sn** | 8 istek/sn |
| En yavaş %1, 0,25 çekirdek | **397 ms** | 11,7 sn |
| Bellek | **2–10 MB** | 11–19 MB |
| İmaja eklenen | **6,6 MB** | 42,3 MB |

Afette kutuya çok kişi bağlanır, donanım çoğu zaman zayıftır; bu yüzden 0,25 çekirdekteki fark en önemlisi. Üçüncü taraf modül yok: denetlenecek ya da güncellenecek bir şey yok.

**Varsayılan şifre yok.** Varsayılan şifre birçok kutuda hiç değiştirilmez. İlk hesap kayıttaki tek kullanımlık kodu ister; unutulan şifre web'den değil komut satırından sıfırlanır (Uptime Kuma'daki gibi).

**CSRF koruması adres karşılaştırmıyor.** İlk sürüm isteğin geldiği yeri kutunun adresiyle karşılaştırıyordu; kutuya başka bir ad ya da portla gelinince (IP, `box.lan`, yönlendirilmiş port) girişi engelliyordu. Afette insanların hangi adresi kullanacağı bilinmez. Şimdi: JSON gövde zorunlu, `Sec-Fetch-Site: cross-site` reddediliyor, `SameSite=Strict` çerez.

## İndirme ve içerik

**wget yerine curl.** Kaldığı yerden güvenilir sürdürüyor (`-C -`, 5 deneme) ve bir bağımlılığı kaldırıyor: Alpine'deki wget 1.25.0'da o sırada düzeltmesi olmayan iki yüksek düzeyli açık vardı.

**Resmî statik kiwix-tools, sürüm ve SHA-256'ya sabit.** Kiwix'in her mimari için yayımladığı dosyaların aynısı; bir dağıtımın paketine bağlı değil.

**kiwix-manage kalıyor (20 MB).** `library.xml`'i o kuruyor. Bu dosyayı başka yoldan yazmak, kataloğun ve okuyucunun kullandığı kitap bilgilerini (başlık, dil) kaybettirir.

**Kesin boyutlar Kiwix kataloğundan.** `content.conf`'taki ve ana sayfadaki "~" tahminler çoğu zaman yanlıştı. `catalog-sizes.sh` gerçek boyutları kurulumda, indirmeden sonra, Docker'da 6 saatte bir ve imaj derlenirken `sizes.json`'a yazıyor; internet yoksa son bilinen değerler kalıyor. Harita boyutu cihazda ölçülüyor.

## Web sunucusu

**Kiwix kataloğu 10 saniye önbellekte.** Kiwix kataloğu her istekte yeniden üretiyor. Önbellek ve `proxy_cache_lock` ile aynı anda gelen istekler tek üretimle karşılanıyor. Kiwix `max-age=0` gönderiyor, bunun yok sayılması gerekiyor; yoksa her istek kilitte 5 saniye bekliyordu. Kiwix kataloğu, 4 çekirdek: 8.440 → **35.569 istek/sn**.

**Kiwix'e açık bağlantı tutulmuyor.** kiwix-serve az iş parçacığıyla çalışıyor, boştaki bağlantılar onları meşgul ediyordu: makaleler açık bağlantıyla 4.469 istek/sn, onsuz **6.820 istek/sn**.

**Önceden sıkıştırılmış sayfalar (`gzip_static`).** nginx her sayfayı her istekte yeniden sıkıştırıyordu. Docker açılışı artık her sayfanın `.gz` kopyasını yazıyor. Tek çekirdekte ana sayfa: 962 → **21.036 istek/sn**. (`ab` HTTP/1.0 konuşuyor, nginx bunu varsayılan olarak sıkıştırmıyor; bu sayılar `wrk` ile.)

**En çok 4 nginx işçisi.** Çekirdek başına bir işçi, Docker Desktop'ın sanal makinesinde 17 işçi açıyordu. Bir Wi-Fi erişim noktası için 4 fazlasıyla yetiyor; 16 çekirdekli makinede boştaki bellek 19,3 → **11,3 MiB** (4 çekirdekli Pi'de değişmez).

**kiwix-serve varsayılan 4 iş parçacığında.** 2, 4, 8 ve 16 denendi: 4 çekirdekte 16 iş parçacığı aramayı ~%30 hızlandırdı ama makalelerde en yavaş %1'i iki katına çıkardı; tek çekirdekte 8 ve 16 her şeyi yavaşlattı.

**util-linux-misc çıkarıldı (2,3 MB).** Yalnız `mountpoint` için vardı; yerine imajda ve Pi'de zaten olan, bağlama tablosuna bakan `findmnt --mountpoint` kullanılıyor. İmaj 76,5 → 73,8 MB.

## Okuyucu

**Kiwix'in çevresinde bir okuyucu sayfası.** kiwix-serve 3.8 kitap sayfalarını kendi görüntüleyicisinin içinde gösterilmek üzere sunuyor; doğrudan açılınca bağlantıları çalışmıyor. HAS okuyucusu onları kendi çubuğuyla (ana sayfa, kütüphane, kaynak, arama, rastgele) bir çerçevede gösteriyor; ana sayfadaki bağlantılar böylece işe yarar bir yerde açılıyor.

**"Tüm kaynaklar" tek dilde arıyor.** Kiwix farklı dillerdeki kitaplarda birlikte aramayı reddediyor (bilerek, [libkiwix#838](https://github.com/kiwix/libkiwix/pull/838)). Okuyucu `books.filter.lang` ekliyor ve dil seçimi sunuyor; Kiwix'e öneri: [libkiwix#1434](https://github.com/kiwix/libkiwix/issues/1434).

## Sayfalar

**Acil sayfasının İngilizcesi asıl metni varsa onu kullanıyor.** CDC ve EPA kısımları İngilizce sayfalarından alındı; AFAD ve İstanbul İl Sağlık Müdürlüğü kısımları çeviri ve bunu belirtiyor. Hayati bilgi kaynağıyla birebir olmalı.

**Lighthouse puan için değil, hata bulmak için kullanıldı.** Yüklenirken sayfanın kaymasını ve her sayfadaki `favicon.ico` 404'ünü buldu; ikisi düzeltildi. SEO ve HTTPS puanları `http://box.lan` üzerinden sunulan çevrimdışı bir kutu için geçerli değil.

## CI

**amd64 imajı bir kez derleniyor; tarayıcı testleri kuşak başına iki parça.** Docker ve tarayıcı testi iş akışları birleşince tarayıcı testleri beş mimarinin testini bekliyordu, bir koşu 12–13 dakika sürüyordu. Şimdi yalnız amd64 imajını bekliyor ve 14 paralel iş olarak koşuyor (GitHub Free aynı anda 20'ye izin veriyor): aynı kapsamla **~8 dakika**.
