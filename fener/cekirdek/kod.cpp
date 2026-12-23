#include "kod.h"

#include <cstring>

#include "mbedtls/ccm.h"

namespace fener {

// SF10, BW125, CR4/5, açık başlık, CRC, 12 sembol ön ek: sembol 8192 µs.
uint32_t yayin_suresi_ms(size_t bayt) {
  size_t sembol = 8 + (8 * bayt + 4 + 39) / 40 * 5;
  return static_cast<uint32_t>(((sembol * 4 + 65) * 2048 + 999) / 1000);  // ön ek 16.25 sembol
}

namespace kod {
namespace {

void ekle16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}
uint16_t al16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }

// AAD: ttl dışındaki başlık; nonce: kaynak, açılış, sıra, tip + sıfır.
void aad_nonce(const uint8_t* p, uint8_t aad[8], uint8_t nonce[13]) {
  aad[0] = p[0];
  memcpy(aad + 1, p + 2, 7);
  memset(nonce, 0, 13);
  memcpy(nonce, p + 2, 7);
}

bool ccm(const uint8_t anahtar[16], bool sifrele, const uint8_t* baslik, const uint8_t* g, size_t n, uint8_t* c,
         uint8_t* etiket) {
  uint8_t aad[8], nonce[13];
  aad_nonce(baslik, aad, nonce);
  mbedtls_ccm_context ctx;
  mbedtls_ccm_init(&ctx);
  int r = mbedtls_ccm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, anahtar, 128);
  if (r == 0) {
    r = sifrele ? mbedtls_ccm_encrypt_and_tag(&ctx, n, nonce, sizeof nonce, aad, sizeof aad, g, c, etiket, ETIKET)
                : mbedtls_ccm_auth_decrypt(&ctx, n, nonce, sizeof nonce, aad, sizeof aad, g, c, etiket, ETIKET);
  }
  mbedtls_ccm_free(&ctx);
  return r == 0;
}

struct Yazici {
  uint8_t* p;
  size_t n = 0;
  void u8(uint8_t v) { p[n++] = v; }
  void u16(uint16_t v) { ekle16(p + n, v), n += 2; }
  void u32(uint32_t v) { u16(static_cast<uint16_t>(v)), u16(static_cast<uint16_t>(v >> 16)); }
  void metin(const char* s, size_t en_cok) {
    size_t l = boy(s, en_cok);
    u8(static_cast<uint8_t>(l));
    memcpy(p + n, s, l);
    n += l;
  }
};

struct Okuyucu {
  const uint8_t* p;
  size_t n;
  bool tamam = true;
  const uint8_t* al(size_t k) {
    if (!tamam || k > n) {
      tamam = false;
      return nullptr;
    }
    const uint8_t* r = p;
    p += k, n -= k;
    return r;
  }
  uint8_t u8() {
    const uint8_t* r = al(1);
    return r ? *r : 0;
  }
  uint16_t u16() {
    const uint8_t* r = al(2);
    return r ? al16(r) : 0;
  }
  uint32_t u32() {
    uint32_t a = u16();
    return a | static_cast<uint32_t>(u16()) << 16;
  }
  void metin(char* c, size_t en_cok) {
    size_t l = u8();
    if (l > en_cok) tamam = false;
    const uint8_t* r = al(l);
    c[0] = 0;
    if (r) temizle(reinterpret_cast<const char*>(r), l, c, en_cok);
  }
  bool bitti() const { return tamam && n == 0; }
};

}  // namespace

size_t paketle(const uint8_t anahtar[16], const Baslik& b, const uint8_t* yuk, size_t n, uint8_t cikis[PAKET_EN_COK]) {
  if (n == 0 || n > YUK_EN_COK) return 0;
  cikis[0] = SIHIR;
  cikis[1] = b.ttl;
  ekle16(cikis + 2, b.kaynak);
  ekle16(cikis + 4, b.acilis);
  ekle16(cikis + 6, b.sira);
  cikis[8] = static_cast<uint8_t>(b.tip);
  if (!ccm(anahtar, true, cikis, yuk, n, cikis + BASLIK, cikis + BASLIK + n)) return 0;
  return BASLIK + n + ETIKET;
}

int paket_coz(const uint8_t anahtar[16], const uint8_t* p, size_t n, Baslik& b, uint8_t yuk[YUK_EN_COK]) {
  if (!p || n <= BASLIK + ETIKET || n > PAKET_EN_COK || p[0] != SIHIR) return -1;
  size_t l = n - BASLIK - ETIKET;
  uint8_t etiket[ETIKET];
  memcpy(etiket, p + BASLIK + l, ETIKET);
  if (!ccm(anahtar, false, p, p + BASLIK, l, yuk, etiket)) return -1;
  b = {p[1], al16(p + 2), al16(p + 4), al16(p + 6), static_cast<Tip>(p[8])};
  return static_cast<int>(l);
}

