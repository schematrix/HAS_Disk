// Açık Wi-Fi ağı, her ada 4.3.2.1 diyen DNS ve HTTP sunucusu / open access point, catch-all DNS, HTTP server
#pragma once
#include <cstdint>
#include <string>

#include "fener.h"

namespace ag {

// /api/* isteklerini yanıtlar; HTTP görevinden çağrılır / answers /api/*, called from the HTTP task
using Api = fener::Yanit (*)(const std::string& yontem, const std::string& yol, const std::string& govde,
                             const fener::Mac& kim);

void baslat(const std::string& ssid, uint8_t kanal, Api api);
void ayarla(const std::string& ssid, uint8_t kanal);  // yalnız değiştiyse uygular / applies only on change
int telefon_sayisi();

}  // namespace ag
