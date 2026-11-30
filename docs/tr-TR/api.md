# Panel API'si

[English](../en-US/api.md) · [Tüm belgeler](../README.md)

Yönetim paneli (`admin/`, Go) `/admin/api/` altında küçük bir JSON API sunar. Panel sayfası bunu kullanır; `curl` ile de çalışır. Önek `HAS_ADMIN_PREFIX` ile değiştirilebilir (varsayılan `/admin`).

## Her istek için kurallar

- **Oturum:** giriş `has_admin` çerezini yazar (`HttpOnly`, `SameSite=Strict`, yol `/admin`, 12 saat). Oturum çıkışta, 12 saat sonra ya da kullanıcının şifresi değişince kapanır.
- **Bir şey değiştiren istekler** (`POST`) için:
  - `Content-Type: application/json` ile JSON gövde gerekir; başka bir şey `415 json_required` alır;
  - istek başka bir siteden gelmemeli: tarayıcının `Sec-Fetch-Site: cross-site` başlığı `403 cross_origin` alır;
  - gövde en çok 64 KB olabilir.
- Kutunun adresi (IP, port, `box.lan`) hiç denetlenmez; panel kutuya hangi adresle gelinirse gelinsin çalışır.
- **Hatalı girişler:** bir IP'den 5 yanlış şifre (ya da kurulum kodu) sonrası her deneme bekler; bekleme 1 dakikadan başlar, her seferinde iki katına çıkar, en çok 15 dakika. Cevap `429 too_many_attempts` ve saniye cinsinden `wait` alanıdır. Başarılı giriş sayacı sıfırlar.
- **Her cevapta** `X-Frame-Options: DENY`, `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`, `Cache-Control: no-store` ve `frame-ancestors 'none'` içeren bir `Content-Security-Policy` var.

## Hatalar

```json
{"error_code": "wrong_password", "message": "Wrong password."}
```

`error_code` sabittir, programlar içindir; `message` İngilizce kısa açıklamadır. Panel sayfası her kod için seçili dilde kendi metnini gösterir (`www/home/has.js`, `admin.errors` bölümü); her kodun iki dilde de olduğuna bir test bakar.

| HTTP | `error_code` | Ne zaman |
|---|---|---|
| 400 | `bad_request` | Gövde geçerli JSON değil ya da biçimi yanlış |
| 400 | `invalid_name` | Kullanıcı adı 2–32 karakter değil (harf, rakam, `.`, `_`, `-`) |
| 400 | `short_password` | Şifre 10 karakterden kısa |
| 400 | `choose_content` | Hiçbir şey seçilmemiş (indirme, doğrulama) |
| 400 | `not_in_list` | Seçilen bir öğe `config/content.conf`'ta yok |
| 400 | `invalid_file` | Dosya adı düz bir `*.zim` adı değil (yol olamaz) |
| 401 | `login_required` | Geçerli oturum yok |
| 401 | `wrong_login` | Kullanıcı adı ya da şifre yanlış (olmayan kullanıcıda da aynı cevap) |
| 403 | `wrong_setup_code` | İlk kurulum kodu yanlış |
| 403 | `wrong_password` | Silmede şifre yanlış |
| 403 | `cross_origin` | İstek başka bir siteden geldi |
| 404 | `file_not_found` | Silinecek ya da doğrulanacak dosya diskte yok |
| 409 | `setup_done` | İlk kurulum zaten yapılmış |
| 409 | `busy` | Başka bir iş (indirme, doğrulama, kütüphane yenileme) çalışıyor |
| 415 | `json_required` | Gövde JSON değil |
| 429 | `too_many_attempts` | Çok fazla hatalı deneme; `wait` kaç saniye bekleneceğini söyler |
| 500 | `content_unreadable` | `config/content.conf` okunamadı |
| 500 | `server_error` | Diğer her şey |

## Uçlar

