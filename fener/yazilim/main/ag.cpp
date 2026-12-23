#include "ag.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

extern const uint8_t index_bas[] asm("_binary_index_gz_start");
extern const uint8_t index_son[] asm("_binary_index_gz_end");
extern const uint8_t acil_bas[] asm("_binary_acil_gz_start");
extern const uint8_t acil_son[] asm("_binary_acil_gz_end");

namespace ag {
namespace {

const char* const ETIKET = "ag";
const char* const ANA_SAYFA = "http://4.3.2.1/";
constexpr size_t GOVDE_EN_COK = 1024;         // en büyük çağrı JSON'u bundan küçük / larger than any valid call
constexpr int64_t ISTEK_SURESI_US = 8000000;  // damlatan istemci sunucuyu tutamasın / no slow-trickle hogging

esp_netif_t* arayuz = nullptr;
Api api_islevi = nullptr;
std::string simdiki_ssid;
uint8_t simdiki_kanal = 0;

// ---------------------------------------------------------------- Wi-Fi

esp_err_t ap_ayari(const std::string& ssid, uint8_t kanal) {
  wifi_config_t w = {};
  const size_t n = ssid.size() < sizeof w.ap.ssid ? ssid.size() : sizeof w.ap.ssid;
  std::memcpy(w.ap.ssid, ssid.data(), n);
  w.ap.ssid_len = n;
  w.ap.channel = kanal;
  w.ap.authmode = WIFI_AUTH_OPEN;
  w.ap.max_connection = ESP_WIFI_MAX_CONN_NUM;
  w.ap.beacon_interval = 100;
  return esp_wifi_set_config(WIFI_IF_AP, &w);
}

void wifi_baslat(const std::string& ssid, uint8_t kanal) {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  arayuz = esp_netif_create_default_wifi_ap();

  wifi_init_config_t ilk = WIFI_INIT_CONFIG_DEFAULT();
  ilk.nvs_enable = 0;
  ESP_ERROR_CHECK(esp_wifi_init(&ilk));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
  ESP_ERROR_CHECK(ap_ayari(ssid, kanal));
  ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20));
  ESP_ERROR_CHECK(esp_wifi_start());
  // 17 dBm: pil ve LoRa ile aynı ana denk gelen akım tepesi için / battery, and current peaks alongside LoRa
  ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_max_tx_power(68));
  // sessizce giden telefonun yeri boşalsın / free the slot of a phone that left silently
  ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_inactive_time(WIFI_IF_AP, 120));
  simdiki_ssid = ssid;
  simdiki_kanal = kanal;

  esp_netif_ip_info_t ip = {};
  IP4_ADDR(&ip.ip, 4, 3, 2, 1);
  IP4_ADDR(&ip.gw, 4, 3, 2, 1);
  IP4_ADDR(&ip.netmask, 255, 255, 255, 0);
  ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_dhcps_stop(arayuz));
  ESP_ERROR_CHECK(esp_netif_set_ip_info(arayuz, &ip));
  // RFC 8910: captive portal adresi / captive portal URI. DNS seçeneğini lwIP kendi adresiyle doldurur.
  static char uri[] = "http://4.3.2.1/";
  ESP_ERROR_CHECK_WITHOUT_ABORT(
      esp_netif_dhcps_option(arayuz, ESP_NETIF_OP_SET, ESP_NETIF_CAPTIVEPORTAL_URI, uri, sizeof uri - 1));
  ESP_ERROR_CHECK(esp_netif_dhcps_start(arayuz));
}

// ---------------------------------------------------------------- DNS

// Her A sorgusuna 4.3.2.1; öbür türlere boş yanıt. / 4.3.2.1 for every A query, empty answer otherwise.
void dns_gorevi(void*) {
  const int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  sockaddr_in adres = {};
  adres.sin_family = AF_INET;
  adres.sin_port = htons(53);
  adres.sin_addr.s_addr = htonl(INADDR_ANY);
  if (s < 0 || bind(s, reinterpret_cast<sockaddr*>(&adres), sizeof adres) != 0) {
    ESP_LOGE(ETIKET, "DNS acilamadi: %d", errno);
    abort();  // captive portal'sız fener işe yaramaz; yeniden başla / useless without it, restart
  }
  static uint8_t p[512 + 16];
  for (;;) {
    sockaddr_in kimden = {};
    socklen_t kimden_n = sizeof kimden;
    const int n = recvfrom(s, p, 512, 0, reinterpret_cast<sockaddr*>(&kimden), &kimden_n);
    if (n < 0) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    // yalnız tek sorulu, olağan sorgu / a plain query with exactly one question
    if (n < 17 || (p[2] & 0xF8) != 0 || p[4] != 0 || p[5] != 1) continue;
    int i = 12;
    while (i < n && p[i] != 0 && p[i] < 64) i += p[i] + 1;
    if (i + 5 > n || p[i] != 0) continue;
    const int soru_sonu = i + 5;
    const bool a_kaydi = p[i + 1] == 0 && p[i + 2] == 1 && p[i + 3] == 0 && p[i + 4] == 1;
    p[2] = 0x84 | (p[2] & 0x01);  // yanıt, yetkili, RD kopyalanır / response, authoritative, copy RD
    p[3] = 0x80;
    p[6] = 0;
    p[7] = a_kaydi ? 1 : 0;
    p[8] = p[9] = p[10] = p[11] = 0;
    int son = soru_sonu;
    if (a_kaydi) {
      static const uint8_t yanit[16] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 30, 0, 4, 4, 3, 2, 1};
      std::memcpy(p + son, yanit, sizeof yanit);
      son += sizeof yanit;
    }
    sendto(s, p, son, 0, reinterpret_cast<sockaddr*>(&kimden), kimden_n);
  }
}

