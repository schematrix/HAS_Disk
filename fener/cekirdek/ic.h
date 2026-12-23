// Çekirdeğin iç durumu; yalnız cekirdek/*.cpp içerir. / Internal state, included by cekirdek/*.cpp only.
// depo.cpp: kalıcı kayıt; ag.cpp: radyo; arayuz.cpp: telefon HTTP ve USB seri.
#pragma once
#include <cstring>

#include "kod.h"

namespace fener {

constexpr int AKTARIM_EN_COK = 24, KAYNAK_EN_COK = 64, ONAY_EN_COK = 8, NABIZ_YANIT_EN_COK = 8;
constexpr int DURUM_EN_COK = 128, IZ_EN_COK = 128, HEDEF_EN_COK = 64, SINIR_EN_COK = 24;
constexpr size_t FENER_AD_EN_COK = 40, SATIR_EN_COK = 512, GOVDE_EN_COK = 768;

constexpr uint64_t MERKEZ_MS = 90000;
constexpr uint64_t KUTU_VAR_MS = 45ull * 60000;
constexpr uint64_t SESSIZ_MS = 5ull * 60000;  // bu kadar kutu sesi yoksa "sessizdi" say
constexpr uint32_t BITTI_GOSTER_S = 86400;
constexpr uint64_t SINIR_PENCERE_MS = 10ull * 60000;
constexpr int YENI_SINIRI = 4, DEGISIKLIK_SINIRI = 20;

// Havada kalma bütçesi. kova birimi: 0,1 ms (saatte 360 s = ms başına 1 birim).
constexpr uint32_t SAATLIK_MS = 360000, KOVA_BAS_MS = 60000, AYRILAN_MS = KOVA_BAS_MS * 2 / 5;

// ---- Kalıcı kayıtlar / persistent records (CRC'li, A/B yuvalı) ----
struct AyarDisk {
  uint16_t id;
  uint8_t eslesti, cag;  // cag: anahtar değiştikçe artar; eski çağrılar böyle geçersizleşir
  uint8_t anahtar[16];
  char ad[FENER_AD_EN_COK + 1];
};
struct SayacDisk {
  uint32_t saat_s;  // toplam çalışma süresi; çağrı yaşı buradan
  uint16_t acilis, sonraki_no;
};
struct DuyuruDisk {
  uint16_t no;
  uint8_t cag;
  char metin[DUYURU_EN_COK + 1];
};
struct CagriDisk {
  uint32_t dogum_s, bitti_s;
  uint16_t no;
  uint8_t tur, kisi, iptal, surum, asama, onayli, cag;
  uint8_t kim[6];
  char ad[AD_EN_COK + 1], notu[NOT_EN_COK + 1], mesaj[MESAJ_EN_COK + 1];
};

struct Yuva {
  uint32_t nesil = 0;
  uint8_t son = 1;  // geçerli kopya; yazım hep ötekine / last good copy, writes go to the other
};

// Sabit boylu alana kopya; artanı sıfırlanır (kayıt karşılaştırması ve CRC için)
template <size_t N>
void kopyala(char (&h)[N], const char* k) {
  size_t l = kod::boy(k, N - 1);
  memcpy(h, k, l);
  memset(h + l, 0, N - l);
}

// ---- Bellekteki durum / RAM state ----
struct CagriKayit {
  bool dolu = false;
  CagriDisk d{};  // onayli: kutu son içeriği aldı / box has the latest content
  Yuva yuva;
  bool kirli = false;  // yazılamadı, yeniden denenecek
  uint8_t deneme = 0;  // son içerik değişikliğinden beri gönderim sayısı
  uint8_t seri_surum = kod::SURUM_BILINMIYOR;  // merkezde USB'ye en son yazılan sürüm
  uint64_t vade = 0, son_tx = 0;
  uint32_t son_durum = 0;  // en yeni DURUM'un (açılış, sıra) değeri ve göndereni
  uint16_t son_durum_kaynak = 0;
};

// Aktarılacak paketin neyle ilgili olduğu: yanıtı duyulursa aktarmaya gerek kalmaz
struct Ilgi {
  uint16_t f = 0, no = 0;  // çağrının kimliği; no = 0: budanmaz
  uint16_t ozet = 0;       // CAGRI: sürüm, DURUM: aşama + mesaj özeti
  uint32_t sira = 0;       // (açılış, sıra)
};

struct Aktarim {
  Ilgi ilgi;
  bool dolu = false, dusuk = false;
  uint8_t sinif = 0, kopya = 0, n = 0;
  uint64_t vade = 0, geldi = 0;
  uint8_t veri[PAKET_EN_COK];
};

struct Pencere {  // yeniden oynatma koruması / replay window
  uint16_t kaynak = 0;
  uint32_t en_yeni = 0;
  uint64_t maske = 0, kullanim = 0;
};

struct OnayBekleyen {
  bool dolu = false;
  kod::Onay o{};
  uint64_t vade = 0;
};

struct DurumBekleyen {  // merkez: ONAY gelene kadar yinelenen DURUM
  bool dolu = false;
  kod::Durum d{};
  uint8_t deneme = 0;
  uint64_t vade = 0, tazelik = 0;
};

struct Iz {  // merkez: kutuya ilettiği son CAGRI (hangi sürüm, ne kadar yeni)
  uint16_t f = 0, no = 0;
  uint8_t surum = 0;
  uint32_t sira = 0;
  uint64_t kullanim = 0;
};

struct Hedef {  // merkez: fener başına geri çekilme / per-fener DURUM backoff
  uint16_t id = 0;
  uint8_t k = 0;
  uint64_t izin = 0, duyuldu = 0, kullanim = 0;
};

struct Sinir {
  bool dolu = false;
  Mac kim{};
  uint8_t n_yeni = 0, n_deg = 0;
  uint64_t yeni[YENI_SINIRI] = {}, deg_bas = 0, kullanim = 0;
};

struct NabizYanit {
  uint16_t hedef = 0;
  uint64_t vade = 0;
};

struct Motor {  // Cekirdek::Ic (özel iç sınıf yardımcılara görünmez, o yüzden ayrı ad)
  explicit Motor(Ortam& ortam) : o(ortam) {}
  Ortam& o;

