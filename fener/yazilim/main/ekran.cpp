#include "ekran.h"

#include <cstring>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pinler.h"
#include "yazi5x7.h"

namespace ekran {
namespace {

i2c_master_dev_handle_t oled = nullptr;
std::string cizili[SATIR];
bool acik = false;

bool yaz(const uint8_t* p, size_t n) { return oled != nullptr && i2c_master_transmit(oled, p, n, 100) == ESP_OK; }

bool komut(uint8_t k) {
  const uint8_t b[2] = {0x00, k};
  return yaz(b, sizeof b);
}

bool kur() {
  static const uint8_t ILK[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x00,
                                0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E};
  for (const uint8_t k : ILK) {
    if (!komut(k)) return false;
  }
  return true;
}

}  // namespace

void baslat() {
  gpio_config_t c = {};
  c.pin_bit_mask = (1ULL << pin::VEXT) | (1ULL << pin::OLED_RST);
  c.mode = GPIO_MODE_OUTPUT;
  ESP_ERROR_CHECK(gpio_config(&c));
  gpio_set_level(pin::VEXT, 0);  // düşük = açık / active low
  vTaskDelay(pdMS_TO_TICKS(50));
  gpio_set_level(pin::OLED_RST, 0);
  vTaskDelay(pdMS_TO_TICKS(10));
  gpio_set_level(pin::OLED_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(10));

  i2c_master_bus_config_t yol = {};
  yol.i2c_port = I2C_NUM_0;
  yol.sda_io_num = pin::SDA;
  yol.scl_io_num = pin::SCL;
  yol.clk_source = I2C_CLK_SRC_DEFAULT;
  yol.glitch_ignore_cnt = 7;
  yol.flags.enable_internal_pullup = true;
  i2c_master_bus_handle_t hat = nullptr;
  i2c_device_config_t aygit = {};
  aygit.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  aygit.device_address = 0x3C;
  aygit.scl_speed_hz = 400000;
  if (i2c_new_master_bus(&yol, &hat) != ESP_OK || i2c_master_bus_add_device(hat, &aygit, &oled) != ESP_OK ||
      !kur()) {
    ESP_LOGW("ekran", "OLED bulunamadi");
    oled = nullptr;
  }
}

void goster(const std::string (&s)[SATIR]) {
  bool degisti = !acik;
  for (int i = 0; i < SATIR; i++) degisti = degisti || s[i] != cizili[i];
  if (!degisti || oled == nullptr) return;

  static uint8_t kare[1 + SATIR * 128];
  std::memset(kare, 0, sizeof kare);
  kare[0] = 0x40;  // ardından veri / data follows
  for (int satir = 0; satir < SATIR; satir++) {
    for (size_t i = 0; i < s[satir].size() && i < SUTUN; i++) {
      char h = s[satir][i];
      if (h < 0x20 || h > 0x7E) h = '?';
      std::memcpy(&kare[1 + satir * 128 + i * 6], YAZI[h - 0x20], 5);
    }
  }
  static const uint8_t PENCERE[] = {0x00, 0x21, 0, 127, 0x22, 0, 7};
  if (!yaz(PENCERE, sizeof PENCERE) || !yaz(kare, sizeof kare) || !komut(0xAF)) return;
  for (int i = 0; i < SATIR; i++) cizili[i] = s[i];
  acik = true;
}

void kapat() {
  if (acik && komut(0xAE)) acik = false;
}

}  // namespace ekran
