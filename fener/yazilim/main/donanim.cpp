#include "donanim.h"

#include <cstdarg>
#include <cstdio>

#include "driver/uart.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "pinler.h"

namespace donanim {
namespace {

const char* const ETIKET = "donanim";
constexpr size_t SATIR_EN_COK = 512;
constexpr float PIL_CARPANI = 4.9f * 1.045f;  // bölücü / divider, Meshtastic heltec_v3

nvs_handle_t nvs = 0;
bool nvs_hazir = false, silindi = false;
adc_oneshot_unit_handle_t adc = nullptr;
adc_cali_handle_t kalibre = nullptr;
SatirIsleyici satir_isleyici = nullptr;

// Günlük de aynı sürücüden geçer, JSON satırının ortasına giremez.
// Logs go through the same driver so they cannot land inside a JSON line.
int gunluk_yaz(const char* bicim, va_list a) {
  char b[256];
  const int n = vsnprintf(b, sizeof b, bicim, a);
  if (n > 0) uart_write_bytes(UART_NUM_0, b, n < static_cast<int>(sizeof b) ? n : sizeof b - 1);
  return n;
}

void seri_baslat() {
  uart_config_t u = {};
  u.baud_rate = 115200;
  u.data_bits = UART_DATA_8_BITS;
  u.parity = UART_PARITY_DISABLE;
  u.stop_bits = UART_STOP_BITS_1;
  u.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  u.source_clk = UART_SCLK_DEFAULT;
  ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 2048, 4096, 0, nullptr, 0));
  ESP_ERROR_CHECK(uart_param_config(UART_NUM_0, &u));
  esp_log_set_vprintf(gunluk_yaz);
}

void nvs_baslat() {
  esp_err_t e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    // okunamayan bölüm: silmekten başka yol yok, ama ekranda söylenir / unreadable: erase, and say so on screen
    ESP_LOGE(ETIKET, "NVS okunamiyor, siliniyor");
    silindi = true;
    e = nvs_flash_erase();
    if (e == ESP_OK) e = nvs_flash_init();
  }
  if (e == ESP_OK) e = nvs_open("fener", NVS_READWRITE, &nvs);
  nvs_hazir = e == ESP_OK;
  if (!nvs_hazir) ESP_LOGE(ETIKET, "NVS acilamadi: %s", esp_err_to_name(e));
}

void pil_baslat() {
  adc_oneshot_unit_init_cfg_t birim = {};
  birim.unit_id = ADC_UNIT_1;
  adc_oneshot_chan_cfg_t kanal = {};
  kanal.atten = ADC_ATTEN_DB_2_5;
  kanal.bitwidth = ADC_BITWIDTH_DEFAULT;
  if (adc_oneshot_new_unit(&birim, &adc) != ESP_OK ||
      adc_oneshot_config_channel(adc, ADC_CHANNEL_0, &kanal) != ESP_OK) {
    adc = nullptr;
    return;
  }
  adc_cali_curve_fitting_config_t c = {};
  c.unit_id = ADC_UNIT_1;
  c.chan = ADC_CHANNEL_0;
  c.atten = ADC_ATTEN_DB_2_5;
  c.bitwidth = ADC_BITWIDTH_DEFAULT;
  if (adc_cali_create_scheme_curve_fitting(&c, &kalibre) != ESP_OK) kalibre = nullptr;
}

// bölücüyü verilen düzeyle açıp pil gerilimini ölç / enable the divider with this level and measure
int olc(int ac_duzeyi) {
  gpio_set_level(pin::PIL_AC, ac_duzeyi);
  esp_rom_delay_us(2000);
  int toplam = 0, adet = 0;
  for (int i = 0; i < 16; i++) {
    int ham = 0, mv = 0;
    if (adc_oneshot_read(adc, ADC_CHANNEL_0, &ham) == ESP_OK && adc_cali_raw_to_voltage(kalibre, ham, &mv) == ESP_OK) {
      toplam += mv;
      adet++;
    }
  }
  gpio_set_level(pin::PIL_AC, !ac_duzeyi);
  return adet ? static_cast<int>(PIL_CARPANI * toplam / adet) : 0;
}

