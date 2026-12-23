// SSD1306 128x64: 8 satır x 21 ASCII harf / 8 lines of 21 ASCII characters. Yalnız ana görev / main task only.
#pragma once
#include <string>

namespace ekran {

constexpr int SATIR = 8, SUTUN = 21;

void baslat();                             // OLED yoksa sessizce geçer / silently does nothing without one
void goster(const std::string (&s)[SATIR]);  // yalnız değişince çizer / redraws only on change
void kapat();

}  // namespace ekran
