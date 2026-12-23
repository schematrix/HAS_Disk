// HAS Fener cihazı: fener::Ortam'ı ESP32-S3 üzerinde sağlar ve fener::Cekirdek'i çalıştırır.
// HAS Fener device port: implements fener::Ortam on the ESP32-S3 and runs fener::Cekirdek.
//
// Görevler / tasks:
//   ana (app_main, CPU1, öncelik 5): radyonun tek sahibi; adim(), paket_geldi(), ekran, düğme, LED, pil.
//       Sole owner of the radio. Watched by the task watchdog.
//   httpd: http()        seri: seri_satir()        dns: fener::Cekirdek'e dokunmaz / never touches the core
//   radyo_ac: kısa ömürlü; SX1262'yi açar. Çip yanıt vermese de telefonlar hizmet alır.
//       Short-lived, opens the SX1262; phones are served even if the chip does not answer.
//
// Tek kilit / one lock: `kilit` çekirdeğe her girişi sıraya koyar; Ortam işlevleri hep bu kilit altında
// çağrılır. Kilit tutulurken başka kilit alınmaz. Serialises every call into the core; all Ortam callbacks run
// under it, and no other lock of ours is taken while holding it.
//
// kanal_bos() ve gonder() ana görevden başka yerden çağrılırsa false döner: SPI tek görevindir, çekirdek bir
// sonraki adim()'da yeniden dener. / From any other task they return false and the core retries in adim().

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

#include "ag.h"
#include "donanim.h"
#include "ekran.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "fener.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "metin.h"
#include "radyo.h"

namespace {

constexpr int64_t ADIM_MS = 50;
constexpr int64_t EKRAN_SURESI_MS = 60000;
constexpr int64_t DUGME_SURESI_MS = 3000;

SemaphoreHandle_t kilit = nullptr;
struct Kilit {
  Kilit() { xSemaphoreTake(kilit, portMAX_DELAY); }
  ~Kilit() { xSemaphoreGive(kilit); }
};

std::atomic<int> pil{0};
std::atomic<int> kimlik{0};  // fenerin numarası, Wi-Fi kanalı için / fener id, picks the Wi-Fi channel
std::atomic<unsigned> kayit_hatasi{0};

int64_t ms() { return esp_timer_get_time() / 1000; }

class Cihaz : public fener::Ortam {
 public:
  uint64_t simdi_ms() override { return ms(); }
  uint32_t rastgele() override { return esp_random(); }
  bool kanal_bos() override { return radyo::kanal_bos(); }
  bool gonder(const uint8_t* p, size_t n) override { return radyo::gonder(p, n); }
  void sakla(const char* ad, const void* p, size_t n) override {
    if (!donanim::sakla(ad, p, n)) kayit_hatasi++;
  }
  size_t oku(const char* ad, void* p, size_t en_cok) override { return donanim::oku(ad, p, en_cok); }
  void seri_yaz(const std::string& satir) override {
    kimlik_yakala(satir);
    donanim::seri_yaz(satir);
  }
  int pil_mv() override { return pil.load(); }
  int telefon_sayisi() override { return ag::telefon_sayisi(); }