| Yöntem ve yol | Giriş | Ne yapar |
|---|---|---|
| `GET /admin/api/session` | hayır | Kurulum gerekiyor mu, kim giriş yapmış |
| `POST /admin/api/setup` | hayır | İlk kurulum: kurulum koduyla kullanıcıyı oluşturur |
| `POST /admin/api/login` | hayır | Giriş |
| `POST /admin/api/logout` | hayır | Çıkış |
| `GET /admin/api/status` | evet | Disk, ZIM dosyaları, içerik listesi, servisler |
| `GET /admin/api/job` | evet | Çalışan ya da son iş ve çıktısı |
| `POST /admin/api/download` | evet | Seçilenleri indirir |
| `POST /admin/api/verify` | evet | Bütün ya da seçilen ZIM'leri doğrular |
| `POST /admin/api/delete` | evet | Bir ya da seçilen ZIM'leri siler (şifre gerekir) |
| `POST /admin/api/job/stop` | evet | Çalışan işi durdurur |

Yanlış yöntem (ör. `GET /admin/api/delete`) `405` alır.

### `GET /admin/api/session`

```json
{"setup": true, "user": ""}
```

`setup: true` henüz kullanıcı olmadığı, sayfanın kurulum formunu göstereceği anlamına gelir. Girişten sonra `user` adı taşır.

### `POST /admin/api/setup`

```json
{"code": "k3v9q-…", "user": "admin", "password": "en-az-10-karakter"}
```

`200 {"user": "admin"}` ve oturum çerezi. Kod konteyner kaydında; `has-admin setup-code` de yazar. Kullanıldıktan sonra silinir. Hatalar: `wrong_setup_code`, `invalid_name`, `short_password`, `setup_done`, `too_many_attempts`.

### `POST /admin/api/login`

```json
{"user": "admin", "password": "…"}
```

`200 {"user": "admin"}` ve oturum çerezi. Hatalar: `wrong_login`, `too_many_attempts`.

### `POST /admin/api/logout`

Gövde `{}`. `200 {"ok": true}`; oturum sunucuda da silinir.

### `GET /admin/api/status`

```json
{
  "checked": "2026-11-30T10:00:00+03:00",
  "disk": {"total": 1000204886016, "free": 52613349376},
  "zims": [{"name": "wikibooks_tr_all_maxi_2026-09.zim", "size": 26889216, "sha256": true}],
  "content": [
    {"folder": "wikibooks", "prefix": "wikibooks_tr_all_maxi", "note": "Vikikitap…", "lang": "tr",
     "installed": "wikibooks_tr_all_maxi_2026-09.zim", "size": 26889216,
     "latest": "wikibooks_tr_all_maxi_2026-09.zim", "latestSize": 26889216}
  ],
  "services": {"services": {"kiwix": {"installed": true, "label": {"tr": "Kütüphane", "en": "Library"}, "url": "/home/reader.html#library"}}}
}
```

- `disk`: `/library` diskinin bayt cinsinden toplamı ve boşu.
- `zims`: `/library/zims/content`'teki dosyalar; yanında `.zim.sha256` varsa `sha256: true`.
- `content`: `config/content.conf`'un her satırı. O ön ekle başlayan dosya diskte varsa `installed` / `size`; Kiwix kataloğundan (`sizes.json`) `latest` / `latestSize`, sayfa böylece "yeni sürüm var" diyebiliyor.
- `services`: ana sayfanın okuduğu `services.json`'un aynısı.

### `GET /admin/api/job`

```json
{"name": "download", "items": ["wikibooks_tr_all_maxi"], "running": true,
 "started": "2026-11-30T10:01:00+03:00", "exitCode": 0,
 "lines": [">> wikibooks_tr_all_maxi_2026-09.zim indiriliyor / downloading (25 MB)", "######### 42.5%"]}
```

