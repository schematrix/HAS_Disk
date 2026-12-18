# Güvenlik

[English](../en-US/security.md) · [Tüm belgeler](../README.md)

## Kutu ne için

Kutu, kendi ağındaki insanlara içerik sunar (Pi'nin Wi-Fi erişim noktası ya da Docker makinesinin yerel ağı). **İnternetten erişilmek için tasarlanmadı.** Düz HTTP sunar: çevrimdışı bir kutunun `box.lan` için kullanabileceği bir sertifika yok.

| Risk | Ne yapılıyor |
|---|---|
| Ağdaki biri içeriği değiştirir ya da siler | Yalnız yönetim paneli yapabilir, o da girişten sonra; silme şifreyi yeniden sorar |
| Şifre tahmini | Bir IP'den 5 yanlış denemeden sonra 1 dakikadan 15 dakikaya kadar bekleme |
| Başka bir sitedeki sayfa tarayıcıya panelde iş yaptırır (CSRF) | JSON gövde zorunlu, `Sec-Fetch-Site: cross-site` reddedilir, `SameSite=Strict` çerez |
| Panel başka bir sitenin içinde gösterilir (clickjacking) | `X-Frame-Options: DENY`, CSP `frame-ancestors 'none'` |
| Şifrelerin diskten sızması | PBKDF2-SHA256, 600.000 tur ve rastgele tuz; oturumlar çerezin kendisi değil özeti olarak saklanır |
| Sunulmaması gereken dosyaların okunması | Web kökü `/library/www/html`; ZIM dosyaları, `library.xml` ve panel verisi bunun dışında; `../` yolları reddedilir |
| Bir servisteki hatanın sistemi ele geçirmesi | Docker'da: panel dışında root süreç yok, salt okunur kök dosya sistemi, `no-new-privileges`, yalnız `SETUID`, `SETGID`, `DAC_OVERRIDE` yetkileri |

**Wi-Fi:** panel şifresi ağda şifrelenmeden gider. Erişim noktasına şifre koyun (WPA2), trafiği yalnız ağa katılanlar görebilsin; modemde 8080 portunu dışarı açmayın.

## Hesaplar

- Varsayılan şifre yok. İlk hesap, kayda yazılan tek kullanımlık kurulum koduyla açılır; kod dosyasını yalnız root okuyabilir (`600`), kullanıldıktan sonra silinir.
- Panel verisi `/library/has-admin`'de (`700`): `users.json`, `sessions.json` (ikisi de `600`), kurulum kodu ve son iş kaydı.
- Oturum 12 saat sürer, çıkışta ve şifre değişince kapanır. Şifre sıfırlama web sayfasından değil, makineye erişimle yapılır (`has-admin reset-password`).

## Ne nerede çalışıyor (Docker)

| Süreç | Kullanıcı | Dinlediği yer |
|---|---|---|
| nginx | `has` (root değil) | `0.0.0.0:8080`, dışarıya açık tek port |
| kiwix-serve | `has` | `127.0.0.1:8081`, nginx arkasında |
| has-admin (panel) | root (indirme betiği `/library`'ye yazar) | `127.0.0.1:8090`, nginx arkasında |

Panel durursa yalnız panel yeniden başlar; ana sayfa ve Kiwix açık kalır.

## Kutu neyi kaydeder

- **Erişim kaydı yok:** nginx kimin hangi sayfayı açtığını kaydetmez (`access_log off`).
- Panel son işin çıktısını (`last-job.log`) ve oturumları tutar; ziyaretçi verisi yok.
- Docker'ın kendi kaydında açılış mesajları ve hatalar var (`docker compose logs has`).

## Kutu ne zaman dışarı bağlanır

Yalnız içerik için ve yalnız internet varsa:

| Ne zaman | Nereye | Neden |
|---|---|---|
| İçerik indirirken (elle ya da panelden) | `library.kiwix.org` (katalog), `download.kiwix.org` ve yansıları | En yeni sürümü bulmak, indirmek, SHA-256 değerini almak |
| Açılışta ve 6 saatte bir (Docker), kurulumda (Pi) | `library.kiwix.org` | Kesin boyutları tazelemek (`sizes.json`); internet yoksa bir şey gönderilmez, eski dosya kalır |
| İmaj derlenirken | `download.kiwix.org`, Alpine ve Go paket sunucuları, `library.kiwix.org` | Yalnız derlemede |

Telemetri yok, güncelleme denetimi yok, başka bir adres yok. İnternet yokken her şey çalışmaya devam eder.

## Tedarik zinciri

- Taban imaj sürüme sabit (`alpine:3.24.4`, `golang:1.27.3-alpine3.24`); kiwix-tools sürüme ve mimari başına SHA-256'ya sabit.
- Her derlemede `apk upgrade` Alpine'in güvenlik düzeltmelerini alır; imaj haftada bir yeniden derlenir.
- Panel yalnız Go'nun standart kütüphanesini kullanır (üçüncü taraf modül yok).
- GitHub Actions sürüm etiketlerine sabit; imaj yalnız `main`'den ya da `v*` etiketinden, bütün testler geçtikten sonra yayımlanır.

## Sorun bildirme

Depoda issue açın. Herkese açık olmaması gereken bir şeyse önce bakımcıya GitHub üzerinden doğrudan yazın.