 private:
  // Ozet numarayı vermiyor; çekirdeğin "selam" ve "ayarlandi" satırlarından alınır.
  // Ozet has no id, so take it from the core's own "selam" and "ayarlandi" lines.
  static void kimlik_yakala(const std::string& s) {
    if (s.find("\"selam\"") == std::string::npos && s.find("\"ayarlandi\"") == std::string::npos) return;
    const size_t i = s.find("\"id\":");
    if (i != std::string::npos) kimlik = std::atoi(s.c_str() + i + 5);
  }
};

Cihaz cihaz;
std::unique_ptr<fener::Cekirdek> cekirdek;

fener::Ozet ozet_al() {
  Kilit k;
  return cekirdek->ozet();
}

// "ACIL YARDIM <ad>", ASCII, en çok 32 bayt / at most 32 bytes
std::string ssid_yap(const std::string& ad) {
  std::string s = "ACIL YARDIM " + ascii_katla(ad);
  if (s.size() > 32) s.resize(32);
  while (!s.empty() && s.back() == ' ') s.pop_back();
  return s;
}

// 1, 6, 11: komşu fenerler birbirine binmesin / so that neighbouring feners do not overlap
uint8_t kanal_sec() {
  const int id = kimlik.load();
  return 1 + 5 * (id > 0 ? (id - 1) % 3 : 0);
}

fener::Yanit api(const std::string& yontem, const std::string& yol, const std::string& govde, const fener::Mac& kim) {
  Kilit k;
  const unsigned once = kayit_hatasi.load();
  fener::Yanit y = cekirdek->http(yontem, yol, govde, kim);
  // diske yazılamayan bir şey için "tamam" denmez / never answer OK for something that was not persisted
  if (yontem == "POST" && y.kod < 300 && kayit_hatasi.load() != once) {
    y = {507, "{\"hata\":\"Kaydedilemedi. Başka telefondan ya da 112'den dene.\"}"};
  }
  return y;
}

void seri_satiri(const std::string& satir) {
  Kilit k;
  cekirdek->seri_satir(satir);
}

// dugme: düğme sonucu yeni mi ve kayıt oldu mu / result of a recent button call
enum class Dugme { YOK, KAYITLI, OLMADI };

void ekran_ciz(const fener::Ozet& o, radyo::Durum radyo_durumu, Dugme dugme) {
  std::string s[ekran::SATIR];
  char b[32];
  s[0] = o.ad.empty() ? "HAS Fener" : ascii_katla(o.ad);
  if (!o.eslesti) {
    s[1] = "ESLESMEDI: LoRa yok";
  } else if (o.merkez) {
    s[1] = "MERKEZ (kutuya bagli)";
  } else {
    s[1] = o.kutu_var ? "Kutu: duyuluyor" : "Kutu: duyulmuyor";
  }
  switch (radyo_durumu) {
    case radyo::Durum::HAZIR: s[2] = "Radyo: hazir"; break;
    case radyo::Durum::ACILIYOR: s[2] = "Radyo: aciliyor"; break;
    case radyo::Durum::ARIZA: s[2] = "RADYO ARIZASI!"; break;
  }
  std::snprintf(b, sizeof b, "Acik cagri: %d", o.acik);
  s[3] = b;
  std::snprintf(b, sizeof b, "Kutuya gitmeyen: %d", o.bekleyen);
  s[4] = b;
  std::snprintf(b, sizeof b, "Telefon: %d  Kanal: %u", o.telefon, static_cast<unsigned>(kanal_sec()));
  s[5] = b;
  if (o.pil_mv > 0) {
    std::snprintf(b, sizeof b, "Pil: %d.%02d V", o.pil_mv / 1000, o.pil_mv % 1000 / 10);
    s[6] = b;
  } else {
    s[6] = "Pil: ?";
  }
  if (dugme == Dugme::OLMADI) {
    s[7] = "CAGRI KAYDEDILEMEDI!";
  } else if (kayit_hatasi.load() > 0) {
    s[7] = "KAYIT HATASI!";
  } else if (dugme == Dugme::KAYITLI) {
    s[7] = "CAGRI KAYDEDILDI";
  } else if (donanim::kayit_silindi()) {
    s[7] = "ESKI KAYITLAR SILINDI";
  }
  ekran::goster(s);
}

// Ana döngü; dönmez / main loop, never returns
void ana_dongu() {
  static radyo::Paket paket;
  int64_t son_adim = 0, son_yavas = 0, son_pil = ms(), ekran_sonu = ms() + EKRAN_SURESI_MS;
  int64_t basim = 0, dugme_bildirim = 0;
  Dugme dugme_sonucu = Dugme::YOK;
  int bekleyen = 0;
  bool birakildi = false, islendi = false;  // açılışta takılı düğme sayılmaz / a button stuck at boot does not count
  radyo::Durum son_sonuc = radyo::Durum::ACILIYOR;  // son açma denemesinin sonucu / outcome of the last attempt

  ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ADIM_MS));  // radyo kesmesi erken uyandırır / radio IRQ wakes early
    esp_task_wdt_reset();

    const radyo::Olay olay = radyo::isle(paket);
    if (olay == radyo::Olay::PAKET) {
      Kilit k;
      cekirdek->paket_geldi(paket.veri, paket.n, paket.rssi, paket.snr);
    } else if (olay == radyo::Olay::GONDERILDI) {
      Kilit k;
      cekirdek->gonderim_bitti();
    }

    const int64_t simdi = ms();
    if (simdi - son_adim >= ADIM_MS) {
      son_adim = simdi;
      Kilit k;
      cekirdek->adim();
    }

    // düğme: kısa basış ekranı açar, 3 sn basılı tutmak çağrı gönderir / short press: screen, 3 s hold: call
    const bool basili = donanim::dugme_basili();
    if (!basili) {
      birakildi = true;
      basim = 0;
      islendi = false;
    } else if (birakildi) {
      if (basim == 0) {
        basim = simdi;
        son_yavas = 0;  // ekran hemen açılsın / wake the screen at once
      }
      ekran_sonu = simdi + EKRAN_SURESI_MS;
      if (!islendi && simdi - basim >= DUGME_SURESI_MS) {
        islendi = true;
        dugme_bildirim = simdi;
        son_yavas = 0;
        Kilit k;
        const unsigned once = kayit_hatasi.load();
        cekirdek->dugme();
        const bool oldu = cekirdek->ozet().acik > 0 && kayit_hatasi.load() == once;
        dugme_sonucu = oldu ? Dugme::KAYITLI : Dugme::OLMADI;
      }
    }
    const Dugme yeni_dugme = dugme_bildirim != 0 && simdi - dugme_bildirim < 5000 ? dugme_sonucu : Dugme::YOK;

    const radyo::Durum r = radyo::durum();
    if (r == radyo::Durum::ARIZA && son_sonuc != r) ekran_sonu = simdi + EKRAN_SURESI_MS;
    if (r != radyo::Durum::ACILIYOR) son_sonuc = r;

    if (simdi - son_yavas >= 1000) {
      son_yavas = simdi;
      if (simdi - son_pil >= 30000) {
        son_pil = simdi;
        pil = donanim::pil_olc_mv();
      }
      const fener::Ozet o = ozet_al();
      bekleyen = o.bekleyen;
      ag::ayarla(ssid_yap(o.ad), kanal_sec());
      // arızadan sonraki yeniden denemeler de arıza görünür / retries after a failure still read as failed
      if (simdi < ekran_sonu) ekran_ciz(o, son_sonuc == radyo::Durum::ARIZA ? son_sonuc : r, yeni_dugme);
    }
    if (simdi >= ekran_sonu) ekran::kapat();

    // LED: gönderirken ve düğme kabulünde yanar; bekleyen çağrı varsa 3 sn'de bir kırpar
    // lit while sending and after a button call; blinks every 3 s while a call is waiting
    donanim::led(radyo::gonderiyor() || yeni_dugme == Dugme::KAYITLI || (bekleyen > 0 && simdi % 3000 < 60));
  }
}

}  // namespace

extern "C" void app_main() {
  kilit = xSemaphoreCreateMutex();
  if (kilit == nullptr) abort();
  vTaskPrioritySet(nullptr, 5);

  donanim::baslat();
  ekran::baslat();
  pil = donanim::pil_olc_mv();

  cekirdek = std::make_unique<fener::Cekirdek>(cihaz);
  {
    Kilit k;
    cekirdek->basla();
  }
  const fener::Ozet o = ozet_al();
  ag::baslat(ssid_yap(o.ad), kanal_sec(), api);
  donanim::seri_dinle(seri_satiri);
  radyo::baslat();
  ana_dongu();
}