- `name`: `download`, `verify` ya da `library`.
- `items`: indirmenin kapsadığı ön ekler (sayfa satırları işaretlemek için kullanır).
- `lines`: betik çıktısının son 400 satırı. curl'ün ilerleme çubuğu yeni satır eklemez, kendi satırını yeniler. Son işin tam çıktısı `/library/has-admin/last-job.log`'da da tutulur.
- İş bitince: `running: false`, `finished` ve `exitCode` (`0` başarılı).

### `POST /admin/api/download`

```json
{"prefixes": ["wikibooks_tr_all_maxi", "nhs.uk_en_medicines"]}
```

`202 {"started": true}`. Yalnız `config/content.conf`'taki satırlar seçilebilir; bir ön ek bile bilinmiyorsa hiçbir şey başlamaz (`not_in_list`). İstekteki hiçbir metin betiğe gitmez. Pi'dekiyle aynı betik olan `scripts/download-content.sh`'yi çalıştırır.

### `POST /admin/api/verify`

`{}` bütün ZIM'leri, `{"files": ["a_2026-01.zim"]}` yalnız onları doğrular. `202 {"started": true}`. Hatalar: `choose_content` (boş liste), `invalid_file`, `file_not_found`, `busy`.

### `POST /admin/api/delete`

```json
{"files": ["a_2026-01.zim", "b_2026-01.zim"], "password": "…"}
```

`{"file": "a_2026-01.zim", …}` tek dosya siler. Giriş yapmış kullanıcının şifresi yeniden sorulur (yanlış denemeler giriş sınırına sayılır). Bir ad bile geçersiz ya da yoksa hiçbir şey silinmez. Her `.zim` ve `.zim.sha256`'sı silinir, sonra Kiwix kütüphanesi bir kez yenilenir. `200 {"removed": ["a_2026-01.zim", "b_2026-01.zim"]}`.

### `POST /admin/api/job/stop`

Gövde `{}`. `200 {"stopped": true}` (çalışan iş yoksa `false`). Betik ve alt süreçleri (curl) `SIGTERM` alır; durdurulan indirme bir sonraki seferde kaldığı yerden sürer.

## curl ile örnek

```bash
B=http://localhost:8080/admin/api
curl -c jar -H 'Content-Type: application/json' -d '{"user":"admin","password":"…"}' $B/login
curl -b jar $B/status
curl -b jar -H 'Content-Type: application/json' -d '{"prefixes":["nhs.uk_en_medicines"]}' $B/download
curl -b jar $B/job
```

## Komut satırı (`has-admin`)

| Komut | Ne yapar |
|---|---|
| `has-admin` | Sunucuyu başlatır (Docker kendisi başlatır) |
| `has-admin setup-code` | İlk kurulum kodunu yazar ya da kullanıcı zaten var der |
| `has-admin reset-password <ad>` | Şifreyi rastgele bir şifreyle sıfırlar ve yazar |
| `has-admin reset-password <ad> --stdin` | İstenen şifreyi koyar: terminalde iki kez, yazılan görünmeden sorar; borudan da okur |

Şifre değişince o kullanıcının açık oturumları kapanır. Docker'da: `docker compose exec has has-admin …`.

| Değişken | Varsayılan | Anlamı |
|---|---|---|
| `HAS_ADMIN_ADDR` | `127.0.0.1:8090` | Dinleme adresi (yalnız nginx arkasından) |
| `HAS_ADMIN_PREFIX` | `/admin` | Adres öneki |
| `HAS_ADMIN_DATA` | `/library/has-admin` | Kullanıcılar, oturumlar, kurulum kodu, son iş kaydı |
| `HAS_REPO` | `/opt/has` | `scripts/` ve `config/` klasörlerinin yeri |
| `HAS_LIBRARY` | `/library` | İçerik diski |
| `KIWIX_LIB_CMD` | `iiab-make-kiwix-lib` (Docker: `kiwix-library`) | Silme ya da indirmeden sonra Kiwix kütüphanesini yenileyen komut |
