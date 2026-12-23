# HAS Fener

**[Türkçe](#türkçe) · [English](#english)**

![Telefon sayfası ve Kriz Masası, benzetimden / phone page and crisis board, from the simulation](ekran.png)

## Türkçe

HAS Fener, kutunun Wi-Fi'ının yetişmediği yerlere konan küçük, pilli bir cihazdır. Şebeke çökse de sıradan bir telefon ona bağlanıp yardım isteyebilir. Uygulama, hesap, SIM ya da internet gerekmez.

```
telefon ──Wi-Fi──> Fener "Okul bahçesi" ──LoRa──> Fener "Cami" ──LoRa──> merkez fener ──USB──> kutu
   ^                                                                                            │
   └────────────── "EKİP YOLDA · 15 dk içinde oradayız" <───────────── Kriz Masası sayfası <────┘
```

1. Telefon şifresiz **ACIL YARDIM <yer>** ağına bağlanır, sayfa kendiliğinden açılır (açılmazsa tarayıcıya `4.3.2.1`).
2. Kişi "Enkaz altındayım", "Yaralı var", "Su / yiyecek lazım" gibi bir düğmeye basar; kişi sayısını ve notu ekler.
3. Fener çağrıyı önce kendi hafızasına yazar, sonra telsizle kutuya yollar. Yetişmezse aradaki fenerler aktarır.
4. Kutudaki **Kriz Masası** çağrıyı konumuyla gösterir. Görevli "Ekip yola çıktı" deyince bu, arayanın telefonunda görünür.

Telefon yalnız gerçekten olanı söyler: çağrı kutuya yazılmadan "ulaştı", görevli basmadan "ekip yolda" demez. Kutu kapalıysa, aradaki fener ölürse ya da elektrik kesilirse çağrı fenerde bekler ve yol açılınca kendiliğinden gider. Telefonu olmayan biri fenerin PRG düğmesini 3 saniye basılı tutarak da çağrı gönderebilir.

### Henüz denenmeyenler

Yazılım gerçek derleyiciyle derlendi ve bütün zincir benzetimde uçtan uca denendi, ama **gerçek kartlarda henüz çalıştırılmadı**. Telsiz menzili, pil süresi, gerçek telefonlarda sayfanın kendiliğinden açılması ve kasanın ölçüleri bilinmiyor. Gerçek bir afette güvenmeden önce kendi mahallende dene. Fener 112'nin yerine geçmez: telefon çekiyorsa önce 112.

### Malzeme

| Parça | Not |
|---|---|
| Heltec WiFi LoRa 32 **V3**, 863–928 MHz | Fener başına bir tane. En az iki: biri kutuya USB ile takılır (merkez), biri sahaya |
| 868 MHz anten | **Anten takılmadan cihaza elektrik verme**, telsiz bozulabilir |
| Korumalı 18650 pil ve yuvası | Kartın pil soketi 1,25 mm 2 bacaklıdır. **Kutuplarını ölç**: hazır kablolarda ters olabiliyor. Powerbank da olur |
| Kasa (isteğe bağlı) | `kasa/fener-kasa.scad`, OpenSCAD ile. Önce kartını ölç; henüz basılmadı |

### Kurulum

**1. Yazılımı al.** GitHub'da **Actions → HAS Fener** altındaki son başarılı çalışmanın `fener-yazilim` dosyasını indirip aç. Kendin derlemek için [aşağıya](#geliştirme) bak.

**2. Merkezi hazırla.** Bir feneri kutuya USB ile tak:
```bash
sudo apt install -y esptool
sudo ./scripts/fener.sh yaz /dev/ttyUSB0 ~/fener-yazilim
sudo ./scripts/fener.sh kur /dev/ttyUSB0
sudo ./scripts/install-homepage.sh
```
`kur` sana Kriz Masası'nın **PIN'ini bir kez** gösterir, not al. `fener.sh` başka bir seri aygıtı (örneğin Meshtastic telsizini) sen seçmeden açmaz.

**3. Öbür fenerleri eşle.** Her birini boş bir USB'ye tak, yazılımı yükle, adını ve konacağı yerin konumunu ver:
```bash
sudo ./scripts/fener.sh yaz /dev/ttyUSB1 ~/fener-yazilim
sudo ./scripts/fener.sh ekle "Okul bahçesi" 37.5812 36.9290
```
Eşleme, fenere ağın şifreleme anahtarını yazar. Eşlenmemiş fener çağrı alır ama iletemez ve bunu sayfada açıkça söyler.

**4. Yerleştir.** Yükseğe ve açığa koy, anten dik dursun. İki fenerin birbirini duyduğunu Kriz Masası'nda "Son ses" ve sinyal bilgisinden gör; duymuyorsa araya bir tane daha koy. Afetten önce yerleştirip dene.

**5. Kullan.** Kutunun Wi-Fi'ından **http://box.lan/home/masa.html**. Bütün komutlar: `./scripts/fener.sh`

### Sınırlar

- **Yavaş ve dar bir hat.** Sesli görüşme ya da fotoğraf yok. Bir fener aynı anda en çok 32 çağrı saklar.
- **Benzetimde** 10 fener ve 40 çağrıyla bütün çağrılar ulaştı (yarısı 3 saniyede, %90'ı 20 saniyeden kısa sürede). 30 fener ve 200 çağrıda da hepsi ulaştı ama ortanca süre 5 dakikaya çıktı. Çok zor arazide tek aktarıcı ölünce çağrıların dörtte üçü ulaşamadı. Bu yüzden aralarda yedek fener bırak. Sayılar varsayılan bir yayılım modelinden gelir, ölçüm değildir.
- **Pil:** kart Wi-Fi ağı yayınlarken üreticinin verisine göre ~150 mA çeker. 3000 mAh pil kabaca 15–20 saat eder; ölçülmedi.
- **Ağ herkese açık:** afette şifre sorulmasın diye. Yani biri asılsız çağrı da gönderebilir. Telefon başına yeni çağrı 10 dakikada 4 ile sınırlıdır, ama son kararı görevli verir.
- **Gizlilik:** fenerler arası telsiz şifrelidir (AES-128-CCM). Telefonla fener arasındaki Wi-Fi şifresizdir. Bir fener çalınırsa içindeki ağ anahtarı okunabilir; o zaman `sudo ./scripts/fener.sh kaldir`, sonra yazdırdığı `rm` komutu, `kur` ve bütün fenerleri yeniden `ekle`.
- **Telsiz kuralı:** 869,525 MHz'te yayın yapar. BTK'nın [teknik ölçütleri](https://www.btk.gov.tr/s3/web-btk-site/7708c26c-5161-4919-8b3d-daa31d4ac8fb/2026/03/0965cb2b-c346-4626-85f6-fa06fb722be5.pdf) 869,4–869,65 MHz bandında 500 mW e.r.p. ve %10 yayın süresine izinsiz kullanım tanır. Fener saatte en çok 360 saniye yayın yapar ve 22 dBm verir; yüksek kazançlı antenle güç sınırını sen gözetmelisin. Başka ülkelerde kural değişir.

### Geliştirme

`cekirdek/` telsiz kuralları ve çağrı kaydıdır; hem cihazda hem bilgisayarda aynı kod çalışır. `yazilim/` ESP-IDF cihaz yazılımı, `benzetim/` testler ve ağ benzetimi, `kutu/` kutu servisidir.

```bash
sudo apt install -y cmake g++ libmbedtls-dev libcjson-dev
cmake -S fener/benzetim -B /tmp/fener && cmake --build /tmp/fener -j4 && ctest --test-dir /tmp/fener
/tmp/fener/fener-ag                   # menzil, kayıp, ölen aktarıcı, kalabalık
/tmp/fener/fener-canli /tmp/fenerler  # 3 sahte fener; telefon sayfası http://127.0.0.1:9003
python3 -m unittest discover tests    # kutu servisi
```

Cihaz yazılımını derlemek (sonra `yaz` komutuna `/tmp/fener-yazilim` ver):
```bash
git clone --depth 1 --branch 8.0.0 https://github.com/jgromes/RadioLib /tmp/RadioLib
./fener/yazilim/derle.sh /tmp/RadioLib /tmp/fener-yazilim
```

---

## English

HAS Fener ("beacon") is a small battery device for places the box's own Wi-Fi can't reach. With the phone network down, any ordinary phone can join it and ask for help. No app, account, SIM or internet needed.

1. The phone joins the open **ACIL YARDIM <place>** network and a page opens by itself (if not, type `4.3.2.1`).
2. The person taps "Trapped", "Injured", "Need water / food" and so on, then adds a head count and a note. The page is in Turkish and English.
3. The fener saves the call to its own flash, then sends it to the box over LoRa radio. Feners in between relay it.
4. The **crisis board** on the box shows the call with its location. When the operator presses "Team on the way", the caller sees it on their phone.

The phone only reports what really happened: never "reached" before the box has saved the call, never "team on the way" before an operator says so. If the box is off, a relay dies or the power fails, calls wait on the fener and go out by themselves once there is a path. Someone without a phone can hold the PRG button for 3 seconds instead.

### Not tested yet

The firmware compiles with the real toolchain and the whole chain was tested end to end in simulation, but it **has not run on real boards yet**. Radio range, battery life, the page opening by itself on real phones and the fit of the case are unknown. Test it in your own neighbourhood before relying on it. It does not replace 112: if your phone has signal, call 112 first.

### Parts

| Part | Notes |
|---|---|
| Heltec WiFi LoRa 32 **V3**, 863–928 MHz | One per fener, two at minimum: one plugs into the box over USB (the gateway), one goes in the field |
| 868 MHz antenna | **Never power the board without its antenna**, the radio can be damaged |
| Protected 18650 cell and holder | The board has a 1.25 mm 2-pin socket. **Check polarity**: ready-made leads are sometimes reversed. A power bank works too |
| Case (optional) | `kasa/fener-kasa.scad` for OpenSCAD. Measure your board first; it has never been printed |

### Setup

**1. Get the firmware.** On GitHub, open the latest successful run under **Actions → HAS Fener**, then download and unpack `fener-yazilim`. To build it yourself see [Geliştirme](#geliştirme).

**2. Prepare the gateway.** Plug one fener into the box:
```bash
sudo apt install -y esptool
sudo ./scripts/fener.sh yaz /dev/ttyUSB0 ~/fener-yazilim
sudo ./scripts/fener.sh kur /dev/ttyUSB0
sudo ./scripts/install-homepage.sh
```
`kur` shows the board's **PIN once**, write it down. `fener.sh` never opens another serial device (a Meshtastic radio, say) unless you choose it.

**3. Pair the others.** Plug each into a free USB port, flash it, and give its name and position:
```bash
sudo ./scripts/fener.sh yaz /dev/ttyUSB1 ~/fener-yazilim
sudo ./scripts/fener.sh ekle "Okul bahçesi" 37.5812 36.9290
```
Pairing stores the network's encryption key on the fener. An unpaired fener accepts calls but cannot pass them on, and its page says so.

**4. Place them** high up and in the open, antenna vertical. Check "Son ses" (last heard) and the signal on the board; if two feners can't hear each other, add one in between. Place and test them before a disaster.

**5. Use it** over the box's Wi-Fi: **http://box.lan/home/masa.html**. All commands: `./scripts/fener.sh`

### Limits

- **A slow, narrow link.** No voice or photos. Each fener keeps at most 32 calls.
- **In simulation** with 10 feners and 40 calls every call arrived (half within 3 seconds, 90% within 20). With 30 feners and 200 calls all arrived too, but the median rose to 5 minutes. In very hard terrain, losing the relay left three quarters of the calls undelivered, so leave spare feners in between. These numbers come from an assumed propagation model, not measurements.
- **Battery:** the maker lists about 150 mA while the board runs a Wi-Fi access point. A 3000 mAh cell gives very roughly 15–20 hours; not measured.
- **The network is open** so nobody is asked for a password in a disaster. That also means false calls are possible. New calls are limited to 4 per phone per 10 minutes, but the operator makes the final judgement.
- **Privacy:** radio between feners is encrypted (AES-128-CCM). Wi-Fi between phone and fener is not. The network key can be read from a stolen fener; if that happens run `sudo ./scripts/fener.sh kaldir`, the `rm` command it prints, `kur`, and `ekle` every fener again.
- **Radio rules:** it transmits on 869.525 MHz. Turkey's regulator allows licence-free use of 869.4–869.65 MHz up to 500 mW e.r.p. and a 10% duty cycle ([technical criteria](https://www.btk.gov.tr/s3/web-btk-site/7708c26c-5161-4919-8b3d-daa31d4ac8fb/2026/03/0965cb2b-c346-4626-85f6-fa06fb722be5.pdf), in Turkish). A fener transmits at most 360 seconds per hour at 22 dBm; with a high-gain antenna the power limit is yours to watch. Other countries have other rules.
