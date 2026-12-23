// SX1262 sürücüsü / radio port. Aksi yazılmadıkça yalnız ana görevden çağrılır: SPI'nın tek sahibi odur.
// Unless noted, call only from the main task: it is the sole owner of the SPI bus.
#pragma once
#include <cstddef>
#include <cstdint>

namespace radyo {

enum class Olay { YOK, PAKET, GONDERILDI };
enum class Durum { ACILIYOR, HAZIR, ARIZA };

struct Paket {
  uint8_t veri[255];
  size_t n;
  int rssi;
  float snr;
};

void baslat();  // ana görevden bir kez; çipi ayrı bir görevde açar / opens the chip in its own task
Olay isle(Paket& p);
bool kanal_bos();                            // başka görevden: false / from another task: false
bool gonder(const uint8_t* p, size_t n);     // başka görevden: false
bool gonderiyor();
Durum durum();  // her görevden / any task

}  // namespace radyo
