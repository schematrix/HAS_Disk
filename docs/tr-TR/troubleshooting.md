# Sorun giderme

[English](../en-US/troubleshooting.md) · [Tüm belgeler](../README.md)

Pi'de sağlık kontrolüyle (`./scripts/status.sh`), Docker'da konteynerin durumuyla (`docker compose ps`, `docker compose logs has`) başlayın. Çıktılarının anlamı [rehberde](./guide.md#kutuyu-denetleme).

## Docker

**Sayfa bilgisayarda açılıyor, telefonda açılmıyor.**
Linux'ta başka bir şey gerekmez: Docker portu güvenlik duvarına kendisi ekler. Windows ve macOS'ta işletim sisteminin güvenlik duvarı Docker Desktop'a bir kez izin vermeli:
- Windows: Windows Güvenliği → Güvenlik duvarı ve ağ koruması → Bir uygulamanın güvenlik duvarından geçmesine izin ver → **Docker Desktop Backend** için **Özel**'i işaretleyin; ev ağı Ayarlar → Ağ ve İnternet altında "Özel" olmalı.
- macOS: Sistem Ayarları → Ağ → Güvenlik Duvarı → Seçenekler → Docker için gelen bağlantılara izin verin.
- Misafir ağlar ve "istemci yalıtımı" açık Wi-Fi genişleticiler cihazların birbirini görmesine izin vermez.

**`docker compose up -d` imajı indiremediğini söylüyor.**
İmaj, Docker işi birleştirildikten sonra yayımlanacak. O zamana kadar derleyin: `docker compose up -d --build`.

**Konteyner sürekli yeniden başlıyor ya da `(unhealthy)`.**
`docker compose logs has` nedenini gösterir. kiwix-serve ya da nginx durursa konteyner durur ve Docker yeniden başlatır; duran panel kendiliğinden yeniden başlar, neden o olmaz.

**386 imajının ağı yok.**
Yalnız Docker 29.4.2'de: o sürümün güvenlik profili 32 bit x86'nın ağ çağrısını kapatıyordu ([moby/profiles#21](https://github.com/moby/profiles/pull/21)). Docker'ı güncelleyin (29.4.3 ya da sonrası).

**8080 portu dolu.** `HAS_PORT=8081 docker compose up -d`.

## Yönetim paneli

**Şifremi unuttum.** `docker compose exec has has-admin reset-password <ad>` (rastgele) ya da `… --stdin` (kendi şifreniz). Bkz. [yönetim paneli](./admin-panel.md#şifreyi-unuttum).

**"Çok fazla deneme. N sn sonra tekrar deneyin."** Bu cihazdan 5 yanlış şifre; yazan süre kadar bekleyin (en çok 15 dakika). Başarılı giriş sayacı sıfırlar.

**"Başka bir iş çalışıyor; bitmesini bekleyin."** Aynı anda tek indirme, doğrulama ya da kütüphane yenileme çalışır. Bekleyin ya da İş bölümünde **Durdur**'a basın.

**İndirme başarısız (satırda "İndirilemedi").** İş bölümünde `!!` ile başlayan satır var; anlamları [rehberde](./guide.md). İndirmeyi yeniden başlatmak kaldığı yerden sürdürür.

**Kurulum kodu kayıtta yok.** Kullanıcı zaten var (`docker compose exec has has-admin setup-code` bunu söyler). O kullanıcının şifresini sıfırlayın.

## Ana sayfa ve okuyucu

**Bir kitap listede ama "Henüz yüklenmedi" yazıyor.** ZIM'i cihazda yok ya da Kiwix kataloğundaki adı değişmiş. Panelden ya da `download-content.sh` ile indirin.

**Eski bir tarayıcıda kitaplık sayfası boş kalıyor.** Kiwix'in kitaplık sayfası eski tarayıcılarda (ör. Chrome 102, Safari 15) listeyi çizemiyor; birkaç saniye sonra okuyucu cihazdaki kitapları kendisi listeler.

**"Tüm kaynaklar" araması tek dilde sonuç gösteriyor.** Kiwix farklı dillerdeki kitaplarda birlikte arama yapmaz; okuyucu "Tüm kaynaklar"ın yanında seçilen dilde arar ([kiwix/libkiwix#1434](https://github.com/kiwix/libkiwix/issues/1434)).

**Kitap koleksiyonları (Su Arıtma, Düğümler, Gıda, Afet Sonrası, Tıp) hep yükleniyor.** Kitap listelerini tarayıcının yerel veritabanında tutarlar. iPhone Safari gizli sekmeleri ve bağlanma (captive portal) penceresi bunu engeller; normal bir Safari sekmesinde açın.

**Yeni indirilen kitap görünmüyor.** Kiwix kataloğu 10 saniye önbellekte; sayfayı yenileyin. Yine görünmüyorsa kütüphaneyi yenileyin: Pi `sudo iiab-make-kiwix-lib`, Docker `docker compose exec has kiwix-library`.

## Raspberry Pi

**Kurulumdan sonra `ssh kullanici@hostname.local` çalışmıyor.** Internet-in-a-Box Pi'nin adını `box` yapar: `ssh kullanici@box.local` ya da IP adresi (bilgisayarda `arp -a` ya da modemin cihaz listesi).

**Erişim noktası görünmüyor.** Ethernet ile bağlanın, `sudo iiab-diagnostics`'e bakın ve kurulumun bittiğinden emin olun: `/etc/iiab/install-flags/iiab-complete` olmalı.

**Kayıtta "invalid WPA passphrase length".** Wi-Fi şifresi 8–63 karakter olmalı. `/etc/iiab/local_vars.yml`'deki `hostapd_password` ile `/etc/hostapd/hostapd.conf`'taki `wpa_passphrase`'i düzeltin, sonra `sudo systemctl restart hostapd`.

**Cihazlar "şifre yanlış" diyor ya da birkaç saniyede kopuyor.** Genelde erişim noktası köprüsü `br0` kapalıdır (`ip -br addr show br0`, `bridge link`). Çözüm [README](../../README.md#sorun-giderme)'de.

**Harita indirmeleri "connection reset by peer" ile düşüyor.** Harita sunucusu bazı ülkelerde (ör. Türkiye) engelli. README'de indirme için Cloudflare WARP'ın nasıl kullanılacağı var.

**Disk dolu ya da salt okunur.** Ana sayfanın üstündeki kırmızı uyarı `disk-health.sh`'den gelir. `sudo ./scripts/disk-health.sh` ile bakın; listeden içerik çıkarın ya da daha büyük disk kullanın; salt okunur yeniden bağlanma genelde dosya sistemi hatası demektir (disk bağlı değilken `fsck` çalıştırın).

**Düşük voltaj uyarısı.** 5V/5A güç kaynağı kullanın; zayıf kaynak ya da akü diski bozabilir.

**Eski ana sayfaya dönüş:** `sudo cp /library/www/html/home/index.html.iiab-original /library/www/html/home/index.html`
