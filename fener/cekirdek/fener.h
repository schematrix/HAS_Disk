// HAS Fener çekirdeği: protokol, mesaj aktarımı, çağrı kaydı. Donanımı bilmez; aynı kod cihazda ve benzetimde çalışır.
// HAS Fener core: protocol, relaying, call store. Knows no hardware; the same code runs on the device and in the simulator.
//
// Tek iş parçacığı içindir; cihaz tarafı çağrıları bir kilitle sıraya koyar.
// Not thread-safe; the device port serialises calls with one lock.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace fener {

constexpr int SURUM = 1;
constexpr size_t PAKET_EN_COK = 180;   // bayt / bytes, on air
constexpr size_t AD_EN_COK = 24, NOT_EN_COK = 100, MESAJ_EN_COK = 60, DUYURU_EN_COK = 120;  // UTF-8 bayt / bytes
constexpr int CAGRI_EN_COK = 32;       // bir fenerde saklanan / stored per fener

enum class Tip : uint8_t { CAGRI = 1, DURUM = 2, NABIZ = 3, DUYURU = 4, ONAY = 5 };
enum class Tur : uint8_t { ENKAZ = 1, YARALI = 2, YANGIN = 3, SU_GIDA = 4, BARINMA = 5, GUVENDE = 6, DUGME = 7 };
// FENERDE: yalnız fenere kaydedildi. ULASTI: kutu diske yazdı. / saved on the fener only; stored by the box.
enum class Asama : uint8_t { FENERDE = 0, ULASTI = 1, GORULDU = 2, YOLDA = 3, BITTI = 4 };

struct Mac {
  uint8_t b[6];
};

// Cihazın ya da benzetimin sağladıkları / supplied by the device port or the simulator
struct Ortam {
  virtual ~Ortam() = default;
  virtual uint64_t simdi_ms() = 0;                      // açılıştan beri, geri gitmez / monotonic since boot
  virtual uint32_t rastgele() = 0;
  virtual bool kanal_bos() = 0;                         // gönderimden önce dinle / listen before talk
  virtual bool gonder(const uint8_t* p, size_t n) = 0;  // eşzamansız; bitince gonderim_bitti() / async
  virtual void sakla(const char* ad, const void* p, size_t n) = 0;  // kalıcı, ad <= 15 karakter / persistent
  virtual size_t oku(const char* ad, void* p, size_t en_cok) = 0;   // yoksa 0 / 0 when missing
  virtual void seri_yaz(const std::string& satir) = 0;  // USB'ye bir JSON satırı, '\n' olmadan / one JSON line, no '\n'
  virtual int pil_mv() = 0;                             // bilinmiyorsa 0 / 0 when unknown
  virtual int telefon_sayisi() = 0;                     // Wi-Fi'a bağlı / phones on the Wi-Fi
};

struct Yanit {
  int kod;
  std::string json;
};

// Ekran için özet / summary for the OLED
struct Ozet {
  std::string ad;
  bool eslesti, merkez, kutu_var;  // paired, acting as the box's gateway, box heard recently
  int acik, bekleyen;              // open calls, calls the box has not stored yet
  int pil_mv, telefon;
};

// Havada kalma süresi / LoRa time on air, SF10 BW125 CR4/5, CRC, 12 sembol / symbol preamble
uint32_t yayin_suresi_ms(size_t bayt);

class Cekirdek {
 public:
  explicit Cekirdek(Ortam& o);
  ~Cekirdek();
  void basla();                                                         // kalıcı kaydı yükler / loads persistent state
  void adim();                                                          // ~50 ms'de bir / call about every 50 ms
  void paket_geldi(const uint8_t* p, size_t n, int rssi, float snr);
  void gonderim_bitti();
  void seri_satir(const std::string& satir);                            // kutudan gelen satır / a line from the box
  Yanit http(const std::string& yontem, const std::string& yol, const std::string& govde, const Mac& kim);
  void dugme();                                                         // 3 sn basıldı / button held for 3 s
  Ozet ozet() const;

 private:
  struct Ic;
  std::unique_ptr<Ic> ic;
};

}  // namespace fener
