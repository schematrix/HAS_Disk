# Kurulum ve güncelleme rehberi

[English](../en-US/guide.md) · [Tüm belgeler](../README.md)

HAS_Disk iki yolla çalışır:

| | Raspberry Pi (Internet-in-a-Box) | Docker |
| --- | --- | --- |
| Kimin için | Kutunun kendisi olacak bir Pi 5: Wi-Fi erişim noktası, harita, Kolibri | Docker çalışan herhangi bir bilgisayar: PC, dizüstü, NAS, 64 bit Pi |
| Wi-Fi erişim noktası | Var, kurulum betiği kurar | Yok; bilgisayarın kendi ağı kullanılır |
| Harita, Kolibri, IIAB paneli | Var | Yok |
| Yönetim paneli (`/admin`) | IIAB paneli | HAS paneli ([yönetim paneli](./admin-panel.md)) |
| Kurulum süresi | 30–60 dk + içerik indirme | Birkaç dakika + içerik indirme |

İkisi de aynı betikleri (`scripts/`), aynı içerik listesini (`config/content.conf`) ve aynı klasör düzenini (`/library`) kullanır.

Betikler her mesajı Türkçe ve İngilizce yazar (`Türkçe / English`); aşağıdaki tablolarda Türkçe kısmı var.

## Raspberry Pi

