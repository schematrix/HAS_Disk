// Heltec WiFi LoRa 32 V3 bacakları / pins (Meshtastic variant ile aynı / same as Meshtastic's variant)
#pragma once
#include "driver/gpio.h"

namespace pin {
// SX1262
constexpr int NSS = 8, SCK = 9, MOSI = 10, MISO = 11, RST = 12, BUSY = 13, DIO1 = 14;
// OLED SSD1306; VEXT düşükken beslenir / powered while VEXT is low
constexpr gpio_num_t SDA = GPIO_NUM_17, SCL = GPIO_NUM_18, OLED_RST = GPIO_NUM_21, VEXT = GPIO_NUM_36;
constexpr gpio_num_t DUGME = GPIO_NUM_0;  // PRG, basılıyken düşük / low when pressed
constexpr gpio_num_t LED = GPIO_NUM_35;
constexpr gpio_num_t PIL_AC = GPIO_NUM_37;  // pil bölücüsünü açar / enables the battery divider
// pil gerilimi GPIO1 = ADC1 kanal 0 / battery sense on GPIO1
}  // namespace pin
