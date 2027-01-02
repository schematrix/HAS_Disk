# Docker

## Türkçe

Raspberry Pi'si olmayanlar için: HAS ana sayfası, acil durum sayfası ve Kiwix (Vikipedi ve diğer ZIM arşivleri) tek bir konteynerde. Dizüstü, masaüstü, NAS, eski bilgisayar ya da Pi'de çalışır.

**Platformlar:** `linux/amd64`, `linux/arm64` (Pi 3/4/5 64 bit), `linux/arm/v7` ve `linux/arm/v6` (32 bit Pi, Pi Zero), `linux/386`. Not: yalnız Docker 29.4.2'de 386 imajı ağa çıkamaz; o sürümün güvenlik profili 32 bit x86'nın ağ çağrısını (`socketcall`) kapatıyordu ([moby/profiles#21](https://github.com/moby/profiles/pull/21)), 29.4.3'te geri alındı. Docker'ı güncellemek yeterli.

**İmajda olanlar:** ana sayfa (`www/home`), Kiwix (`kiwix-serve` 3.8.2), içerik indirme (`scripts/download-content.sh`, aynı `config/content.conf` listesi) ve çevrimdışı doğrulama (`scripts/verify-content.sh`).
**Olmayanlar:** Wi-Fi hotspot, captive portal, Kolibri, harita, IIAB yönetim paneli (yerine HAS yönetim paneli var). Bunlar Pi kurulumunda (`install.sh`) var. Docker'da cihazınızın kendi ağı kullanılır.

### Kullanım

```sh
git clone https://github.com/schematrix/HAS_Disk.git && cd HAS_Disk
docker compose up -d
docker compose exec has /opt/has/scripts/download-content.sh   # içerik indir (yarıda kalırsa tekrar çalıştır)
```

Ana sayfa: `http://<cihaz-ip>:8080/home/`. İndirme bitince Kiwix yeni içeriği yeniden başlatmadan görür.

- **Harici disk:** `HAS_LIBRARY=/mnt/ssd/library docker compose up -d` (ya da `.env` dosyasına `HAS_LIBRARY=...`).
- **Port:** `HAS_PORT=80 docker compose up -d`.
- **Kendi listeniz:** listeyi `library/` içine koyup `docker compose exec has /opt/has/scripts/download-content.sh /library/benim-listem.conf`.
- **Doğrulama:** `docker compose exec has /opt/has/scripts/verify-content.sh`.
- **Güncelleme:** `docker compose pull && docker compose up -d`.
- **Kendiniz derlemek için:** `docker compose up -d --build`.

### Yönetim paneli

`http://<cihaz-ip>:8080/admin/`: disk ve ZIM durumu, `config/content.conf` listesinden seçip indirme (ilerleme sayfada görünür), doğrulama, silme. İçerik dile göre ayrı tablolarda (Türkçe, İngilizce, çok dilli); gruplar arası birlikte seçilebilir, grubun hepsi tek tıkla seçilir; seçilenler indirilir, doğrulanır ya da silinir (silme şifreyle onaylanır); işi başlayan ya da silinen öğelerin seçimi kalkar. Türkçe ve İngilizce.

- **İlk kurulum:** ilk açılışta kurulum kodu kayıtlara yazılır (`docker compose logs has`); kodu bilen kişi yönetici hesabını oluşturur. Repoda varsayılan şifre yok.
- **Şifre sıfırlama:** `docker compose exec has has-admin reset-password <ad>` rastgele yeni şifre üretip yazar; kendi şifreniz için `docker compose exec has has-admin reset-password <ad> --stdin` (iki kez sorar, yazılan görünmez; betikte `echo 'yeni-sifre' | docker compose exec -T has has-admin reset-password <ad> --stdin`). Şifre değişince o kullanıcının açık oturumları kapanır.
- **Oturumlar** kutuda saklanır (`/library/has-admin/sessions.json`, yalnız root okur, içinde çerez değil özeti var): konteyner ya da kutu yeniden başlayınca oturum kapanmaz (12 saat geçerli).
- Giriş POST gövdesiyle yapılır, oturum çerezi `HttpOnly` + `SameSite=Strict`; 5 hatalı denemeden sonra bekleme süresi uzar. Panel betikleri çağırır, kendisi indirme yapmaz.

### Telefondan açılmıyorsa

Linux'ta (Pi, NAS, sunucu) ek ayar gerekmez: Docker portu güvenlik duvarına kendisi ekler. Windows ve macOS'ta Docker Desktop çalışır; işletim sisteminin güvenlik duvarı ilk seferde Docker Desktop için izin sorar. Bu izin uygulama başınadır, port başına değil; bir kez verilir.

- **Windows:** soru çıkmadıysa ya da reddedildiyse: Windows Güvenliği → Güvenlik duvarı ve ağ koruması → Bir uygulamaya güvenlik duvarından izin ver → **Docker Desktop Backend** için **Özel** kutusunu işaretleyin. Ev ağının Ayarlar → Ağ ve İnternet'te "Özel ağ" olarak görünmesi gerekir.
- **macOS:** Sistem Ayarları → Ağ → Güvenlik Duvarı → Seçenekler → Docker için "Gelen bağlantılara izin ver".
- Bilgisayarın kendisinde `http://localhost:8080/home/` açılıyor ama telefonda açılmıyorsa sebep budur. Kablosuz genişletici ya da misafir ağında "istemci yalıtımı" açıksa cihazlar birbirini göremez.

### Güvenlik

- Taban imaj Alpine 3.24.4 (sürüme sabit); Kiwix resmî statik ikili dosyaları sürüm + SHA-256 ile doğrulanıyor.
- Her derlemede `apk upgrade` çalışır; GitHub Actions imajı her hafta yeniden derler, güvenlik düzeltmeleri böyle gelir.
- `kiwix-serve` ve `nginx` root olmayan `has` kullanıcısıyla çalışır; kök dosya sistemi salt okunur, yetkilerin hepsi düşürülür (yalnız kullanıcı değişimi ve `/library`'ye yazma için üç yetki kalır), erişim kaydı tutulmaz.
- Yönetim paneli durursa yalnız panel 10 sn sonra yeniden başlar; ana sayfa ve Kiwix açık kalır.
- Kiwix yalnız konteyner içinde (127.0.0.1) dinler, dışarıya nginx üzerinden açılır.

### Test

`docker/test.sh` imajı `compose.yaml`'daki güvenlik ayarlarıyla açıp dener: ana sayfa ve yönlendirmeler, `services.json`, Kiwix, ilk kurulum, giriş, CSRF, hatalı girdiler, yeniden başlatmada oturum ve kullanıcının kalması, komut satırından şifre sıfırlama, süreçlerin root olmaması, yalnız 8080'in dışa açık olması, salt okunur kök, hatalı denemede bekleme. `--download` panelden küçük bir ZIM indirip doğrular ve siler (internet ister).

```sh
docker build -f docker/Dockerfile -t has-disk:test .
docker/test.sh has-disk:test --download
docker/test.sh has-disk:arm --platform linux/arm/v7   # QEMU ile / with QEMU
```

GitHub Actions her push'ta ve PR'da beş mimarinin hepsini ayrı ayrı derleyip bu betikle dener (arm64 ARM makinede, arm/v7 ve arm/v6 QEMU ile); amd64'te ayrıca indirme ve `compose.yaml` ile açılış denenir; hadolint ve `docker compose config` çalışır. İmaj yalnız bütün testler geçince ve yalnız `main`'den ya da `v*` etiketinden yayımlanır. Her iş, adında mimari, işletim sistemi ve Docker sürümü olan bir rapor bırakır (ör. `has-disk-armv7-ubuntu26.04-docker29.4.2`): `environment.txt` (makine, Docker, imajdaki Alpine/Kiwix/nginx sürümleri), `packages.txt`, `test.txt`, `container.log`.

## English

For people without a Raspberry Pi: the HAS homepage, the emergency page and Kiwix (Wikipedia and other ZIM archives) in one container. Runs on a laptop, desktop, NAS, old PC or a Pi.

**Platforms:** `linux/amd64`, `linux/arm64` (64-bit Pi 3/4/5), `linux/arm/v7` and `linux/arm/v6` (32-bit Pi, Pi Zero), `linux/386`. Note: only on Docker 29.4.2 the 386 image has no network; that version's security profile blocked the 32-bit x86 network call (`socketcall`) ([moby/profiles#21](https://github.com/moby/profiles/pull/21)), reverted in 29.4.3. Updating Docker is enough.

**Included:** homepage (`www/home`), Kiwix (`kiwix-serve` 3.8.2), content download (`scripts/download-content.sh`, same `config/content.conf` list) and offline verification (`scripts/verify-content.sh`).
**Not included:** Wi-Fi hotspot, captive portal, Kolibri, maps, IIAB admin console (the HAS admin panel replaces it). These come with the Pi install (`install.sh`). With Docker the device's own network is used.

### Usage

```sh
git clone https://github.com/schematrix/HAS_Disk.git && cd HAS_Disk
docker compose up -d
docker compose exec has /opt/has/scripts/download-content.sh   # download content (re-run to resume)
```

Homepage: `http://<device-ip>:8080/home/`. Kiwix picks up new content without a restart.

- **External disk:** `HAS_LIBRARY=/mnt/ssd/library docker compose up -d` (or put `HAS_LIBRARY=...` in `.env`).
- **Port:** `HAS_PORT=80 docker compose up -d`.
- **Your own list:** put it in `library/` and run `docker compose exec has /opt/has/scripts/download-content.sh /library/my-list.conf`.
- **Verify:** `docker compose exec has /opt/has/scripts/verify-content.sh`.
- **Update:** `docker compose pull && docker compose up -d`.
- **Build it yourself:** `docker compose up -d --build`.

### Admin panel

`http://<device-ip>:8080/admin/`: disk and ZIM status, pick items from `config/content.conf` and download them (progress shown on the page), verify, delete. Content is shown in one table per language (Turkish, English, multilingual); items can be selected across groups, a whole group with one click, and the selection downloaded, verified or deleted (deleting asks for the password again); items whose job started or that were deleted are unselected. Turkish and English.

- **First run:** a setup code is written to the logs on first start (`docker compose logs has`); whoever has the code creates the admin account. No default password in the repo.
- **Password reset:** `docker compose exec has has-admin reset-password <name>` prints a new random password; to set your own: `docker compose exec has has-admin reset-password <name> --stdin` (asks twice, typing is hidden; in a script: `echo 'new-password' | docker compose exec -T has has-admin reset-password <name> --stdin`). Changing a password ends that user's open sessions.
- **Sessions** are stored on the box (`/library/has-admin/sessions.json`, root-only, holds a hash, not the cookie), so they survive a restart of the container or box (valid for 12 hours).
- Login uses a POST body, the session cookie is `HttpOnly` + `SameSite=Strict`, and the wait grows after 5 failed attempts. The panel runs the scripts; it does not download anything itself.

### Not reachable from a phone

On Linux (Pi, NAS, server) nothing else is needed: Docker adds the port to the firewall itself. On Windows and macOS Docker Desktop runs it; the OS firewall asks once to allow Docker Desktop. The permission is per app, not per port, and is given once.

- **Windows:** if no prompt appeared or it was denied: Windows Security → Firewall & network protection → Allow an app through firewall → tick **Private** for **Docker Desktop Backend**. The home network should show as "Private" under Settings → Network & internet.
- **macOS:** System Settings → Network → Firewall → Options → "Allow incoming connections" for Docker.
- If `http://localhost:8080/home/` opens on the computer but not on a phone, this is the reason. With "client isolation" on a Wi-Fi extender or guest network, devices cannot see each other.

### Security

- Base image Alpine 3.24.4 (pinned by version); the official static Kiwix binaries are checked against a pinned SHA-256.
- `apk upgrade` runs on every build and GitHub Actions rebuilds the image weekly, so security fixes get in.
- `kiwix-serve` and `nginx` run as the non-root `has` user; the root filesystem is read-only, all capabilities are dropped except three (switching user and writing to `/library`), no access log.
- If the admin panel stops, only the panel restarts after 10 s; the homepage and Kiwix stay up.
- Kiwix only listens inside the container (127.0.0.1) and is exposed through nginx.

### Tests

`docker/test.sh` starts the image with the hardening from `compose.yaml` and checks: homepage and redirects, `services.json`, Kiwix, first-run setup, login, CSRF, bad input, sessions and users surviving a restart, CLI password reset, no process running as root, only port 8080 exposed, read-only root, the wait after failed attempts. `--download` downloads a small ZIM through the panel, verifies and deletes it (needs internet).

```sh
docker build -f docker/Dockerfile -t has-disk:test .
docker/test.sh has-disk:test --download
docker/test.sh has-disk:arm --platform linux/arm/v7   # with QEMU
```

On every push and PR, GitHub Actions builds each of the five platforms separately and runs this script (arm64 on an ARM runner, arm/v7 and arm/v6 under QEMU); amd64 also runs the download and a start with `compose.yaml`; hadolint and `docker compose config` run too. The image is published only after all tests pass, and only from `main` or a `v*` tag. Every job leaves a report named after the platform, OS and Docker version (e.g. `has-disk-armv7-ubuntu26.04-docker29.4.2`): `environment.txt` (runner, Docker, Alpine/Kiwix/nginx versions in the image), `packages.txt`, `test.txt`, `container.log`.