Donanım listesi [README](../../README.md#donanım)'de. 1–5. adımlar internet ister.

### 1. İşletim sistemi

[Raspberry Pi Imager](https://www.raspberrypi.com/software/) ile SD karta **Raspberry Pi OS Lite (64-bit)** yazın. Imager'ın ayarlarında SSH'yi açın, kullanıcı adı ve şifre belirleyin. SSD takılıyken Pi'yi açın ve Ethernet ile modeme bağlayın.

### 2. Depoyu indirin

```bash
sudo apt update && sudo apt full-upgrade -y
sudo apt install -y git
git clone https://github.com/schematrix/HAS_Disk.git
cd HAS_Disk
chmod +x install.sh scripts/*.sh
```

Deponun eski adı `HAS_Prepper_Disk`; GitHub eski adresi yeni adrese yönlendiriyor.

### 3. SSD'yi `/library`'ye bağlayın

Diski `lsblk` ile bulun (genelde `nvme0n1`), sonra:

```bash
sudo ./scripts/setup-ssd.sh /dev/nvme0n1
```

| Çıktı | Anlamı |
| --- | --- |
| `!!! /dev/nvme0n1 ext4 değil (…). Formatlanacak ve ÜZERİNDEKİ HER ŞEY SİLİNECEK.` | Diskte başka bir dosya sistemi var. Betik formatlamadan önce sorar; diskte gerekli veri varsa hayır deyin. |
| `Uyarı: /library boş değil, içindekiler SSD bağlanınca gizlenecek` | SD karttaki `/library` içindeki dosyalar SSD bağlıyken görünmez (silinmez). |
| `UUID=…  /library  ext4  defaults,noatime,nofail  0  2` | `/etc/fstab`'a eklenen satır; `nofail` SSD takılı değilse de Pi'nin açılmasını sağlar. |
| `Tamam: /dev/nvme0n1 -> /library` | Bağlandı, her açılışta yeniden bağlanacak. |
| `/dev/nvme0n1 zaten /library altında bağlı` | Yapılacak bir şey yok. |

### 4. Kurulum

```bash
sudo ./install.sh
```

Betik Wi-Fi adını ve şifresini (8–63 karakter) sorar, ayarları yazar ve Internet-in-a-Box'ı kurar. **Pi yeniden başlarsa ya da kurulum durursa aynı komutu yeniden çalıştırın;** kaldığı yerden sürer.

| Çıktı | Anlamı |
| --- | --- |
| `Uyarı: /library ayrı bir diske bağlı değil. İçerikler SD karta yazılır.` | 3. adım atlanmış. Devam edilebilir (sorar), ama büyük içerik SD kartı doldurur. |
| `Ayarlar yazıldı: /etc/iiab/local_vars.yml` | Wi-Fi adı, şifresi ve `config/iiab-overrides.yml`'deki ayarlar yazıldı. |
| `Pi yeniden başlarsa tekrar çalıştır: sudo ./install.sh` | Kurulum sırasında beklenen bir durum. |
| `İçerikler henüz indirilmediyse ZIM uyarıları normaldir` | Sondaki sağlık kontrolü eksik ZIM dosyalarından yakınır; 5. adımdan önce bu normal. |

Internet-in-a-Box kendisi üç şey sorar: `iiab-admin` kullanıcısı için şifre (`http://<pi-ip>/admin` için, bir yere yazın), bir şey ters giderse komutu yeniden çalıştıracağınızı onaylamak için bir tuş ve sonda yeniden başlatmak için Enter. Yeniden başladıktan sonra `sudo ./install.sh`'yi bir kez daha çalıştırın; biten kısmı atlar, ana sayfayı kurar.

### 5. İçerik indirme

Ne indirileceğini `config/content.conf`'ta seçin ([içerik ekleme](./adding-content.md)), sonra:

```bash
sudo ./scripts/download-content.sh
```

Varsayılan liste yaklaşık 160 GB ister, saatler sürebilir. İndirme yarıda kalırsa betiği yeniden çalıştırın, kaldığı yerden sürer. Her satır için Kiwix kataloğunda en yeni sürüme bakar, boş yere bakar (5 GB boş bırakır, `RESERVE_GB`), kaldığı yerden indirir ve SHA-256 değerini doğrular.

| Satır başı | Anlamı |
| --- | --- |
| `>> Kiwix kataloğu alınıyor` / `>> … indiriliyor (… MB)` | İş başlıyor: katalog sorgusu ya da boyutuyla bir indirme. Ardından ilerleme çubuğu gelir. |
| `== … zaten var` | O sürüm diskte zaten var, bir şey indirilmedi. |
| `sha256 hesaplanıyor` / `sha256 doğru` | İndirilen dosya yayıncının sağlama toplamıyla aynı. |
| `Uyarı: … için .sha256 yayımlanmamış, doğrulanmadan kabul edildi` | Kiwix bu dosya için sağlama toplamı yayımlamamış; dosya tutuldu ama doğrulanmadı. |
| `OK … tamamlandı` | İndirildi, doğrulandı ve yerine kondu. |
| `-- eski sürüm siliniyor …` | Yeni sürüm geldi; eski dosya ve `.sha256`'sı silindi. |
| `-- eski yarım indirme siliniyor …` | Eski bir sürümün yarım kalmış indirmesi silindi. |
| `!! … bulunamadı` | `content.conf`'taki ad değişmiş ya da kaldırılmış. [download.kiwix.org/zim](https://download.kiwix.org/zim/)'e bakın. |
| `!! … için yer yok: gerekli … MB + 5 GB pay, boş … MB` | Atlandı. Yer açın ya da listeden çıkarın. |
| `!! … indirilemedi (tekrar çalıştır)` | Ağ sorunu. Betiği yeniden çalıştırın. |
| `!! … sha256 uyuşmuyor, bozuk dosya silindi` | Dosya bozuk inmiş, silindi. Betiği yeniden çalıştırın. |
| `!! Katalog alınamadı, klasör listesine düşülüyor` | Katalog cevap vermedi; betik dosyaları indirme klasörlerinden buluyor. |
| `>> Kiwix kütüphanesi güncelleniyor` | Kütüphane yeniden kuruluyor, yeni kitaplar yeniden başlatmadan görünür. |

Her şey başarılıysa çıkış kodu `0`, en az bir öğe başarısızsa `1` (diğerleri yine biter).

`/library` için SSD ayarlanmış ama bağlı değilse betik indirmeden önce durur: SSD'yi takın, `sudo mount /library` çalıştırın ve yeniden deneyin.

### 6. Harita

`http://<pi-ip>/admin` adresini açın (kullanıcı `iiab-admin`), **Install Content** menüsünün harita bölümünden bölgeleri seçin.

### 7. Kullanım

Oluşturduğunuz Wi-Fi ağına bağlanın ve **<http://box.lan/home>** adresini açın.

### Kutuyu denetleme

```bash
./scripts/status.sh
```

Yalnız okur, `sudo` istemez. Her satır `OK` (sorun yok) ya da `!!` (sorun, yanında çözümü) ile başlar: boş yer, `/library` diski, web / Kiwix / erişim noktası / DHCP servisleri, erişim noktası köprüsü, eksik ya da yarım ZIM'ler, Kiwix kütüphanesinde olmayan ZIM'ler, CPU sıcaklığı ve düşük voltaj. Son satır `Her şey yolunda` ya da `N sorun bulundu` der; çıkış kodu `0` ya da `1`, cron'dan da çalışabilir. Çözümler [sorun giderme](./troubleshooting.md)'de.

```bash
sudo ./scripts/disk-health.sh
```

Diski ve güç kaynağını denetler (kendiliğinden de 6 saatte bir). `OK disk ve güç sağlıklı` ya da `!!` satırları; aynı uyarılar ana sayfanın üstünde kırmızı görünür.

```bash
./scripts/verify-content.sh                  # /library/zims/content
./scripts/verify-content.sh /media/yedek     # başka bir klasör ya da tek bir .zim
```

Her ZIM'i internetsiz, kaydedilmiş `.zim.sha256` ile (yoksa `zimcheck` ile: `sudo apt install zim-tools`) denetler. Her dosya için `>> Doğrulanıyor: …`, hata için `!!` ve sonda `N ZIM kontrol edildi, M hata`. Çıkış kodu `0` hepsi sağlam, `1` bir denetim başarısız, `2` denetim başlayamadı (ör. tamamlanmış ZIM yok).

## Docker

Compose v2'li Docker gerekir (`docker compose version`). Mimariler: `linux/amd64`, `linux/arm64`, `linux/arm/v7`, `linux/arm/v6`, `linux/386`.

### Başlatma

```bash
git clone https://github.com/schematrix/HAS_Disk.git && cd HAS_Disk
docker compose up -d --build
```

`--build` imajı sizin makinenizde derler (birkaç dakika). İmaj `ghcr.io/schematrix/has-disk`'te yayımlanınca `docker compose up -d` onu indirir.

Ana sayfa: `http://<cihaz-ip>:8080/home/`. İçerik `compose.yaml`'ın yanındaki `./library` klasörüne gider.

| Ayar | Örnek | Ne yapar |
| --- | --- | --- |
| `HAS_PORT` | `HAS_PORT=80 docker compose up -d` | Makinedeki port (varsayılan 8080). |
| `HAS_LIBRARY` | `HAS_LIBRARY=/mnt/ssd/library docker compose up -d` | İçeriğin ve panel verisinin tutulduğu yer (varsayılan `./library`). |
| `NGINX_WORKERS` | `compose.yaml`'da `environment:` altında | nginx işçi sayısı; varsayılan çekirdek sayısı, en çok 4. |

Bunlar `compose.yaml`'ın yanındaki `.env` dosyasına da yazılabilir.

### İlk giriş

```bash
docker compose logs has | grep "setup code"
```

```
2026/11/30 10:00:00 İlk kurulum: /admin/ adresinde kullanıcı oluşturun. Kurulum kodu / first-run setup code: k3v9q-…
```

`http://<cihaz-ip>:8080/admin/` adresini açın, kodu girin, kullanıcı adı ve şifre belirleyin. Kod bir kez çalışır, sonra silinir. `docker compose exec has has-admin setup-code` kodu yeniden yazar (ya da kullanıcı zaten var der). Ayrıntı: [yönetim paneli](./admin-panel.md).

### İçerik indirme

Panelden (seçin, **Seçilenleri indir**) ya da:

```bash
docker compose exec has /opt/has/scripts/download-content.sh
```

Çıktı Pi'dekiyle aynı (yukarıdaki tablo). Kiwix yeni kitapları yeniden başlatmadan görür.

### Denetleme

```bash
docker compose ps                                          # STATUS: Up … (healthy)
docker compose exec has /opt/has/scripts/verify-content.sh
docker compose logs has                                    # nginx, Kiwix ve panel mesajları
```

`(healthy)` ana sayfanın konteyner içinde cevap verdiği anlamına gelir. `(unhealthy)` birkaç dakikadır cevap vermediği anlamına gelir; kayda bakın.

## Güncelleme

| Ne | Raspberry Pi | Docker |
| --- | --- | --- |
| HAS (ana sayfa, betikler, panel) | `cd HAS_Disk && git pull && sudo ./scripts/install-homepage.sh` | `git pull && docker compose up -d --build` (yayımlanan imajla: `docker compose pull && docker compose up -d`) |
| İçerik | `sudo ./scripts/download-content.sh` | `docker compose exec has /opt/has/scripts/download-content.sh` ya da panel |
| Internet-in-a-Box | [Internet-in-a-Box belgelerine](https://wiki.iiab.io/go/FAQ) bakın | — |

İçerik güncellemesi ilk indirmeyle aynı betikle yapılır: `== … zaten var` güncel demek; yeni sürüm indirilip doğrulanınca eski dosya silinir (`-- eski sürüm siliniyor`). Katalogda daha yeni dosya varsa panel "yeni sürüm var" gösterir.

Docker'da güncellemede konteyner yenilenir, ama `./library` içindeki her şey kalır: ZIM dosyaları, kullanıcılar ve oturumlar (`library/has-admin`).

## Yedekleme ve taşıma

- Kutunun tuttuğu her şey `/library` altında (Docker'da `HAS_LIBRARY` klasörü): `zims/content/` (ZIM dosyaları ve `.zim.sha256`'ları), `has-admin/` (panel kullanıcıları), `www/html/home/` (ana sayfa, açılışta yeniden yazılır).
- Her `.zim`'i `.zim.sha256`'sıyla birlikte kopyalayın, sonra kopyayı internetsiz denetleyin: `./scripts/verify-content.sh /kopyanın/yolu`.
- Docker kutusunu taşımak için durdurun (`docker compose down`), `library` klasörünü kopyalayın, yeni makinede başlatın.

## Kaldırma

- Docker: `docker compose down` konteyneri durdurur ve kaldırır; `./library` kalır. İçeriği de silmek için o klasörü silin.
- Pi, eski ana sayfaya dönüş: `sudo cp /library/www/html/home/index.html.iiab-original /library/www/html/home/index.html`

## Kaynaklar

- [Internet-in-a-Box](https://github.com/iiab/iiab) ve [SSS](https://wiki.iiab.io/go/FAQ)
- [Kiwix](https://kiwix.org), [kiwix-serve](https://wiki.kiwix.org/wiki/Kiwix-serve), ZIM dosyaları: [download.kiwix.org/zim](https://download.kiwix.org/zim/)
- [Raspberry Pi Imager](https://www.raspberrypi.com/software/)
- [Docker Compose](https://docs.docker.com/compose/)
