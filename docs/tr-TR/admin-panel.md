# Yönetim paneli

[English](../en-US/admin-panel.md) · [Tüm belgeler](../README.md)

HAS yönetim paneli Docker imajında `http://<cihaz-ip>:8080/admin/` adresinde çalışır. İçeriği Pi'dekiyle aynı betiklerle indirir, doğrular ve siler. Pi'de `/admin`'de Internet-in-a-Box paneli var; HAS paneli orada henüz kurulmuyor. Sayfanın arkasındaki API: [panel API'si](./api.md).

## İlk kurulum

1. Kurulum kodunu alın: `docker compose logs has | grep "setup code"` ya da `docker compose exec has has-admin setup-code`.
2. `/admin/` adresini açın, kodu girin, kullanıcı adı (2–32 karakter: harf, rakam, `.`, `_`, `-`) ve şifre (en az 10 karakter) belirleyin.
3. Giriş yapılmış olur. Kod silinir, bir daha kullanılamaz; varsayılan şifre yok.

## Giriş ve çıkış

- Oturum 12 saat sürer, konteyner yeniden başlasa da kalır. Üstteki **çıkış** oturumu sunucuda da kapatır.
- Aynı cihazdan 5 yanlış şifreden sonra panel bekletir (1 dakika, her seferinde iki katı, en çok 15 dakika); sayfa ne kadar bekleneceğini yazar.

### Şifreyi unuttum

```bash
docker compose exec has has-admin reset-password admin            # şifreyi rastgele bir şifreyle sıfırlar ve yazar
docker compose exec has has-admin reset-password admin --stdin    # istediğiniz şifreyi iki kez sorar (yazılan görünmez)
```

İkisi de kullanıcının açık oturumlarını kapatır.

## Sayfa

| Bölüm | Ne gösterir |
|---|---|
| **Durum** | Diskte dolu / boş / toplam, ZIM dosyalarının sayısı ve boyutu, son kontrol zamanı |
| **Servisler** | Her servis modülü (Kiwix, harita, Kolibri, yönetim): kurulu mu, kuruluysa bağlantısı |
| **İçerik** | `config/content.conf`'un her satırı, dile göre ayrı tablolarda (Türkçe, İngilizce, çok dilli) |
| **İş** | Çalışan ya da son iş (indirme, doğrulama, kütüphane yenileme) ve çıktısı |

### İçerik tablosu

Her satırda: ZIM adı, klasörü ve Kiwix kataloğundaki en yeni boyutu, `content.conf`'taki not, cihazda olup olmadığı (dosya adı ve boyutu). Katalogda cihazdakinden yeni bir dosya varsa satırda **Yeni sürüm var** yazar.

- Satırları işaretleyin ya da bir dilin tamamını seçmek için grup başlığını işaretleyin. Seçim gruplar arasında yapılabilir, sayfa kendini yenilese de kalır.
- **Seçilenleri indir**: seçilen her öğenin en yeni sürümünü indirir (yarıda kalırsa kaldığı yerden).
- **Seçilenleri doğrula**: seçilenlerden cihazda olanları SHA-256 ile denetler; **Hepsini doğrula**: bütün dosyaları.
- **Seçilenleri sil** / satırdaki **Sil**: dosyaları listeleyen bir pencere açar ve şifrenizi yeniden sorar. Dosyalardan biri yoksa hiçbiri silinmez.

İş başlayınca ya da silme bitince o işaretler kalkar; böylece bir şey yanlışlıkla iki kez indirilmez.

### İş sürerken

- İndirilen satırlarda **Sırada**, **İndiriliyor 42.5%**, **İndirildi** ya da **İndirilemedi (ayrıntı İş bölümünde)** yazar.
- Sayfanın altındaki bildirim indirme başlayınca ve indirme ya da doğrulama bitince ya da hatayla sonlanınca çıkar. **×** ile kapanır; birkaç saniye sonra kendiliğinden de kapanır (hatalar daha uzun kalır). Ekran okuyucu duyurur.
- Aynı anda tek iş çalışır; başka bir iş "Başka bir iş çalışıyor; bitmesini bekleyin." uyarısı alır.
- **Durdur** çalışan işi bitirir. Durdurulan indirme bir sonraki seferde kaldığı yerden sürer.

## Dil ve tema

Üstte TR / EN ve tema (sistem, koyu, açık); seçim ana sayfa, okuyucu ve acil sayfasıyla ortak.

## Panelin yapmadıkları

- Servis kurmaz ya da kaldırmaz (harita, Kolibri); bkz. [kararlar](./decisions.md).
- `content.conf`'u düzenlemez; içerik [içerik ekleme](./adding-content.md)'deki gibi eklenir.
- Sayfadan birden çok kullanıcı yönetmez; ikinci bir kullanıcı yalnız `has-admin reset-password <ad>` ile şifresi konarak eklenebilir.