void seri_gorevi(void*) {
  std::string satir;
  bool tasti = false;
  uint8_t b[128];
  for (;;) {
    size_t bekleyen = 0;
    uart_get_buffered_data_len(UART_NUM_0, &bekleyen);
    const size_t iste = bekleyen == 0 ? 1 : (bekleyen < sizeof b ? bekleyen : sizeof b);
    const int n = uart_read_bytes(UART_NUM_0, b, iste, pdMS_TO_TICKS(1000));
    for (int i = 0; i < n; i++) {
      if (b[i] == '\n' || b[i] == '\r') {
        if (!tasti && !satir.empty() && satir[0] == '{') satir_isleyici(satir);
        satir.clear();
        tasti = false;
      } else if (satir.size() < SATIR_EN_COK) {
        satir += static_cast<char>(b[i]);
      } else {
        tasti = true;  // uzun satır bütünüyle atılır / an overlong line is dropped whole
      }
    }
  }
}

}  // namespace

void baslat() {
  seri_baslat();
  nvs_baslat();

  gpio_config_t cikis = {};
  cikis.pin_bit_mask = (1ULL << pin::LED) | (1ULL << pin::PIL_AC);
  cikis.mode = GPIO_MODE_OUTPUT;
  ESP_ERROR_CHECK(gpio_config(&cikis));
  gpio_set_level(pin::PIL_AC, 1);  // kapalı / off

  gpio_config_t giris = {};
  giris.pin_bit_mask = 1ULL << pin::DUGME;
  giris.mode = GPIO_MODE_INPUT;
  giris.pull_up_en = GPIO_PULLUP_ENABLE;
  ESP_ERROR_CHECK(gpio_config(&giris));

  pil_baslat();
}

bool sakla(const char* ad, const void* p, size_t n) {
  if (!nvs_hazir) return false;
  esp_err_t e = nvs_set_blob(nvs, ad, p, n);
  if (e == ESP_OK) e = nvs_commit(nvs);
  if (e != ESP_OK) ESP_LOGE(ETIKET, "kayit yazilamadi %s: %s", ad, esp_err_to_name(e));
  return e == ESP_OK;
}

size_t oku(const char* ad, void* p, size_t en_cok) {
  size_t n = en_cok;
  return nvs_hazir && nvs_get_blob(nvs, ad, p, &n) == ESP_OK ? n : 0;
}

bool kayit_silindi() { return silindi; }

void seri_yaz(const std::string& satir) {
  // baştaki '\n': yarım kalmış bir günlük ya da açılış çöpü JSON'u bozmasın
  // leading '\n' so that a half-written log or boot noise cannot corrupt the JSON line
  const std::string s = "\n" + satir + "\n";
  uart_write_bytes(UART_NUM_0, s.data(), s.size());
}

void seri_dinle(SatirIsleyici isleyici) {
  satir_isleyici = isleyici;
  if (xTaskCreate(seri_gorevi, "seri", 6144, nullptr, 4, nullptr) != pdPASS) abort();
}

int pil_olc_mv() {
  if (adc == nullptr || kalibre == nullptr) return 0;
  // V3'te bacak düşükken açılır (Meshtastic); sonraki kart sürümlerinde tersi olduğu bildiriliyor.
  // LOW enables on V3; later board revisions are reported to be inverted, so try HIGH if LOW reads nothing.
  int mv = olc(0);
  if (mv < 2500) mv = olc(1);
  return mv < 2500 ? 0 : mv;
}

bool dugme_basili() { return gpio_get_level(pin::DUGME) == 0; }

void led(bool yak) { gpio_set_level(pin::LED, yak); }

}  // namespace donanim
