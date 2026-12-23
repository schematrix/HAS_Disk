// USB seri hat, kalıcı kayıt, pil, düğme ve LED / serial link, persistent storage, battery, button, LED
#pragma once
#include <cstddef>
#include <string>

namespace donanim {

void baslat();

// Kalıcı kayıt / persistent storage (NVS). Her yazma hemen işlenir / every write is committed at once.
bool sakla(const char* ad, const void* p, size_t n);
size_t oku(const char* ad, void* p, size_t en_cok);
bool kayit_silindi();  // açılışta NVS bozuk bulunup silindiyse / NVS was unreadable and got erased

// UART0 (CP2102)
void seri_yaz(const std::string& satir);  // bir JSON satırı / one JSON line
using SatirIsleyici = void (*)(const std::string& satir);
void seri_dinle(SatirIsleyici isleyici);  // okuma görevini başlatır / starts the reader task

int pil_olc_mv();  // yavaş (ADC); bilinmiyorsa 0 / slow, 0 when unknown
bool dugme_basili();
void led(bool yak);

}  // namespace donanim