  AyarDisk ayar{};
  SayacDisk sayac{0, 0, 1};
  DuyuruDisk duyuru{};
  Yuva y_ayar, y_sayac, y_duyuru;
  CagriKayit cagri[CAGRI_EN_COK];

  uint32_t saat_taban = 0;
  uint64_t saat_yazim = 0, kirli_deneme = 0;
  bool basladi = false, radyo_tamam = false;  // açılış sayacı diske yazılamadıysa telsiz susar
  uint16_t sira = 0;

  // gönderim / transmit
  bool gonderiyor = false;
  uint64_t tx_sinir = 0, tx_erken = 0;
  uint32_t kova = KOVA_BAS_MS * 10;
  uint64_t kova_t = 0;
  uint32_t dakika[61] = {};
  uint64_t dakika_no = 0;

  // kendi çağrılarının ortak geri çekilmesi: kaç çağrı olursa olsun kutu susarken tek çağrılık hava
  uint8_t fener_k = 0;
  uint64_t fener_izin = 0, kendi_tx = 0;

  Aktarim aktarim[AKTARIM_EN_COK];
  Pencere pencere[KAYNAK_EN_COK];
  OnayBekleyen onaylar[ONAY_EN_COK];
  uint64_t nabiz_vade = 0;
  uint8_t nabiz_k = 0;  // yanıtsız nabız sayısı / unanswered heartbeats
  bool kutu_duyuldu_mu = false;
  uint64_t kutu_son = 0;
  uint64_t kullanim = 0;  // LRU sayacı

