// Telefonun HTTP istekleri, kutunun USB satırları, düğme. / Phone HTTP, box serial lines, button.
#include <algorithm>
#include <cmath>

#include "cJSON.h"
#include "ic.h"
#include "mbedtls/sha256.h"
#include "mbedtls/version.h"

namespace fener {
namespace {

constexpr int DERINLIK_EN_COK = 4;

// cJSON özyinelemeli: "[[[[..." küçük görev yığınını taşırmasın diye derinliği önceden say.
bool sig_mi(const std::string& s) {
  int derin = 0;
  bool metin = false;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (metin) {
      if (c == '\\') i++;
      else if (c == '"') metin = false;
    } else if (c == '"') {
      metin = true;
    } else if (c == '{' || c == '[') {
      if (++derin > DERINLIK_EN_COK) return false;
    } else if (c == '}' || c == ']') {
      derin--;
    }
  }
  return true;
}

struct Json {
  cJSON* j;
  explicit Json(cJSON* x) : j(x) {}
  explicit Json(const std::string& s) : j(sig_mi(s) ? cJSON_ParseWithLength(s.data(), s.size()) : nullptr) {
    if (j && !cJSON_IsObject(j)) cJSON_Delete(j), j = nullptr;
  }
  Json(const Json&) = delete;
  ~Json() { cJSON_Delete(j); }
  std::string yaz() const {
    char* s = cJSON_PrintUnformatted(j);
    std::string r = s ? s : "{}";
    cJSON_free(s);
    return r;
  }
  void sayi(const char* ad, double v) { cJSON_AddNumberToObject(j, ad, v); }
  void metin(const char* ad, const char* v) { cJSON_AddStringToObject(j, ad, v); }
  void mantik(const char* ad, bool v) { cJSON_AddBoolToObject(j, ad, v); }