// ---------------------------------------------------------------- HTTP

// İstemcinin MAC'i DHCP kirasından. Bilinmiyorsa ya da belirsizse false: tahmin edilmez.
// The client's MAC from its DHCP lease. False when unknown or ambiguous: never guess.
bool mac_bul(int fd, fener::Mac& mac) {
  sockaddr_in es = {};
  socklen_t es_n = sizeof es;
  if (getpeername(fd, reinterpret_cast<sockaddr*>(&es), &es_n) != 0 || es.sin_family != AF_INET) return false;

  wifi_sta_list_t liste = {};
  if (esp_wifi_ap_get_sta_list(&liste) != ESP_OK || liste.num <= 0) return false;
  esp_netif_pair_mac_ip_t cift[ESP_WIFI_MAX_CONN_NUM] = {};
  int n = liste.num < ESP_WIFI_MAX_CONN_NUM ? liste.num : ESP_WIFI_MAX_CONN_NUM;
  for (int i = 0; i < n; i++) std::memcpy(cift[i].mac, liste.sta[i].mac, 6);
  if (esp_netif_dhcps_get_clients_by_mac(arayuz, n, cift) != ESP_OK) return false;

  int bulunan = 0;
  for (int i = 0; i < n; i++) {
    if (cift[i].ip.addr == es.sin_addr.s_addr) {
      std::memcpy(mac.b, cift[i].mac, 6);
      bulunan++;
    }
  }
  return bulunan == 1;
}

const char* durum_satiri(int kod) {
  switch (kod) {
    case 200: return "200 OK";
    case 201: return "201 Created";
    case 400: return "400 Bad Request";
    case 404: return "404 Not Found";
    case 405: return "405 Method Not Allowed";
    case 413: return "413 Payload Too Large";
    case 429: return "429 Too Many Requests";
    case 503: return "503 Service Unavailable";
    case 507: return "507 Insufficient Storage";
    default: return "500 Internal Server Error";
  }
}

// Her yanıttan sonra bağlantı kapanır: az sayıda soket hiç dolmaz.
// Close after every response so the few sockets never stay occupied.
void kapat(httpd_req_t* r) { httpd_sess_trigger_close(r->handle, httpd_req_to_sockfd(r)); }

esp_err_t yanitla(httpd_req_t* r, const char* durum, const char* tur, const char* govde, ssize_t n) {
  httpd_resp_set_status(r, durum);
  httpd_resp_set_type(r, tur);
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_set_hdr(r, "Connection", "close");
  const esp_err_t e = httpd_resp_send(r, govde, n);
  kapat(r);
  return e;
}

esp_err_t json_yanitla(httpd_req_t* r, int kod, const std::string& json) {
  return yanitla(r, durum_satiri(kod), "application/json; charset=utf-8", json.data(), json.size());
}

esp_err_t yonlendir(httpd_req_t* r) {
  httpd_resp_set_hdr(r, "Location", ANA_SAYFA);
  // iOS gövdesiz yönlendirmeyi captive portal saymayabiliyor / iOS wants a body with the redirect
  static const char govde[] = "<!doctype html><title>Fener</title><a href=\"http://4.3.2.1/\">Devam et</a>";
  return yanitla(r, "302 Found", "text/html; charset=utf-8", govde, sizeof govde - 1);
}

esp_err_t sayfa_yolla(httpd_req_t* r, const uint8_t* bas, const uint8_t* son) {
  httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
  return yanitla(r, "200 OK", "text/html; charset=utf-8", reinterpret_cast<const char*>(bas), son - bas);
}

esp_err_t api_istegi(httpd_req_t* r, const std::string& yol) {
  if (r->method != HTTP_GET && r->method != HTTP_POST) return json_yanitla(r, 405, "{\"hata\":\"Desteklenmiyor\"}");
  // gövdenin kalanını httpd okuyup atar (süre sınırlı); okunmadan kapatmak yanıtı da düşürür
  // httpd drains the rest within the deadline; closing with unread data would reset away the reply
  if (r->content_len > GOVDE_EN_COK) return json_yanitla(r, 413, "{\"hata\":\"İstek çok büyük\"}");
  std::string govde(r->content_len, '\0');
  for (size_t okunan = 0; okunan < govde.size();) {
    const int n = httpd_req_recv(r, &govde[okunan], govde.size() - okunan);
    if (n <= 0) return ESP_FAIL;  // yarım istek işlenmez / a partial request is never processed
    okunan += n;
  }
  fener::Mac kim = {};
  if (!mac_bul(httpd_req_to_sockfd(r), kim)) {
    return json_yanitla(r, 503, "{\"hata\":\"Telefonun tanınamadı. Wi-Fi'ı kapatıp yeniden bağlan.\"}");
  }
  const fener::Yanit y = api_islevi(r->method == HTTP_GET ? "GET" : "POST", yol, govde, kim);
  return json_yanitla(r, y.kod, y.json);
}

