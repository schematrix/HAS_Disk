// Paket kodlayıcı ve metin süzgeci (çekirdeğe özel; testler de kullanır).
// Wire codec and text filter (private to the core; tests use it too).
#pragma once
#include <cstring>

#include "fener.h"

namespace fener::kod {

constexpr uint8_t SIHIR = 0xF1;
constexpr uint8_t TTL_BAS = 5;
constexpr size_t BASLIK = 9, ETIKET = 8, YUK_EN_COK = PAKET_EN_COK - BASLIK - ETIKET;
constexpr uint8_t SURUM_BILINMIYOR = 0xFF;  // DURUM: merkez hangi içeriğe yanıt olduğunu bilmiyor

struct Baslik {
  uint8_t ttl;
  uint16_t kaynak, acilis, sira;
  Tip tip;
};

// Paket boyu, olmazsa 0 / packet length, 0 on failure
size_t paketle(const uint8_t anahtar[16], const Baslik& b, const uint8_t* yuk, size_t n, uint8_t cikis[PAKET_EN_COK]);
// Yük boyu; boy, sihir ya da etiket tutmazsa -1 / payload length, -1 if size, magic or tag is wrong
int paket_coz(const uint8_t anahtar[16], const uint8_t* p, size_t n, Baslik& b, uint8_t yuk[YUK_EN_COK]);

struct Cagri {
  uint16_t no;
  uint8_t tur, kisi;
  bool iptal;
  uint8_t surum;  // içerik sürümü 0..127, bayrak bit1..7 / content revision
  uint32_t yas;
  char ad[AD_EN_COK + 1], notu[NOT_EN_COK + 1];
};
struct Durum {
  uint16_t hedef, no;
  uint8_t asama;
  char mesaj[MESAJ_EN_COK + 1];
  uint8_t surum;  // yanıtlanan CAGRI sürümü / revision this answers
};
struct Onay {
  uint16_t no;
  uint8_t asama, ozet;  // ozet: mesajın özeti / digest of the message
};
struct Nabiz {
  uint16_t pil_mv;
  uint32_t calisma_dk;
  uint8_t bekleyen, telefon;
  uint16_t duyuru_no;
  uint8_t surum;
};
struct Duyuru {
  uint16_t no;
  char metin[DUYURU_EN_COK + 1];
};

// yaz: yük boyunu döndürür. coz: her sınır denetlenir, fazla bayt da ret.
// yaz returns the payload length; coz checks every bound and rejects trailing bytes.
size_t yaz(const Cagri& c, uint8_t p[YUK_EN_COK]);
size_t yaz(const Durum& d, uint8_t p[YUK_EN_COK]);
size_t yaz(const Onay& o, uint8_t p[YUK_EN_COK]);
size_t yaz(const Nabiz& v, uint8_t p[YUK_EN_COK]);
size_t yaz(const Duyuru& d, uint8_t p[YUK_EN_COK]);
bool coz(const uint8_t* p, size_t n, Cagri& c);
bool coz(const uint8_t* p, size_t n, Durum& d);
bool coz(const uint8_t* p, size_t n, Onay& o);
bool coz(const uint8_t* p, size_t n, Nabiz& v);
bool coz(const uint8_t* p, size_t n, Duyuru& d);

// strnlen POSIX'e özgü; katı C++ kipinde yok / strnlen is POSIX only
inline size_t boy(const char* s, size_t en_cok) {
  const void* son = memchr(s, 0, en_cok);
  return son ? static_cast<size_t>(static_cast<const char*>(son) - s) : en_cok;
}

// Geçerli UTF-8, denetim karakteri yok, karakter sınırında kesik. c en az en_cok+1 bayt.
// Valid UTF-8, no control characters, cut on a character boundary. Returns bytes written.
size_t temizle(const char* g, size_t n, char* c, size_t en_cok);

uint32_t crc32(const void* p, size_t n);

}  // namespace fener::kod