size_t yaz(const Cagri& c, uint8_t p[YUK_EN_COK]) {
  Yazici y{p};
  y.u16(c.no), y.u8(c.tur), y.u8(c.kisi);
  y.u8(static_cast<uint8_t>((c.iptal ? 1 : 0) | c.surum << 1));
  y.u32(c.yas);
  y.metin(c.ad, AD_EN_COK), y.metin(c.notu, NOT_EN_COK);
  return y.n;
}
bool coz(const uint8_t* p, size_t n, Cagri& c) {
  Okuyucu o{p, n};
  c.no = o.u16(), c.tur = o.u8(), c.kisi = o.u8();
  uint8_t bayrak = o.u8();
  c.iptal = bayrak & 1, c.surum = static_cast<uint8_t>(bayrak >> 1);
  c.yas = o.u32();
  o.metin(c.ad, AD_EN_COK), o.metin(c.notu, NOT_EN_COK);
  return o.bitti() && c.no && c.tur >= 1 && c.tur <= 7 && c.kisi >= 1 && c.kisi <= 99;
}

size_t yaz(const Durum& d, uint8_t p[YUK_EN_COK]) {
  Yazici y{p};
  y.u16(d.hedef), y.u16(d.no), y.u8(d.asama);
  y.metin(d.mesaj, MESAJ_EN_COK);
  y.u8(d.surum);
  return y.n;
}
bool coz(const uint8_t* p, size_t n, Durum& d) {
  Okuyucu o{p, n};
  d.hedef = o.u16(), d.no = o.u16(), d.asama = o.u8();
  o.metin(d.mesaj, MESAJ_EN_COK);
  d.surum = o.u8();
  return o.bitti() && d.hedef && d.asama <= 4 && (d.no == 0 || d.asama >= 1);
}

size_t yaz(const Onay& v, uint8_t p[YUK_EN_COK]) {
  Yazici y{p};
  y.u16(v.no), y.u8(v.asama), y.u8(v.ozet);
  return y.n;
}
bool coz(const uint8_t* p, size_t n, Onay& v) {
  Okuyucu o{p, n};
  v.no = o.u16(), v.asama = o.u8(), v.ozet = o.u8();
  return o.bitti() && v.no && v.asama >= 1 && v.asama <= 4;
}

size_t yaz(const Nabiz& v, uint8_t p[YUK_EN_COK]) {
  Yazici y{p};
  y.u16(v.pil_mv), y.u32(v.calisma_dk), y.u8(v.bekleyen), y.u8(v.telefon), y.u16(v.duyuru_no), y.u8(v.surum);
  return y.n;
}
bool coz(const uint8_t* p, size_t n, Nabiz& v) {
  Okuyucu o{p, n};
  v.pil_mv = o.u16(), v.calisma_dk = o.u32(), v.bekleyen = o.u8(), v.telefon = o.u8();
  v.duyuru_no = o.u16(), v.surum = o.u8();
  return o.bitti();
}

size_t yaz(const Duyuru& d, uint8_t p[YUK_EN_COK]) {
  Yazici y{p};
  y.u16(d.no);
  y.metin(d.metin, DUYURU_EN_COK);
  return y.n;
}
bool coz(const uint8_t* p, size_t n, Duyuru& d) {
  Okuyucu o{p, n};
  d.no = o.u16();
  o.metin(d.metin, DUYURU_EN_COK);
  return o.bitti() && d.no;
}

size_t temizle(const char* g, size_t n, char* c, size_t en_cok) {
  const uint8_t* s = reinterpret_cast<const uint8_t*>(g);
  size_t yazilan = 0;
  for (size_t i = 0; i < n;) {
    uint8_t ilk = s[i];
    size_t l = ilk < 0x80 ? 1 : ilk >= 0xC2 && ilk <= 0xDF ? 2 : (ilk & 0xF0) == 0xE0 ? 3 : ilk >= 0xF0 && ilk <= 0xF4 ? 4 : 0;
    if (l == 0 || l > n - i) {
      i++;
      continue;
    }
    uint32_t k = l == 1 ? ilk : ilk & (0x7Fu >> l);
    size_t j = 1;
    for (; j < l && (s[i + j] & 0xC0) == 0x80; j++) k = k << 6 | (s[i + j] & 0x3F);
    if (j < l || (l == 3 && k < 0x800) || (l == 4 && k < 0x10000) || (k >= 0xD800 && k <= 0xDFFF) || k > 0x10FFFF) {
      i++;
      continue;
    }
    i += l;
    bool bosluk = k == '\t' || k == '\n' || k == '\r';
    // C0, DEL, C1, satır ayırıcılar ve yön değiştiriciler (panoda sahte metin) atılır
    if (!bosluk && (k < 0x20 || (k >= 0x7F && k <= 0x9F) || (k >= 0x2028 && k <= 0x202E) || (k >= 0x2066 && k <= 0x2069)))
      continue;
    if (l > en_cok - yazilan) break;
    if (bosluk)
      c[yazilan++] = ' ';
    else
      memcpy(c + yazilan, s + i - l, l), yazilan += l;
  }
  c[yazilan] = 0;
  return yazilan;
}

uint32_t crc32(const void* p, size_t n) {
  const uint8_t* s = static_cast<const uint8_t*>(p);
  uint32_t c = 0xFFFFFFFFu;
  while (n--) {
    c ^= *s++;
    for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1)));
  }
  return ~c;
}

}  // namespace kod
}  // namespace fener