  bool tam(const char* ad, long az, long cok, long& v) const {
    const cJSON* x = cJSON_GetObjectItemCaseSensitive(j, ad);
    if (!cJSON_IsNumber(x)) return false;
    double d = x->valuedouble;
    if (!(d >= static_cast<double>(az) && d <= static_cast<double>(cok)) || d != std::floor(d)) return false;
    v = static_cast<long>(d);
    return true;
  }
  // 1: var (süzülüp c'ye yazıldı), 0: yok, -1: metin değil
  int suz(const char* ad, char* c, size_t en_cok) const {
    const cJSON* x = cJSON_GetObjectItemCaseSensitive(j, ad);
    if (!x) return 0;
    if (!cJSON_IsString(x)) return -1;
    kod::temizle(x->valuestring, strlen(x->valuestring), c, en_cok);
    return 1;
  }
};

Yanit yanit(int kod, const Json& j) { return {kod, j.yaz()}; }
Yanit yanit_hata(int kod, const char* neden) {
  Json j(cJSON_CreateObject());
  j.metin("hata", neden);
  return yanit(kod, j);
}
Yanit yanit_no(int kod, uint16_t no) {
  Json j(cJSON_CreateObject());
  j.sayi("no", no);
  return yanit(kod, j);
}

int onaltilik(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

Sinir& sinir(Motor& c, const Mac& kim) {
  Sinir* eski = &c.sinirlar[0];
  for (auto& s : c.sinirlar) {
    if (s.dolu && memcmp(s.kim.b, kim.b, 6) == 0) {
      s.kullanim = ++c.kullanim;
      return s;
    }
    if (s.kullanim < eski->kullanim) eski = &s;
  }
  *eski = Sinir{};
  eski->dolu = true, eski->kim = kim, eski->kullanim = ++c.kullanim;
  return *eski;
}

Yanit durum_json(Motor& c, const Mac& kim) {
  Json j(cJSON_CreateObject());
  j.metin("fener", c.ayar.eslesti ? c.ayar.ad : "Fener");
  j.mantik("eslesti", c.ayar.eslesti);
  j.mantik("kutu", c.kutu_var());
  j.metin("duyuru", c.duyuru.metin);
  cJSON* dizi = cJSON_AddArrayToObject(j.j, "cagrilar");
  const CagriKayit* s[CAGRI_EN_COK];
  int n = 0;
  for (auto& x : c.cagri)
    if (c.gorunur(x) && memcmp(x.d.kim, kim.b, 6) == 0) s[n++] = &x;
  std::sort(s, s + n, [](const CagriKayit* a, const CagriKayit* b) { return static_cast<int16_t>(a->d.no - b->d.no) > 0; });
  for (int i = 0; i < n; i++) {
    const CagriDisk& d = s[i]->d;
    Json o(cJSON_CreateObject());
    o.sayi("no", d.no), o.sayi("tur", d.tur), o.sayi("kisi", d.kisi);
    o.metin("ad", d.ad), o.metin("not", d.notu);
    o.sayi("asama", d.asama), o.metin("mesaj", d.mesaj);
    o.mantik("iptal", d.iptal);
    o.sayi("yas", c.saat() - d.dogum_s);
    o.mantik("bekliyor", !d.onayli);  // son hâli kutuya henüz ulaşmadı
    cJSON_AddItemToArray(dizi, o.j);
    o.j = nullptr;
  }
  return yanit(200, j);
}

Yanit yeni_cagri(Motor& c, const std::string& govde, const Mac& kim) {
  Json g(govde);
  long tur, kisi;
  if (!g.j || !g.tam("tur", 1, 6, tur) || !g.tam("kisi", 1, 99, kisi)) return yanit_hata(400, "Eksik ya da hatalı istek.");
  char ad[AD_EN_COK + 1] = "", notu[NOT_EN_COK + 1] = "";
  int ad_var = g.suz("ad", ad, AD_EN_COK), not_var = g.suz("not", notu, NOT_EN_COK);
  if (ad_var < 0 || not_var < 0) return yanit_hata(400, "Eksik ya da hatalı istek.");
  uint64_t t = c.simdi();
  Sinir& s = sinir(c, kim);

  for (auto& x : c.cagri) {
    CagriDisk& d = x.d;
    if (!c.gorunur(x) || d.tur != tur || d.iptal || d.asama == 4 || memcmp(d.kim, kim.b, 6) != 0) continue;
    const char* yeni_ad = ad_var ? ad : d.ad;
    const char* yeni_not = not_var ? notu : d.notu;
    if (d.kisi != kisi || strcmp(yeni_ad, d.ad) != 0 || strcmp(yeni_not, d.notu) != 0) {
      if (t - s.deg_bas >= SINIR_PENCERE_MS) s.deg_bas = t, s.n_deg = 0;
      if (s.n_deg >= DEGISIKLIK_SINIRI) return yanit_hata(429, "Çok sık değiştirdin. Biraz bekle; çağrın kayıtlı.");
      s.n_deg++;
      d.kisi = static_cast<uint8_t>(kisi);
      if (ad_var) kopyala(d.ad, ad);
      if (not_var) kopyala(d.notu, notu);
      c.icerik_degisti(x);
    } else if (!d.onayli) {  // aynı düğmeye yine basıldı: beklemeden yeniden dene
      x.vade = std::min<uint64_t>(x.vade, std::max<uint64_t>(t, x.son_tx + 10000));
    }
    return yanit_no(200, d.no);
  }

  int son = 0;
  for (int i = 0; i < s.n_yeni; i++)
    if (t - s.yeni[i] < SINIR_PENCERE_MS) s.yeni[son++] = s.yeni[i];
  s.n_yeni = static_cast<uint8_t>(son);
  if (son >= YENI_SINIRI) return yanit_hata(429, "Kısa sürede çok çağrı açtın. 10 dakika sonra yeniden dene.");
  CagriKayit* x = c.cagri_ekle(static_cast<uint8_t>(tur), static_cast<uint8_t>(kisi), ad, notu, kim);
  if (!x) return yanit_hata(507, "Fener dolu, çağrın kaydedilemedi. Başka bir fenere ya da görevliye git.");
  s.yeni[s.n_yeni++] = t;
  return yanit_no(201, x->d.no);
}

Yanit iptal(Motor& c, const std::string& govde, const Mac& kim) {
  Json g(govde);
  long no;
  if (!g.j || !g.tam("no", 1, 65535, no)) return yanit_hata(400, "Eksik ya da hatalı istek.");
  CagriKayit* x = c.cagri_bul(static_cast<uint16_t>(no));
  if (!x || !c.gorunur(*x) || memcmp(x->d.kim, kim.b, 6) != 0) return yanit_hata(404, "Böyle bir çağrın yok.");
  if (!x->d.iptal && x->d.asama != 4) {
    x->d.iptal = 1;
    c.icerik_degisti(*x);
  }
  return yanit_no(200, x->d.no);
}

}  // namespace

Yanit Cekirdek::http(const std::string& yontem, const std::string& yol, const std::string& govde, const Mac& kim) {
  std::string y = yol.substr(0, yol.find('?'));
  if (y == "/api/durum") return yontem == "GET" ? durum_json(*ic, kim) : yanit_hata(405, "Yöntem uygun değil.");
  if (y == "/api/cagri" || y == "/api/iptal") {
    if (yontem != "POST") return yanit_hata(405, "Yöntem uygun değil.");
    if (govde.size() > GOVDE_EN_COK) return yanit_hata(413, "Yazın çok uzun.");
    return y == "/api/cagri" ? yeni_cagri(*ic, govde, kim) : iptal(*ic, govde, kim);
  }
  return yanit_hata(404, "Bulunamadı.");
}

void Cekirdek::dugme() {
  Motor& c = *ic;
  if (!c.basladi) return;
  for (auto& x : c.cagri) {
    if (!c.gorunur(x) || x.d.tur != static_cast<uint8_t>(Tur::DUGME) || x.d.iptal || x.d.asama == 4) continue;
    if (!x.d.onayli) x.vade = std::min<uint64_t>(x.vade, std::max<uint64_t>(c.simdi(), x.son_tx + 10000));
    return;
  }
  c.cagri_ekle(static_cast<uint8_t>(Tur::DUGME), 1, "", "", Mac{});
}

void Motor::sayilar(int& acik, int& bekleyen) {
  acik = bekleyen = 0;
  for (auto& x : cagri) {
    if (!gorunur(x)) continue;
    acik += !x.d.iptal && x.d.asama != 4;
    bekleyen += !x.d.onayli;
  }
}

Ozet Cekirdek::ozet() const {
  Ozet z{};
  z.ad = ic->ayar.eslesti ? ic->ayar.ad : "Fener";
  z.eslesti = ic->ayar.eslesti, z.merkez = ic->merkez, z.kutu_var = ic->kutu_var();
  ic->sayilar(z.acik, z.bekleyen);
  z.pil_mv = ic->o.pil_mv(), z.telefon = ic->o.telefon_sayisi();
  return z;
}

// ---- USB seri ----

void Motor::selam() {
  char parmak[9] = "";
  if (ayar.eslesti) {
    uint8_t h[32] = {};
#if MBEDTLS_VERSION_MAJOR >= 3
    mbedtls_sha256(ayar.anahtar, 16, h, 0);
#else
    mbedtls_sha256_ret(ayar.anahtar, 16, h, 0);
#endif
    for (int i = 0; i < 8; i++) parmak[i] = "0123456789abcdef"[(h[i / 2] >> (i % 2 ? 0 : 4)) & 15];
  }
  Json j(cJSON_CreateObject());
  j.metin("k", "selam");
  j.sayi("id", ayar.id), j.metin("ad", ayar.ad), j.sayi("surum", SURUM);
  j.mantik("eslesti", ayar.eslesti), j.metin("parmak", parmak);
  o.seri_yaz(j.yaz());
}

void Motor::hata(const char* neden) {
  Json j(cJSON_CreateObject());
  j.metin("k", "hata"), j.metin("neden", neden);
  o.seri_yaz(j.yaz());
}

kod::Cagri Motor::yerel_cagri(const CagriKayit& x) {
  kod::Cagri v{};
  v.no = x.d.no, v.tur = x.d.tur, v.kisi = x.d.kisi, v.iptal = x.d.iptal, v.surum = x.d.surum;
  v.yas = saat() - x.d.dogum_s;
  memcpy(v.ad, x.d.ad, sizeof v.ad);
  memcpy(v.notu, x.d.notu, sizeof v.notu);
  return v;
}

kod::Nabiz Motor::yerel_nabiz() {
  int acik, bekleyen;
  sayilar(acik, bekleyen);
  kod::Nabiz v{};
  v.pil_mv = static_cast<uint16_t>(std::max(0, std::min(o.pil_mv(), 65535)));
  v.calisma_dk = static_cast<uint32_t>(simdi() / 60000);
  v.bekleyen = static_cast<uint8_t>(std::min(bekleyen, 255));
  v.telefon = static_cast<uint8_t>(std::max(0, std::min(o.telefon_sayisi(), 255)));
  v.duyuru_no = duyuru.no;
  v.surum = SURUM;
  return v;
}

void Motor::seri_cagri(uint16_t f, const kod::Cagri& c, int rssi, int atlama) {
  Json j(cJSON_CreateObject());
  j.metin("k", "cagri");
  j.sayi("f", f), j.sayi("no", c.no), j.sayi("tur", c.tur), j.sayi("kisi", c.kisi);
  j.mantik("iptal", c.iptal), j.sayi("yas", c.yas), j.metin("ad", c.ad), j.metin("not", c.notu);
  j.sayi("rssi", rssi), j.sayi("atlama", atlama);
  o.seri_yaz(j.yaz());
}

void Motor::seri_nabiz(uint16_t f, const kod::Nabiz& v, int rssi, int atlama) {
  Json j(cJSON_CreateObject());
  j.metin("k", "nabiz");
  j.sayi("f", f), j.sayi("pil", v.pil_mv), j.sayi("dk", v.calisma_dk), j.sayi("bekleyen", v.bekleyen);
  j.sayi("telefon", v.telefon), j.sayi("duyuru", v.duyuru_no), j.sayi("rssi", rssi), j.sayi("atlama", atlama);
  j.sayi("surum", v.surum);
  o.seri_yaz(j.yaz());
}

void Motor::seri_onay(uint16_t f, uint16_t no, uint8_t asama) {
  Json j(cJSON_CreateObject());
  j.metin("k", "onay");
  j.sayi("f", f), j.sayi("no", no), j.sayi("asama", asama);
  o.seri_yaz(j.yaz());
}

// Kutudan gelen aşama: kendi çağrımızsa uygula, değilse ONAY gelene kadar telsizden yinele.
void Motor::merkez_durum(uint16_t f, uint16_t no, uint8_t asama, const char* mesaj) {
  if (f == ayar.id) {
    CagriKayit* c = cagri_bul(no);
    if (!c) return;
    durum_uygula(*c, asama, mesaj, c->seri_surum);
    if (!c->kirli) seri_onay(f, no, asama);
    return;
  }
  if (f == 0) return;
  DurumBekleyen* b = nullptr;
  DurumBekleyen* eski = &durumlar[0];
  for (auto& x : durumlar) {
    if (x.dolu && x.d.hedef == f && x.d.no == no) {
      b = &x;
      break;
    }
    if (!x.dolu ? eski->dolu : (eski->dolu && x.tazelik < eski->tazelik)) eski = &x;
  }
  kod::Durum d{};
  d.hedef = f, d.no = no, d.asama = asama, d.surum = kod::SURUM_BILINMIYOR;
  kopyala(d.mesaj, mesaj);
  for (auto& iz : izler)
    if (iz.f == f && iz.no == no) d.surum = iz.surum;
  uint64_t t = simdi(), vade = t + arasi(500, 2000);
  bool yeni = !b || b->d.asama != d.asama || b->d.surum != d.surum || strcmp(b->d.mesaj, d.mesaj) != 0;
  if (!b) b = eski;
  if (yeni) b->d = d, b->deneme = 0, b->vade = vade;
  b->vade = std::min<uint64_t>(b->vade, vade);
  b->dolu = true, b->tazelik = t;
}

void Cekirdek::seri_satir(const std::string& satir) {
  Motor& c = *ic;
  if (!c.basladi || satir.empty() || satir[0] != '{') return;
  if (satir.size() > SATIR_EN_COK) return c.hata("satir cok uzun");
  Json j(satir);
  const cJSON* k = j.j ? cJSON_GetObjectItemCaseSensitive(j.j, "k") : nullptr;
  if (!cJSON_IsString(k)) return c.hata("bozuk satir");
  std::string tur = k->valuestring;
  long f, no, asama, id;

  if (tur == "kim") {
    c.selam();
  } else if (tur == "merkez") {
    c.merkez_bitis = c.simdi() + MERKEZ_MS;
    if (!c.merkez) c.merkez_ol();
  } else if (tur == "durum") {
    char mesaj[MESAJ_EN_COK + 1] = "";
    if (!j.tam("f", 0, 65535, f) || !j.tam("no", 1, 65535, no) || !j.tam("asama", 1, 4, asama) ||
        j.suz("mesaj", mesaj, MESAJ_EN_COK) < 0)
      return c.hata("bozuk durum");
    c.merkez_durum(static_cast<uint16_t>(f), static_cast<uint16_t>(no), static_cast<uint8_t>(asama), mesaj);
  } else if (tur == "duyuru") {
    char metin[DUYURU_EN_COK + 1] = "";
    if (!j.tam("no", 1, 65535, no) || j.suz("metin", metin, DUYURU_EN_COK) < 0) return c.hata("bozuk duyuru");
    c.duyuru_al(static_cast<uint16_t>(no), metin, true);
  } else if (tur == "ayar") {
    char ad[FENER_AD_EN_COK + 1] = "";
    const cJSON* a = cJSON_GetObjectItemCaseSensitive(j.j, "anahtar");
    uint8_t anahtar[16];
    bool tamam = j.tam("id", 1, 65534, id) && j.suz("ad", ad, FENER_AD_EN_COK) == 1 && cJSON_IsString(a) &&
                 strlen(a->valuestring) == 32;
    for (int i = 0; tamam && i < 16; i++) {
      int u = onaltilik(a->valuestring[2 * i]), d = onaltilik(a->valuestring[2 * i + 1]);
      tamam = u >= 0 && d >= 0;
      anahtar[i] = static_cast<uint8_t>(u * 16 + d);
    }
    if (!tamam) return c.hata("bozuk ayar");
    if (!c.ayarla(static_cast<uint16_t>(id), ad, anahtar)) return c.hata("ayar kaydedilemedi");
    Json y(cJSON_CreateObject());
    y.metin("k", "ayarlandi"), y.sayi("id", id);
    c.o.seri_yaz(y.yaz());
  } else {
    c.hata("bilinmeyen komut");
  }
}

}  // namespace fener
