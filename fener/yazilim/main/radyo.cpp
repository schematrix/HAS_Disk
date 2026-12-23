#include "radyo.h"

#include <RadioLib.h>

#include <atomic>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pinler.h"

namespace radyo {
namespace {

const char* const ETIKET = "radyo";

// RadioLib BUSY'yi dönerek bekler, bazı beklemelerin süre sınırı yoktur. Uyuyarak beklersek bozuk bir çip
// öbür görevleri aç bırakmaz.
// RadioLib spins on BUSY, sometimes without a timeout. Sleeping keeps a dead chip from starving other tasks.
class Hal : public EspHal {
 public:
  using EspHal::EspHal;
  void yield() override { vTaskDelay(1); }
};

class Cip : public SX1262 {
 public:
  using SX1262::SX1262;
  uint8_t kip() { return getStatus() & 0x70; }
};

Hal hal(pin::SCK, pin::MISO, pin::MOSI, SPI2_HOST, 8000000);
Module modul(&hal, pin::NSS, pin::DIO1, pin::RST, pin::BUSY);
Cip sx(&modul);

constexpr int64_t YENIDEN_DENE_MS = 30000;
constexpr int64_t TAZELE_MS = 30 * 60000;  // bu kadar sessizlikte çip baştan kurulur / re-init after this much silence
constexpr int64_t GONDERIM_EN_COK_MS = 6000;  // 180 bayt ~2 s

std::atomic<Durum> hal_durumu{Durum::ACILIYOR};
std::atomic<bool> kesme{false};
TaskHandle_t ana = nullptr;

// aşağıdakiler yalnız ana görevin / main task only
bool gonderimde = false;
int hata = 0;
int64_t gonderim_ms = 0, baslik_ms = 0, ariza_ms = 0, son_kurulum_ms = 0, son_bakim_ms = 0;

int64_t ms() { return esp_timer_get_time() / 1000; }

void IRAM_ATTR dio1_kesmesi() {
  kesme.store(true);
  BaseType_t uyandi = pdFALSE;
  vTaskNotifyGiveFromISR(ana, &uyandi);
  portYIELD_FROM_ISR(uyandi);
}

int16_t ac() {
  ConfigLoRa_t a;
  a.frequency = 869525000;
  a.bandwidth = 125000;
  a.spreadingFactor = 10;
  a.codingRate = 5;
  a.syncWord = 0x12;
  a.power = 22;
  a.preambleLength = 12;
  sx.tcxoVoltage = Voltage1V8;  // DIO3; RadioLib başarısızlıkta değiştirebilir / RadioLib may change it on failure
  sx.useRegulatorLDO = false;
  int16_t s = sx.begin(a);
  if (s != RADIOLIB_ERR_NONE) return s;
  // begin() 60 mA'e sınırlar; 22 dBm için 140 mA gerekir / begin() limits to 60 mA, 22 dBm needs 140
  if ((s = sx.setCurrentLimit(140.0f)) != RADIOLIB_ERR_NONE) return s;
  if ((s = sx.setDio2AsRfSwitch(true)) != RADIOLIB_ERR_NONE) return s;
  if ((s = sx.setRxBoostedGainMode(true)) != RADIOLIB_ERR_NONE) return s;
  sx.setDio1Action(dio1_kesmesi);
  return sx.startReceive();
}

void acma_gorevi(void*) {
  const int16_t s = ac();
  if (s != RADIOLIB_ERR_NONE) ESP_LOGE(ETIKET, "SX1262 acilamadi: %d", s);
  hal_durumu.store(s == RADIOLIB_ERR_NONE ? Durum::HAZIR : Durum::ARIZA);
  vTaskDelete(nullptr);
}

void acmayi_baslat() {
  hal_durumu.store(Durum::ACILIYOR);
  hata = 0;
  baslik_ms = 0;
  kesme.store(false);
  son_kurulum_ms = ms();
  ariza_ms = 0;
  if (xTaskCreate(acma_gorevi, "radyo_ac", 4096, nullptr, 4, nullptr) != pdPASS) hal_durumu.store(Durum::ARIZA);
}

void arizala(const char* neden) {
  ESP_LOGE(ETIKET, "ariza: %s", neden);
  hal_durumu.store(Durum::ARIZA);
  ariza_ms = ms();
}

// Çip beklenmedik davranıyor (ör. kendi kendine sıfırlanıp ayarlarını yitirmiş): baştan kur.
// The chip misbehaves (e.g. it reset itself and lost its settings): configure it from scratch.
void yeniden_kur(const char* neden) {
  if (ms() - son_kurulum_ms < 10000) return arizala(neden);  // hemen yinelenirse ara ver / back off
  ESP_LOGW(ETIKET, "yeniden kuruluyor: %s", neden);
  acmayi_baslat();
}

// alıma dön / back to receive
void dinle() {
  if (sx.startReceive() == RADIOLIB_ERR_NONE) {
    hata = 0;
  } else if (++hata >= 3) {
    arizala("alim baslamiyor");
  }
}

bool ana_gorevde() { return xTaskGetCurrentTaskHandle() == ana; }

bool bekleyen_kesme() { return kesme.load() || gpio_get_level(static_cast<gpio_num_t>(pin::DIO1)); }

void gonderimi_bitir() {
  sx.finishTransmit();
  gonderimde = false;
  dinle();
}

}  // namespace

void baslat() {
  ana = xTaskGetCurrentTaskHandle();
  acmayi_baslat();
}

Durum durum() { return hal_durumu.load(); }

bool gonderiyor() { return gonderimde; }

Olay isle(Paket& p) {
  const Durum d = hal_durumu.load();
  if (d != Durum::HAZIR) {
    if (d == Durum::ARIZA) {
      if (ariza_ms == 0) ariza_ms = ms();
      if (ms() - ariza_ms >= YENIDEN_DENE_MS) acmayi_baslat();
    }
    // çekirdek "gönderiyorum" halinde takılmasın; paket yinelenecek / don't leave the core stuck, it repeats anyway
    if (gonderimde) {
      gonderimde = false;
      return Olay::GONDERILDI;
    }
    return Olay::YOK;
  }

  const bool kesildi = kesme.exchange(false) || gpio_get_level(static_cast<gpio_num_t>(pin::DIO1));

  if (gonderimde) {
    if (kesildi && (sx.getIrqFlags() & RADIOLIB_SX126X_IRQ_TX_DONE)) {
      gonderimi_bitir();
      return Olay::GONDERILDI;
    }
    if (ms() - gonderim_ms > GONDERIM_EN_COK_MS) {
      ESP_LOGW(ETIKET, "gonderim bitmedi");
      gonderimde = false;
      yeniden_kur("gonderim bitmiyor");
      return Olay::GONDERILDI;
    }
    return Olay::YOK;
  }

  if (kesildi) {
    Olay olay = Olay::YOK;
    if (sx.getIrqFlags() & RADIOLIB_SX126X_IRQ_RX_DONE) {
      size_t n = sx.getPacketLength();
      if (n > sizeof p.veri) n = sizeof p.veri;
      if (n > 0 && sx.readData(p.veri, n) == RADIOLIB_ERR_NONE) {
        p.n = n;
        p.rssi = static_cast<int>(sx.getRSSI());
        p.snr = sx.getSNR();
        son_kurulum_ms = ms();
        olay = Olay::PAKET;
      }
    }
    baslik_ms = 0;
    dinle();
    return olay;
  }

  // bakım: kendi kendine sıfırlanan çip sessizce sağır kalır / a chip that reset itself goes deaf silently
  if (ms() - son_bakim_ms >= 5000) {
    son_bakim_ms = ms();
    if (sx.kip() != RADIOLIB_SX126X_STATUS_MODE_RX) {
      yeniden_kur("cip alimda degil");
    } else if (ms() - son_kurulum_ms >= TAZELE_MS) {
      acmayi_baslat();
    }
  }
  return Olay::YOK;
}

bool kanal_bos() {
  if (!ana_gorevde() || hal_durumu.load() != Durum::HAZIR || gonderimde || bekleyen_kesme()) return false;

  // bir paket gelmekteyse CAD onu keser / CAD would abort a packet being received
  const uint32_t bayrak = sx.getIrqFlags();
  if (bayrak & RADIOLIB_SX126X_IRQ_RX_DONE) return false;
  if (bayrak & RADIOLIB_SX126X_IRQ_HEADER_VALID) {
    if (baslik_ms == 0) baslik_ms = ms();
    if (ms() - baslik_ms < 3000) return false;
    dinle();  // takılmış bayrak / stale flag
  }
  baslik_ms = 0;

  if (sx.startChannelScan() != RADIOLIB_ERR_NONE) {
    yeniden_kur("CAD baslamiyor");
    return false;
  }
  const int64_t bas = ms();
  while (!bekleyen_kesme() && ms() - bas < 200) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));
  const int16_t sonuc = sx.getChannelScanResult();
  dinle();  // çekirdek göndermezse de sağır kalmayalım / stay listening even if the core does not send
  kesme.store(false);
  return sonuc == RADIOLIB_CHANNEL_FREE;
}

bool gonder(const uint8_t* p, size_t n) {
  if (!ana_gorevde() || hal_durumu.load() != Durum::HAZIR || gonderimde || n == 0 || n > 255) return false;
  if (bekleyen_kesme()) return false;  // önce gelen okunsun / read what arrived first
  kesme.store(false);
  const int16_t s = sx.startTransmit(p, n);
  if (s != RADIOLIB_ERR_NONE) {
    ESP_LOGW(ETIKET, "gonderilemedi: %d", s);
    yeniden_kur("gonderilemiyor");
    return false;
  }
  gonderimde = true;
  gonderim_ms = ms();
  return true;
}

}  // namespace radyo
