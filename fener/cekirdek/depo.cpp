// Kalıcı kayıt ve çağrı deposu. Her kayıt iki yuvaya sırayla yazılır: yarım yazım eskisini bozmaz.
// Persistence: every record alternates between two keys, so a torn write leaves the previous copy intact.
#include <cstdio>

#include "ic.h"

namespace fener {
namespace {

constexpr uint8_t K_SIHIR = 0xFE, K_SURUM = 1;
constexpr size_t K_BAS = 8, K_EN_COK = 256;  // [sihir][sürüm][boy u16][nesil u32] veri [crc32]
static_assert(sizeof(CagriDisk) + K_BAS + 4 <= K_EN_COK, "kayit buyuk");

void yuva_adi(const char* ad, int yuva, char c[16]) { snprintf(c, 16, "%.13s%c", ad, yuva ? 'b' : 'a'); }
void cagri_adi(int i, char c[16]) { snprintf(c, 16, "c%02u", static_cast<unsigned>(i)); }

}  // namespace

bool Motor::kayit_yukle(const char* ad, void* veri, size_t n, Yuva& y) {
  uint8_t b[K_EN_COK];
  bool var = false;
  for (int i = 0; i < 2; i++) {
    char tam[16];
    yuva_adi(ad, i, tam);
    size_t l = o.oku(tam, b, sizeof b);
    if (l != K_BAS + n + 4 || b[0] != K_SIHIR || b[1] != K_SURUM || static_cast<size_t>(b[2] | b[3] << 8) != n) continue;
    uint32_t crc, nesil;
    memcpy(&crc, b + K_BAS + n, 4);
    memcpy(&nesil, b + 4, 4);
    if (crc != kod::crc32(b, K_BAS + n) || (var && nesil <= y.nesil)) continue;
    memcpy(veri, b + K_BAS, n);
    y.nesil = nesil, y.son = static_cast<uint8_t>(i);
    var = true;
  }
  return var;
}

bool Motor::kayit_yaz(const char* ad, const void* veri, size_t n, Yuva& y) {
  uint8_t b[K_EN_COK], geri[K_EN_COK];
  uint32_t nesil = y.nesil + 1;
  b[0] = K_SIHIR, b[1] = K_SURUM;
  b[2] = static_cast<uint8_t>(n), b[3] = static_cast<uint8_t>(n >> 8);
  memcpy(b + 4, &nesil, 4);
  memcpy(b + K_BAS, veri, n);
  uint32_t crc = kod::crc32(b, K_BAS + n);
  memcpy(b + K_BAS + n, &crc, 4);
  size_t boy = K_BAS + n + 4;
  int hedef_yuva = y.son ^ 1;
  char tam[16];
  yuva_adi(ad, hedef_yuva, tam);
  o.sakla(tam, b, boy);
  // sakla hata döndürmez (NVS dolu olabilir): geri okuyup doğrula
  if (o.oku(tam, geri, sizeof geri) != boy || memcmp(b, geri, boy) != 0) return false;
  y.nesil = nesil, y.son = static_cast<uint8_t>(hedef_yuva);
  return true;
}

void Motor::yukle() {
  if (!kayit_yukle("ayar", &ayar, sizeof ayar, y_ayar)) ayar = AyarDisk{};
  ayar.ad[FENER_AD_EN_COK] = 0;
  if (!kayit_yukle("sayac", &sayac, sizeof sayac, y_sayac)) sayac = SayacDisk{0, 0, 1};
  if (!kayit_yukle("duyuru", &duyuru, sizeof duyuru, y_duyuru) || duyuru.cag != ayar.cag) duyuru = DuyuruDisk{};
  duyuru.metin[DUYURU_EN_COK] = 0;
  saat_taban = sayac.saat_s;
  for (int i = 0; i < CAGRI_EN_COK; i++) {
    CagriKayit& c = cagri[i];
    char ad[16];
    cagri_adi(i, ad);
    if (!kayit_yukle(ad, &c.d, sizeof c.d, c.yuva)) continue;
    c.d.ad[AD_EN_COK] = c.d.notu[NOT_EN_COK] = c.d.mesaj[MESAJ_EN_COK] = 0;
    if (c.d.no == 0 || c.d.tur < 1 || c.d.tur > 7 || c.d.asama > 4) continue;
    saat_taban = std::max(saat_taban, std::max(c.d.dogum_s, c.d.bitti_s));
    if (static_cast<int16_t>(c.d.no - sayac.sonraki_no) >= 0) sayac.sonraki_no = static_cast<uint16_t>(c.d.no + 1);
    c.dolu = c.d.cag == ayar.cag;  // eski anahtarın çağrıları yok sayılır
  }
}

bool Motor::sayac_yaz() {
  sayac.saat_s = saat();
  saat_yazim = simdi();
  return kayit_yaz("sayac", &sayac, sizeof sayac, y_sayac);
}

void Motor::cagri_yaz(CagriKayit& c) {
  char ad[16];
  cagri_adi(static_cast<int>(&c - cagri), ad);
  c.kirli = !kayit_yaz(ad, &c.d, sizeof c.d, c.yuva);
  if (c.kirli) o.seri_yaz("fener: cagri diske yazilamadi, yeniden denenecek");
}

void Motor::duyuru_yaz() {
  duyuru.cag = ayar.cag;
  kayit_yaz("duyuru", &duyuru, sizeof duyuru, y_duyuru);
}

// Boş yuva; yoksa biten/iptali onaylanmış en eski; acil çağrı kutudaki "güvendeyim"i de itebilir.
CagriKayit* Motor::yer_bul(uint8_t tur) {
  for (auto& c : cagri)
    if (!c.dolu || !gorunur(c)) return &c;
  auto en_eski = [this](auto uygun) {
    CagriKayit* s = nullptr;
    for (auto& c : cagri)
      if (uygun(c) && (!s || static_cast<int16_t>(c.d.no - s->d.no) < 0)) s = &c;
    return s;
  };
  CagriKayit* s = en_eski([](const CagriKayit& c) { return c.d.asama == 4 || (c.d.iptal && c.d.onayli); });
  if (!s && acil(tur))
    s = en_eski([](const CagriKayit& c) {
      return c.d.tur == static_cast<uint8_t>(Tur::GUVENDE) && c.d.asama >= 1 && c.d.onayli;
    });
  return s;
}

CagriKayit* Motor::cagri_ekle(uint8_t tur, uint8_t kisi, const char* ad, const char* notu, const Mac& kim) {
  CagriKayit* c = yer_bul(tur);
  if (!c) return nullptr;
  c->dolu = false;
  uint16_t no = sayac.sonraki_no;
  while (no == 0 || cagri_bul(no)) no++;
  sayac.sonraki_no = static_cast<uint16_t>(no + 1);
  sayac_yaz();  // numara bir daha verilmesin; yazılamazsa yüklemede çağrılardan bulunur
  c->d = CagriDisk{};
  c->d.no = no, c->d.tur = tur, c->d.kisi = kisi, c->d.cag = ayar.cag;
  c->d.dogum_s = saat();
  memcpy(c->d.kim, kim.b, 6);
  kopyala(c->d.ad, ad);
  kopyala(c->d.notu, notu);
  c->dolu = true;
  c->deneme = 0, c->vade = simdi(), c->son_tx = 0, c->son_durum = 0, c->son_durum_kaynak = 0;
  c->seri_surum = kod::SURUM_BILINMIYOR;
  fener_k = 0;
  cagri_yaz(*c);
  return c;
}

void Motor::icerik_degisti(CagriKayit& c) {
  c.d.surum = (c.d.surum + 1) & 0x7F;
  c.d.onayli = 0;
  c.deneme = 0;
  // Art arda düzeltmeler telsizi doldurmasın
  c.vade = c.son_tx ? std::max<uint64_t>(simdi(), c.son_tx + 10000) : simdi();
  fener_k = 0;
  cagri_yaz(c);
}

bool Motor::ayarla(uint16_t id, const char* ad, const uint8_t anahtar[16]) {
  AyarDisk yeni{};
  yeni.id = id, yeni.eslesti = 1;
  memcpy(yeni.anahtar, anahtar, 16);
  kopyala(yeni.ad, ad);
  bool anahtar_yeni = !ayar.eslesti || memcmp(ayar.anahtar, anahtar, 16) != 0;
  bool degisti = ayar.eslesti && anahtar_yeni;  // eşleşmemişken alınan çağrılar korunur
  yeni.cag = static_cast<uint8_t>(ayar.cag + (degisti ? 1 : 0));
  if (memcmp(&yeni, &ayar, sizeof yeni) == 0) return true;
  if (!kayit_yaz("ayar", &yeni, sizeof yeni, y_ayar)) return false;
  ayar = yeni;
  if (degisti) {
    for (auto& c : cagri) c.dolu = false;
    duyuru = DuyuruDisk{};
    if (sayac.acilis == 0xFFFF) {  // yeni anahtar: nonce alanı temiz
      sayac.acilis = 1;
      radyo_tamam = sayac_yaz();
    }
  }
  if (anahtar_yeni) {
    ag_sifirla();
    for (auto& c : cagri) c.deneme = 0, c.vade = simdi();
  }
  return true;
}

void Motor::kalici_adim() {
  uint64_t t = simdi();
  if (t - saat_yazim >= 300000) {  // yaş ve 24 saat sayacı resetten sonra sürsün; yalnız çağrı varken
    bool var = false;
    for (auto& c : cagri) var |= gorunur(c);
    if (var) sayac_yaz();
    saat_yazim = t;
  }
  if (t - kirli_deneme >= 30000) {
    kirli_deneme = t;
    for (auto& c : cagri)
      if (c.dolu && c.kirli) cagri_yaz(c);
    if (!radyo_tamam && sayac.acilis < 0xFFFF) radyo_tamam = sayac_yaz();
  }
}

}  // namespace fener