  // merkez
  bool merkez = false;
  uint64_t merkez_bitis = 0;
  DurumBekleyen durumlar[DURUM_EN_COK];
  Iz izler[IZ_EN_COK];
  Hedef hedefler[HEDEF_EN_COK];
  NabizYanit nabiz_yanit[NABIZ_YANIT_EN_COK];
  uint8_t duyuru_kalan = 0;
  uint64_t duyuru_vade = 0, duyuru_tx = 0;

  Sinir sinirlar[SINIR_EN_COK];

  // ---- yardımcılar / helpers ----
  uint64_t simdi() { return o.simdi_ms(); }
  uint32_t saat() { return saat_taban + static_cast<uint32_t>(simdi() / 1000); }
  uint32_t arasi(uint32_t az, uint32_t cok) { return az + o.rastgele() % (cok - az + 1); }
  uint32_t oynat(uint32_t ms) { return ms - ms / 4 + o.rastgele() % (ms / 2 + 1); }  // ±%25
  uint32_t geri_cekilme(uint8_t n) {
    static const uint16_t S[] = {10, 20, 40, 80, 160, 300};
    return oynat(S[n < 5 ? n : 5] * 1000u);
  }
  static bool acil(uint8_t tur) { return tur <= 3 || tur == static_cast<uint8_t>(Tur::DUGME); }
  bool gorunur(const CagriKayit& c) { return c.dolu && !(c.d.asama == 4 && saat() - c.d.bitti_s >= BITTI_GOSTER_S); }
  bool kutu_var() { return merkez || (kutu_duyuldu_mu && simdi() - kutu_son < KUTU_VAR_MS); }
  CagriKayit* cagri_bul(uint16_t no) {
    for (auto& c : cagri)
      if (c.dolu && c.d.no == no) return &c;
    return nullptr;
  }
  static uint8_t mesaj_ozeti(const char* m) { return static_cast<uint8_t>(kod::crc32(m, strlen(m))); }
  void sayilar(int& acik, int& bekleyen);

  // depo.cpp
  bool kayit_yukle(const char* ad, void* veri, size_t n, Yuva& y);
  bool kayit_yaz(const char* ad, const void* veri, size_t n, Yuva& y);
  void yukle();
  bool sayac_yaz();
  void cagri_yaz(CagriKayit& c);
  void duyuru_yaz();
  CagriKayit* yer_bul(uint8_t tur);
  CagriKayit* cagri_ekle(uint8_t tur, uint8_t kisi, const char* ad, const char* notu, const Mac& kim);
  void icerik_degisti(CagriKayit& c);
  bool ayarla(uint16_t id, const char* ad, const uint8_t anahtar[16]);
  void kalici_adim();

  // ag.cpp
  void ag_adim();
  bool ag_al(const uint8_t* p, size_t n, int rssi, float snr);
  void ag_sifirla();
  void kutu_duyuldu();
  void hedef_duyuldu(uint16_t f);
  Hedef& hedef(uint16_t f);
  void merkez_ol();
  void merkez_birak();
  void durum_uygula(CagriKayit& c, uint8_t asama, const char* mesaj, uint8_t surum);
  bool duyuru_al(uint16_t no, const char* metin, bool kutudan);
  void nabiz_gonder();

  // arayuz.cpp
  void selam();
  void hata(const char* neden);
  void seri_cagri(uint16_t f, const kod::Cagri& c, int rssi, int atlama);
  void seri_nabiz(uint16_t f, const kod::Nabiz& v, int rssi, int atlama);
  void seri_onay(uint16_t f, uint16_t no, uint8_t asama);
  kod::Cagri yerel_cagri(const CagriKayit& c);
  kod::Nabiz yerel_nabiz();
  void merkez_durum(uint16_t f, uint16_t no, uint8_t asama, const char* mesaj);
};

struct Cekirdek::Ic : Motor {
  using Motor::Motor;
};

}  // namespace fener