esp_err_t istek(httpd_req_t* r) {
  std::string yol(r->uri);
  const size_t soru = yol.find('?');
  if (soru != std::string::npos) yol.resize(soru);

  if (yol.rfind("/api/", 0) == 0) return api_istegi(r, yol);
  if (r->method == HTTP_GET) {
    if (yol == "/" || yol == "/index.html") return sayfa_yolla(r, index_bas, index_son);
    if (yol == "/acil" || yol == "/acil.html") return sayfa_yolla(r, acil_bas, acil_son);
  }
  return yonlendir(r);
}

esp_err_t bilinmeyen(httpd_req_t* r, httpd_err_code_t) { return yonlendir(r); }

// İlk bayttan itibaren süresi dolan bağlantıdan artık okunmaz.
// Stop reading from a connection once its request has taken too long, counted from the first byte.
int sureli_oku(httpd_handle_t sunucu, int fd, char* hedef, size_t n, int bayrak) {
  auto* bas = static_cast<int64_t*>(httpd_sess_get_transport_ctx(sunucu, fd));
  if (bas != nullptr) {
    if (*bas == 0) *bas = esp_timer_get_time();
    if (esp_timer_get_time() - *bas > ISTEK_SURESI_US) return HTTPD_SOCK_ERR_FAIL;
  }
  const int okunan = recv(fd, hedef, n, bayrak);
  if (okunan < 0) return (errno == EAGAIN || errno == EINTR) ? HTTPD_SOCK_ERR_TIMEOUT : HTTPD_SOCK_ERR_FAIL;
  return okunan;
}

esp_err_t baglanti_acildi(httpd_handle_t sunucu, int fd) {
  auto* bas = static_cast<int64_t*>(calloc(1, sizeof(int64_t)));
  if (bas == nullptr) return ESP_ERR_NO_MEM;
  httpd_sess_set_transport_ctx(sunucu, fd, bas, free);
  return httpd_sess_set_recv_override(sunucu, fd, sureli_oku);
}

void http_baslat() {
  // telefonların yoklamaları günlüğü doldurmasın / probe noise would flood the serial link
  for (const char* e : {"httpd", "httpd_uri", "httpd_txrx", "httpd_parse", "httpd_sess"}) {
    esp_log_level_set(e, ESP_LOG_NONE);
  }
  httpd_config_t ayar = HTTPD_DEFAULT_CONFIG();
  ayar.stack_size = 8192;
  ayar.max_open_sockets = 12;  // LWIP_MAX_SOCKETS(16) - 3 (httpd) - 1 (DNS)
  ayar.backlog_conn = 8;
  ayar.lru_purge_enable = true;
  ayar.recv_wait_timeout = 3;
  ayar.send_wait_timeout = 3;
  ayar.uri_match_fn = httpd_uri_match_wildcard;
  ayar.open_fn = baglanti_acildi;
  httpd_handle_t sunucu = nullptr;
  ESP_ERROR_CHECK(httpd_start(&sunucu, &ayar));
  for (const httpd_method_t m : {HTTP_GET, HTTP_POST, HTTP_HEAD}) {
    httpd_uri_t u = {};
    u.uri = "/*";
    u.method = m;
    u.handler = istek;
    ESP_ERROR_CHECK(httpd_register_uri_handler(sunucu, &u));
  }
  ESP_ERROR_CHECK(httpd_register_err_handler(sunucu, HTTPD_404_NOT_FOUND, bilinmeyen));
  ESP_ERROR_CHECK(httpd_register_err_handler(sunucu, HTTPD_405_METHOD_NOT_ALLOWED, bilinmeyen));
}

}  // namespace

void baslat(const std::string& ssid, uint8_t kanal, Api api) {
  api_islevi = api;
  wifi_baslat(ssid, kanal);
  if (xTaskCreate(dns_gorevi, "dns", 3072, nullptr, 3, nullptr) != pdPASS) abort();
  http_baslat();
}

void ayarla(const std::string& ssid, uint8_t kanal) {
  if (ssid == simdiki_ssid && kanal == simdiki_kanal) return;
  if (ESP_ERROR_CHECK_WITHOUT_ABORT(ap_ayari(ssid, kanal)) == ESP_OK) {
    simdiki_ssid = ssid;
    simdiki_kanal = kanal;
  }
}

int telefon_sayisi() {
  wifi_sta_list_t liste = {};
  return esp_wifi_ap_get_sta_list(&liste) == ESP_OK ? liste.num : 0;
}

}  // namespace ag
