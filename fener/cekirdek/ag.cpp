// Telsiz: alma, aktarma, öncelik, yineleme ve görev döngüsü. / Radio: receive, relay, priority, retry, duty cycle.
#include <algorithm>

#include "ic.h"

namespace fener {
namespace {

constexpr uint64_t AKTARIM_OMRU_MS = 20000;  // kaynak 10-20 sn'de yineler; eskisi yalnız kalabalık yapar
constexpr uint64_t BEKLEME_MS = 30000;      // bu kadar sıra bekleyen kendi çağrımız aktarmaların önüne geçer
enum class Is : uint8_t { YOK, CAGRI, ONAY, DURUM, YANIT, AKTAR, NABIZ, DUYURU };

struct Aday {
  Is is = Is::YOK;
  int i = 0, sinif = 9;
  uint64_t vade = 0;
  uint32_t sure = 0;
};

// Yeniden oynatma penceresi: en yeni (açılış,sıra) + 64 bit
bool pencere_kabul(Motor& c, const kod::Baslik& b) {
  uint32_t s = static_cast<uint32_t>(b.acilis) << 16 | b.sira;
  Pencere* p = nullptr;
  Pencere* eski = &c.pencere[0];
  for (auto& x : c.pencere) {
    if (x.kaynak == b.kaynak) p = &x;
    if (x.kullanim < eski->kullanim) eski = &x;
  }
  if (!p) {
    *eski = {b.kaynak, s, 1, ++c.kullanim};
    return true;
  }
  p->kullanim = ++c.kullanim;
  if (s > p->en_yeni) {
    uint32_t kay = s - p->en_yeni;
    p->maske = (kay < 64 ? p->maske << kay : 0) | 1;
    p->en_yeni = s;
    return true;
  }
  uint32_t geri = p->en_yeni - s;
  if (geri >= 64 || (p->maske >> geri & 1)) return false;
  p->maske |= 1ull << geri;
  return true;
}

void butce_ilerle(Motor& c) {
  uint64_t t = c.simdi();
  c.kova = static_cast<uint32_t>(std::min<uint64_t>(SAATLIK_MS * 10ull, c.kova + (t - c.kova_t)));
  c.kova_t = t;
  uint64_t dk = t / 60000;
  for (int i = 0; c.dakika_no < dk && i < 61; i++) c.dakika[++c.dakika_no % 61] = 0;
  c.dakika_no = dk;
}

// Jeton kovası + kayan bir saat: ikisi birlikte her saatlik pencerede %10'u aşmaz.
bool butce_var(const Motor& c, uint32_t sure, bool dusuk) {
  uint32_t toplam = 0;
  for (uint32_t d : c.dakika) toplam += d;
  if (dusuk) return c.kova >= (sure + AYRILAN_MS) * 10 && toplam + sure <= SAATLIK_MS * 6 / 10;
  return c.kova >= sure * 10 && toplam + sure <= SAATLIK_MS;
}

void onay_kuyrukla(Motor& c, uint16_t no, uint8_t asama, const char* mesaj) {
  OnayBekleyen* b = &c.onaylar[0];
  for (auto& x : c.onaylar) {
    if (x.dolu && x.o.no == no) {
      b = &x;
      break;
    }
    if (!x.dolu) b = &x;
  }
  *b = {true, {no, asama, Motor::mesaj_ozeti(mesaj)}, c.simdi() + c.arasi(300, 2500)};
}

uint16_t durum_ozeti(uint8_t asama, uint8_t mesaj) { return static_cast<uint16_t>(asama << 8 | mesaj); }

// Yanıtı duyulan paketi aktarma kuyruğundan düşür: kanal en kıt kaynak
void aktarim_dus(Motor& c, Tip tip, uint16_t f, uint16_t no, uint16_t ozet) {
  for (auto& x : c.aktarim)
    if (x.dolu && no && x.veri[8] == static_cast<uint8_t>(tip) && x.ilgi.f == f && x.ilgi.no == no && x.ilgi.ozet == ozet)
      x.dolu = false;
}

void aktarim_ekle(Motor& c, const uint8_t* p, size_t n, float snr, uint8_t sinif, bool dusuk, const Ilgi& ilgi) {
  // Aynı çağrının daha yenisi kuyruktaki eskisinin yerine (ve sırasına) geçer; sık yineleme aktarmayı ötelemesin
  uint64_t eski_vade = UINT64_MAX;
  for (auto& x : c.aktarim)
    if (x.dolu && ilgi.no && x.veri[8] == p[8] && x.ilgi.f == ilgi.f && x.ilgi.no == ilgi.no && x.ilgi.sira < ilgi.sira)
      x.dolu = false, eski_vade = std::min(eski_vade, x.vade);
  Aktarim* a = nullptr;
  Aktarim* kotu = &c.aktarim[0];
  for (auto& x : c.aktarim) {
    if (!x.dolu) {
      a = &x;
      break;
    }
    if (x.sinif > kotu->sinif || (x.sinif == kotu->sinif && x.geldi < kotu->geldi)) kotu = &x;
  }
  if (!a) {
    if (sinif > kotu->sinif) return;
    a = kotu;
  }
  // Zayıf alan (uzaktaki) daha erken aktarır
  float q = snr > -15.f ? (snr < 10.f ? snr + 15.f : 25.f) : 0.f;
  a->dolu = true, a->dusuk = dusuk, a->sinif = sinif, a->kopya = 0, a->n = static_cast<uint8_t>(n);
  a->ilgi = ilgi;
  a->geldi = c.simdi();
  a->vade = std::min<uint64_t>(eski_vade, a->geldi + 300 + static_cast<uint32_t>(q * 60) + c.arasi(0, 1200));
  memcpy(a->veri, p, n);
  a->veri[1] = static_cast<uint8_t>(std::min<int>(p[1], kod::TTL_BAS) - 1);
}

// Gönderilecek paketi kurar; her özgün gönderim yeni sıra numarası alır.
size_t kur(Motor& c, Tip tip, const uint8_t* yuk, size_t l, uint8_t paket[PAKET_EN_COK]) {
  if (++c.sira == 0) {
    c.sayac.acilis++;
    if (c.sayac.acilis == 0xFFFF || !c.sayac_yaz()) {  // diske yazılmadan kullanılmaz
      c.radyo_tamam = false;
      return 0;
    }
  }
  return kod::paketle(c.ayar.anahtar, {kod::TTL_BAS, c.ayar.id, c.sayac.acilis, c.sira, tip}, yuk, l, paket);
}

}  // namespace

void Motor::ag_sifirla() {
  for (auto& x : aktarim) x.dolu = false;
  for (auto& x : pencere) x = Pencere{};
  for (auto& x : onaylar) x.dolu = false;
  for (auto& x : durumlar) x.dolu = false;
  for (auto& x : izler) x = Iz{};
  for (auto& x : hedefler) x = Hedef{};
  for (auto& x : nabiz_yanit) x.hedef = 0;
  duyuru_kalan = 0;
  kutu_duyuldu_mu = false;
  fener_k = 0, fener_izin = 0;
}

void Motor::kutu_duyuldu() {
  uint64_t t = simdi();
  bool sessizdi = !kutu_duyuldu_mu || t - kutu_son >= SESSIZ_MS;
  kutu_duyuldu_mu = true, kutu_son = t;
  fener_k = 0;
  fener_izin = std::min<uint64_t>(fener_izin, t + arasi(2000, 8000));
  if (nabiz_k) nabiz_k = 0, nabiz_vade = t + arasi(720000, 1080000);
  if (!sessizdi) return;
  for (auto& c : cagri)
    if (c.dolu && !c.d.onayli && c.vade > t + 20000) c.vade = t + arasi(1000, 20000), c.deneme = 1;
}

Hedef& Motor::hedef(uint16_t f) {
  Hedef* eski = &hedefler[0];
  for (auto& h : hedefler) {
    if (h.id == f) {
      h.kullanim = ++kullanim;
      return h;
    }
    if (h.kullanim < eski->kullanim) eski = &h;
  }
  *eski = Hedef{};
  eski->id = f, eski->kullanim = ++kullanim;
  return *eski;
}

void Motor::hedef_duyuldu(uint16_t f) {
  uint64_t t = simdi();
  Hedef& h = hedef(f);
  bool sessizdi = t - h.duyuldu >= SESSIZ_MS;
  h.duyuldu = t, h.k = 0;
  h.izin = std::min<uint64_t>(h.izin, t + arasi(1000, 4000));
  if (!sessizdi) return;
  for (auto& d : durumlar)
    if (d.dolu && d.d.hedef == f && d.vade > t + 15000) d.vade = t + arasi(1000, 15000);
}

void Motor::merkez_ol() {
  merkez = true;
  for (auto& c : cagri)
    if (!c.d.onayli) c.vade = simdi(), c.deneme = 0;
  for (auto& a : aktarim)  // merkez bunları aktarmaz
    if (a.dolu && a.veri[8] != static_cast<uint8_t>(Tip::DURUM) && a.veri[8] != static_cast<uint8_t>(Tip::DUYURU))
      a.dolu = false;
  nabiz_vade = simdi();
}

void Motor::merkez_birak() {
  merkez = false;
  kutu_duyuldu_mu = true, kutu_son = merkez_bitis - MERKEZ_MS;
  for (auto& c : cagri)
    if (!c.d.onayli) c.vade = simdi() + arasi(1000, 5000), c.deneme = 0;
  for (auto& y : nabiz_yanit) y.hedef = 0;
  nabiz_k = 0, nabiz_vade = simdi() + arasi(20000, 60000);
}

void Motor::durum_uygula(CagriKayit& c, uint8_t asama, const char* mesaj, uint8_t surum) {
  bool degisti = false;
  if (asama > c.d.asama || (asama == c.d.asama && strcmp(mesaj, c.d.mesaj) != 0)) {
    if (asama == 4 && c.d.asama != 4) c.d.bitti_s = saat();
    c.d.asama = asama;  // yalnız ileri
    kopyala(c.d.mesaj, mesaj);
    degisti = true;
  }
  if (!c.d.onayli && surum == c.d.surum) {  // eski sürüme yanıt, düzeltmeyi onaylamaz
    c.d.onayli = 1;
    degisti = true;
  }
  if (degisti) cagri_yaz(c);
}

bool Motor::duyuru_al(uint16_t no, const char* metin, bool kutudan) {
  bool yeni = !duyuru.no || static_cast<int16_t>(no - duyuru.no) > 0 ||
              (kutudan && (no != duyuru.no || strcmp(metin, duyuru.metin) != 0));
  if (!no || !yeni) return false;
  duyuru = DuyuruDisk{};
  duyuru.no = no;
  kopyala(duyuru.metin, metin);
  duyuru_yaz();
  if (kutudan) duyuru_kalan = 3, duyuru_vade = simdi() + arasi(500, 2000);
  return true;
}

bool Motor::ag_al(const uint8_t* p, size_t n, int rssi, float snr) {
  if (!basladi || !ayar.eslesti || !p || n <= kod::BASLIK + kod::ETIKET || n > PAKET_EN_COK || p[0] != kod::SIHIR)
    return false;
  uint16_t kaynak = static_cast<uint16_t>(p[2] | p[3] << 8);
  if (kaynak == 0 || kaynak == ayar.id) return false;

  // Aktarmayı bekleyen paketin kopyası: iki kopya duyulduysa komşular halletmiş
  for (auto& a : aktarim)
    if (a.dolu && a.n == n && a.veri[0] == p[0] && memcmp(a.veri + 2, p + 2, n - 2) == 0) {
      if (++a.kopya >= 2) a.dolu = false;
      return false;
    }

  kod::Baslik b{};
  uint8_t yuk[kod::YUK_EN_COK];
  int l = kod::paket_coz(ayar.anahtar, p, n, b, yuk);
  if (l < 0 || !pencere_kabul(*this, b)) return false;  // önce doğrula: sahte paket pencereyi kirletmesin
  int atlama = kod::TTL_BAS - std::min<int>(b.ttl, kod::TTL_BAS);
  size_t boy = static_cast<size_t>(l);
  if (merkez) hedef_duyuldu(b.kaynak);

  uint8_t sinif = 1;
  bool dusuk = false, aktar = true;
  Ilgi ilgi;
  ilgi.sira = static_cast<uint32_t>(b.acilis) << 16 | b.sira;
  switch (b.tip) {
    case Tip::CAGRI: {
      kod::Cagri c;
      if (!kod::coz(yuk, boy, c)) return false;
      sinif = acil(c.tur) ? 1 : 3;
      dusuk = !acil(c.tur);
      ilgi.f = b.kaynak, ilgi.no = c.no, ilgi.ozet = c.surum;
      if (!merkez) break;
      aktar = false;
      uint32_t s = ilgi.sira;
      Iz* iz = &izler[0];
      bool var = false;
      for (auto& x : izler) {
        if (x.f == b.kaynak && x.no == c.no) {
          iz = &x, var = true;
          break;
        }
        if (x.kullanim < iz->kullanim) iz = &x;
      }
      // Geç gelen eski kopya, iptali/düzeltmeyi kutuda geri almasın
      if (var && s <= iz->sira) break;
      *iz = {b.kaynak, c.no, c.surum, s, ++kullanim};
      seri_cagri(b.kaynak, c, rssi, atlama);
      break;
    }
    case Tip::DURUM: {
      kod::Durum d;
      if (!kod::coz(yuk, boy, d)) return false;
      kutu_duyuldu();
      if (!d.no) sinif = 4, dusuk = true;
      ilgi.f = d.hedef, ilgi.no = d.no, ilgi.ozet = durum_ozeti(d.asama, mesaj_ozeti(d.mesaj));
      aktarim_dus(*this, Tip::CAGRI, d.hedef, d.no, d.surum);  // kutu bu sürümü almış
      if (d.hedef != ayar.id) break;
      aktar = false;
      if (!d.no) break;
      CagriKayit* c = cagri_bul(d.no);
      bool onayla;
      if (c) {
        uint32_t s = ilgi.sira;
        if (b.kaynak == c->son_durum_kaynak && s < c->son_durum) break;  // geç kalmış eski DURUM
        c->son_durum = s, c->son_durum_kaynak = b.kaynak;
        durum_uygula(*c, d.asama, d.mesaj, d.surum);
        onayla = !c->kirli;
      } else {  // yer açmak için silinmiş eski çağrı: merkez yinelemeyi bıraksın
        onayla = static_cast<int16_t>(d.no - sayac.sonraki_no) < 0;
      }
      if (onayla) onay_kuyrukla(*this, d.no, d.asama, d.mesaj);
      break;
    }
    case Tip::DUYURU: {
      kod::Duyuru d;
      if (!kod::coz(yuk, boy, d)) return false;
      kutu_duyuldu();
      sinif = 4, dusuk = true;
      if (!merkez) duyuru_al(d.no, d.metin, false);
      break;
    }
    case Tip::ONAY: {
      kod::Onay v;
      if (!kod::coz(yuk, boy, v)) return false;
      ilgi.f = b.kaynak, ilgi.no = v.no, ilgi.ozet = durum_ozeti(v.asama, v.ozet);
      aktarim_dus(*this, Tip::DURUM, b.kaynak, v.no, ilgi.ozet);  // fener bunu almış
      if (!merkez) break;
      aktar = false;
      seri_onay(b.kaynak, v.no, v.asama);
      for (auto& d : durumlar)
        if (d.dolu && d.d.hedef == b.kaynak && d.d.no == v.no && d.d.asama == v.asama && mesaj_ozeti(d.d.mesaj) == v.ozet)
          d.dolu = false;
      break;
    }
    case Tip::NABIZ: {
      kod::Nabiz v;
      if (!kod::coz(yuk, boy, v)) return false;
      sinif = 4, dusuk = true;
      if (!merkez) break;
      aktar = false;
      seri_nabiz(b.kaynak, v, rssi, atlama);
      NabizYanit* y = &nabiz_yanit[0];
      for (auto& x : nabiz_yanit) {
        if (x.hedef == b.kaynak) {
          y = &x;
          break;
        }
        if (!x.hedef) y = &x;
      }
      *y = {b.kaynak, simdi() + arasi(1000, 4000)};
      bool eski = duyuru.no && (!v.duyuru_no || static_cast<int16_t>(duyuru.no - v.duyuru_no) > 0);
      if (eski && !duyuru_kalan && (!duyuru_tx || simdi() - duyuru_tx >= 60000))
        duyuru_kalan = 1, duyuru_vade = simdi() + arasi(4000, 9000);
      break;
    }
    default:
      return false;
  }
  if (aktar && b.ttl > 0) aktarim_ekle(*this, p, n, snr, sinif, dusuk, ilgi);
  return true;
}

void Motor::ag_adim() {
  uint64_t t = simdi();
  butce_ilerle(*this);
  if (gonderiyor && t >= tx_sinir) gonderiyor = false;  // sürücü "bitti" demediyse takılı kalma
  if (!ayar.eslesti || !radyo_tamam || gonderiyor || t < tx_erken) return;

  Aday en;
  auto bak = [&](Is is, int i, int sinif, uint64_t vade, size_t yuk, bool dusuk) {
    if (vade > t || sinif > en.sinif || (sinif == en.sinif && vade >= en.vade)) return;
    size_t bayt = is == Is::AKTAR ? yuk : kod::BASLIK + yuk + kod::ETIKET;
    uint32_t sure = yayin_suresi_ms(bayt);
    if (butce_var(*this, sure, dusuk)) en = {is, i, sinif, vade, sure};
  };
  for (int i = 0; i < CAGRI_EN_COK && !merkez; i++) {
    CagriKayit& c = cagri[i];
    if (!c.dolu || c.d.onayli) continue;
    // İlk gönderim hemen (aralarında 3 sn); yinelemeler fenerin ortak sırasından
    if (c.deneme == 0 ? (kendi_tx && t - kendi_tx < 3000) : t < fener_izin) continue;
    bool a = acil(c.d.tur);
    bak(Is::CAGRI, i, a ? 0 : t >= c.vade + BEKLEME_MS ? 1 : 2, c.vade, 11 + strlen(c.d.ad) + strlen(c.d.notu), !a);
  }
  for (int i = 0; i < ONAY_EN_COK; i++)
    if (onaylar[i].dolu) bak(Is::ONAY, i, 0, onaylar[i].vade, 4, false);
  for (int i = 0; i < AKTARIM_EN_COK; i++) {
    Aktarim& a = aktarim[i];
    if (a.dolu && t - a.geldi > AKTARIM_OMRU_MS) a.dolu = false;  // kaynak zaten yineler
    if (a.dolu) bak(Is::AKTAR, i, a.sinif, a.vade, a.n, a.dusuk);
  }
  if (merkez) {
    for (int i = 0; i < DURUM_EN_COK; i++) {
      DurumBekleyen& d = durumlar[i];
      if (!d.dolu || d.vade > t || (d.deneme && t < hedef(d.d.hedef).izin)) continue;
      bak(Is::DURUM, i, 0, d.vade, 7 + strlen(d.d.mesaj), false);
    }
    for (int i = 0; i < NABIZ_YANIT_EN_COK; i++)
      if (nabiz_yanit[i].hedef) bak(Is::YANIT, i, 4, nabiz_yanit[i].vade, 7, true);
    if (duyuru_kalan) bak(Is::DUYURU, 0, 4, duyuru_vade, 3 + strlen(duyuru.metin), true);
  } else {
    bak(Is::NABIZ, 0, 4, nabiz_vade, 11, true);
  }
  if (en.is == Is::YOK) return;
  if (!o.kanal_bos()) {
    tx_erken = t + arasi(100, 500);
    return;
  }

  uint8_t yuk[kod::YUK_EN_COK], paket[PAKET_EN_COK];
  size_t n = 0;
  switch (en.is) {
    case Is::CAGRI: {
      kod::Cagri v = yerel_cagri(cagri[en.i]);
      n = kur(*this, Tip::CAGRI, yuk, kod::yaz(v, yuk), paket);
      break;
    }
    case Is::ONAY:
      n = kur(*this, Tip::ONAY, yuk, kod::yaz(onaylar[en.i].o, yuk), paket);
      break;
    case Is::DURUM:
      n = kur(*this, Tip::DURUM, yuk, kod::yaz(durumlar[en.i].d, yuk), paket);
      break;
    case Is::YANIT: {
      kod::Durum d{};
      d.hedef = nabiz_yanit[en.i].hedef, d.surum = kod::SURUM_BILINMIYOR;
      n = kur(*this, Tip::DURUM, yuk, kod::yaz(d, yuk), paket);
      break;
    }
    case Is::AKTAR:
      n = aktarim[en.i].n;
      memcpy(paket, aktarim[en.i].veri, n);
      break;
    case Is::NABIZ:
      n = kur(*this, Tip::NABIZ, yuk, kod::yaz(yerel_nabiz(), yuk), paket);
      break;
    case Is::DUYURU: {
      kod::Duyuru d{};
      d.no = duyuru.no;
      kopyala(d.metin, duyuru.metin);
      n = kur(*this, Tip::DUYURU, yuk, kod::yaz(d, yuk), paket);
      break;
    }
    case Is::YOK:
      break;
  }
  if (n == 0) return;
  gonderiyor = true;  // gonder() içinden gonderim_bitti() gelebilir
  tx_sinir = t + en.sure + 2000;
  if (!o.gonder(paket, n)) {
    gonderiyor = false;
    tx_erken = t + arasi(200, 600);
    return;
  }
  kova -= en.sure * 10;
  dakika[dakika_no % 61] += en.sure;
  uint64_t son = t + en.sure;
  tx_erken = son + arasi(200, 800);  // yarım çift yönlü: yanıt için dinle

  switch (en.is) {
    case Is::CAGRI: {
      CagriKayit& c = cagri[en.i];
      if (c.deneme == 0) fener_k = 0;
      if (c.deneme < 200) c.deneme++;
      c.son_tx = kendi_tx = t;
      c.vade = son + geri_cekilme(static_cast<uint8_t>(c.deneme - 1));
      fener_izin = son + geri_cekilme(fener_k);
      if (fener_k < 5) fener_k++;
      break;
    }
    case Is::ONAY:
      onaylar[en.i].dolu = false;
      break;
    case Is::DURUM: {
      DurumBekleyen& d = durumlar[en.i];
      Hedef& h = hedef(d.d.hedef);
      if (d.deneme < 200) d.deneme++;
      d.vade = son + geri_cekilme(static_cast<uint8_t>(d.deneme - 1));
      h.izin = son + geri_cekilme(h.k);
      if (h.k < 5) h.k++;
      tx_erken = son + arasi(1500, 3000);  // ONAY dönebilsin
      break;
    }
    case Is::YANIT:
      nabiz_yanit[en.i].hedef = 0;
      break;
    case Is::AKTAR:
      aktarim[en.i].dolu = false;
      break;
    case Is::NABIZ:
      // Yanıtsız nabız 1, 2, 4, 8 dk sonra yinelenir: tek kayıp paket telefona 15 dk "kutu yok" dedirtmesin
      // Unanswered heartbeats repeat sooner, so one lost packet does not show "no box" for 15 minutes
      nabiz_vade = son + (nabiz_k < 4 ? oynat(60000u << nabiz_k) : arasi(720000, 1080000));  // sonra 15 dk ±%20
      if (nabiz_k < 4) nabiz_k++;
      break;
    case Is::DUYURU:
      duyuru_tx = t;
      duyuru_kalan--;
      duyuru_vade = son + arasi(30000, 60000);
      break;
    case Is::YOK:
      break;
  }
}

void Cekirdek::paket_geldi(const uint8_t* p, size_t n, int rssi, float snr) { ic->ag_al(p, n, rssi, snr); }
void Cekirdek::gonderim_bitti() { ic->gonderiyor = false; }

}  // namespace fener
