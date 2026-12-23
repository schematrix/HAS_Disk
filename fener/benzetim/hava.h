// Ortak benzetim ortamı: bellekte NVS, ortak radyo ortamı (menzil, yarım çift yön, çakışma) ve kutu taklidi.
// Shared simulation: in-memory storage, a radio medium (range, half duplex, collisions) and a box stand-in.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "cJSON.h"
#include "fener.h"

namespace benzetim {

constexpr double DUYARLILIK = -132.0;  // SX1262, SF10 BW125 (veri sayfası / datasheet, yaklaşık)
constexpr double YAKALAMA_DB = 6.0;    // aynı SF'de güçlü sinyalin baskın çıkması için fark

using Depo = std::map<std::string, std::vector<uint8_t>>;
using Paket = std::vector<uint8_t>;

struct Ort : fener::Ortam {
  const uint64_t* saat = nullptr;  // benzetimin ortak saati
  uint64_t acilis = 0;             // bu düğüm ne zaman elektrik aldı
  std::mt19937 rng{1};
  Depo* depo = nullptr;
  int pil = 3900, telefon = 1;
  std::function<bool()> bos = [] { return true; };
  std::function<bool(const uint8_t*, size_t)> yolla = [](const uint8_t*, size_t) { return true; };
  std::function<void(const std::string&)> yaz = [](const std::string&) {};
  std::function<void(const char*, const void*, size_t)> sakla_kancasi;  // testler için: güç kesme

  uint64_t simdi_ms() override { return *saat - acilis; }
  uint32_t rastgele() override { return rng(); }
  bool kanal_bos() override { return bos(); }
  bool gonder(const uint8_t* p, size_t n) override { return yolla(p, n); }
  void sakla(const char* ad, const void* p, size_t n) override {
    if (strlen(ad) > 15) std::abort();  // NVS anahtar sınırı
    if (sakla_kancasi) return sakla_kancasi(ad, p, n);
    const uint8_t* b = static_cast<const uint8_t*>(p);
    (*depo)[ad].assign(b, b + n);
  }
  size_t oku(const char* ad, void* p, size_t en_cok) override {
    auto it = depo->find(ad);
    if (it == depo->end() || it->second.size() > en_cok) return 0;
    memcpy(p, it->second.data(), it->second.size());
    return it->second.size();
  }
  void seri_yaz(const std::string& s) override { yaz(s); }
  int pil_mv() override { return pil; }
  int telefon_sayisi() override { return telefon; }
};

struct Dugum {
  int id;
  Ort ort;
  Depo depo;
  std::unique_ptr<fener::Cekirdek> c;  // null: elektrik yok
  uint64_t tx_bitis = 0;
  uint64_t hava_ms = 0;  // toplam yayın süresi
  std::vector<std::pair<uint64_t, uint32_t>> yayinlar;  // (başlangıç, süre)
  std::function<void(const std::string&)> usb;  // bu düğümün USB satırları
};

class Hava {
 public:
  uint64_t t = 0;
  double kayip = 0;      // her alış için ek rastgele kayıp olasılığı
  double sonumleme = 0;  // paket başına hızlı sönümleme (dB, standart sapma)
  unsigned carpisma = 0, alinan = 0, gonderilen = 0;
  std::function<double(int, int)> rssi;  // ortalama alış gücü, düğüm dizinleriyle
  std::function<void(int src, const Paket&)> dinle = [](int, const Paket&) {};
  std::vector<std::unique_ptr<Dugum>> d;
  std::mt19937 rng;

  explicit Hava(uint32_t tohum = 1) : rng(tohum) {
    rssi = [](int a, int b) { return std::abs(a - b) <= 1 ? -90.0 : -200.0; };  // zincir
  }

  Dugum& ekle(int id) {
    auto n = std::make_unique<Dugum>();
    Dugum* p = n.get();
    int i = static_cast<int>(d.size());
    p->id = id;
    p->ort.saat = &t;
    p->ort.depo = &p->depo;
    p->ort.rng.seed(rng());
    p->ort.bos = [this, i] {
      for (auto& y : yayin)
        if (!y.bitti && y.src != i && y.bit > t && rssi(y.src, i) >= DUYARLILIK) return false;
      return true;
    };
    p->ort.yolla = [this, i](const uint8_t* b, size_t n) {
      Dugum& s = *d[i];
      if (s.tx_bitis > t) return false;
      uint32_t sure = fener::yayin_suresi_ms(n);
      yayin.push_back({i, t, t + sure, Paket(b, b + n), false});
      s.tx_bitis = t + sure;
      s.hava_ms += sure;
      s.yayinlar.push_back({t, sure});
      gonderilen++;
      return true;
    };
    p->ort.yaz = [p](const std::string& satir) {
      if (p->usb) p->usb(satir);
    };
    d.push_back(std::move(n));
    return *p;
  }

  void ac(Dugum& n) {
    n.ort.acilis = t;
    n.c = std::make_unique<fener::Cekirdek>(n.ort);
    n.c->basla();
  }
  void kes(Dugum& n) {  // elektrik gitti: yarım kalan yayın kimseye ulaşmaz
    n.c.reset();
    n.tx_bitis = 0;
    for (auto& y : yayin)
      if (d[y.src].get() == &n && y.bit > t) y.bitti = true, y.bit = t;
  }
  // Önceden eşleştirilmiş kurulum (kutunun "ayar" satırı gibi)
  void ayarla(Dugum& n, const std::string& ad, const char* anahtar) {
    char s[200];
    snprintf(s, sizeof s, "{\"k\":\"ayar\",\"id\":%d,\"ad\":\"%s\",\"anahtar\":\"%s\"}", n.id, ad.c_str(), anahtar);
    n.c->seri_satir(s);
  }

  void adim(uint64_t ms) {
    t += ms;
    teslim();
    for (auto& n : d)
      if (n->c) n->c->adim();
  }

 private:
  struct Yayin {
    int src;
    uint64_t bas, bit;
    Paket veri;
    bool bitti;  // teslim edildi
  };
  std::vector<Yayin> yayin;

  void teslim() {
    for (size_t k = 0; k < yayin.size(); k++) {
      if (yayin[k].bitti || yayin[k].bit > t) continue;
      yayin[k].bitti = true;
      Yayin y = yayin[k];  // alıcılar yeni yayın ekleyebilir
      Dugum& s = *d[y.src];
      if (s.c) s.c->gonderim_bitti();
      dinle(y.src, y.veri);
      for (int r = 0; r < static_cast<int>(d.size()); r++) {
        if (r == y.src || !d[r]->c) continue;
        double g = rssi(y.src, r);
        if (sonumleme > 0) g += std::normal_distribution<double>(0, sonumleme)(rng);
        if (g < DUYARLILIK) continue;
        bool dinliyor = true, bozuk = false;
        for (const Yayin& o : yayin) {
          if (o.src == y.src && o.bas == y.bas) continue;
          if (o.bas >= y.bit || o.bit <= y.bas) continue;
          if (o.src == r) dinliyor = false;  // yarım çift yönlü
          else if (g - rssi(o.src, r) < YAKALAMA_DB && rssi(o.src, r) >= DUYARLILIK - YAKALAMA_DB) bozuk = true;
        }
        if (!dinliyor) continue;
        if (bozuk) {
          carpisma++;
          continue;
        }
        if (kayip > 0 && std::uniform_real_distribution<double>(0, 1)(rng) < kayip) continue;
        alinan++;
        d[r]->c->paket_geldi(y.veri.data(), y.veri.size(), static_cast<int>(g), static_cast<float>(g + 117));
      }
    }
    // Süren bir yayınla artık örtüşemeyecek eski kayıtları at
    uint64_t esik = t;
    for (auto& y : yayin)
      if (!y.bitti) esik = std::min(esik, y.bas);
    yayin.erase(std::remove_if(yayin.begin(), yayin.end(), [&](const Yayin& y) { return y.bitti && y.bit <= esik; }),
                yayin.end());
  }
};

// ---- küçük JSON yardımcıları ----
struct J {
  cJSON* j;
  explicit J(const std::string& s) : j(cJSON_Parse(s.c_str())) {}
  J(const J&) = delete;
  ~J() { cJSON_Delete(j); }
  long sayi(const char* ad, long yoksa = -999999) const {
    const cJSON* x = cJSON_GetObjectItemCaseSensitive(j, ad);
    return cJSON_IsNumber(x) ? static_cast<long>(x->valuedouble) : cJSON_IsBool(x) ? cJSON_IsTrue(x) : yoksa;
  }
  std::string metin(const char* ad) const {
    const cJSON* x = cJSON_GetObjectItemCaseSensitive(j, ad);
    return cJSON_IsString(x) ? x->valuestring : "";
  }
};

// Kriz Masası taklidi: her 30 sn "merkez", her cagri'ya kayıttan sonra durum, onay'ları not eder.
struct Kutu {
  struct Kayit {
    uint64_t ilk = 0;
    int tur = 0, kisi = 0, iptal = 0, asama = 1, onay = 0;
    std::string ad, notu, mesaj;
  };
  Hava& h;
  Dugum& m;
  std::map<std::pair<long, long>, Kayit> cagrilar;
  std::vector<std::pair<uint64_t, std::string>> kuyruk;  // merkeze yazılacaklar (gecikmeli)
  bool acik = true;
  uint64_t sonraki_merkez = 0;
  unsigned cagri_satiri = 0, nabiz = 0, onay = 0;

  Kutu(Hava& hava, Dugum& merkez) : h(hava), m(merkez) {
    m.usb = [this](const std::string& s) { satir(s); };
  }
  void durum(long f, long no) {
    const Kayit& k = cagrilar[{f, no}];
    char s[200];
    snprintf(s, sizeof s, "{\"k\":\"durum\",\"f\":%ld,\"no\":%ld,\"asama\":%d,\"mesaj\":\"%s\"}", f, no, k.asama,
             k.mesaj.c_str());
    kuyruk.push_back({h.t + 200, s});
  }
  void asama(long f, long no, int a, const std::string& mesaj = "") {
    Kayit& k = cagrilar[{f, no}];
    k.asama = a, k.mesaj = mesaj;
    if (acik) durum(f, no);
  }
  void satir(const std::string& s) {
    if (!acik || s.empty() || s[0] != '{') return;
    J j(s);
    std::string tur = j.metin("k");
    long f = j.sayi("f"), no = j.sayi("no");
    if (tur == "cagri") {
      cagri_satiri++;
      Kayit& k = cagrilar[{f, no}];
      if (!k.ilk) k.ilk = h.t;
      k.tur = static_cast<int>(j.sayi("tur")), k.kisi = static_cast<int>(j.sayi("kisi"));
      k.iptal = static_cast<int>(j.sayi("iptal"));
      k.ad = j.metin("ad"), k.notu = j.metin("not");
      durum(f, no);
    } else if (tur == "onay") {
      onay++;
      auto it = cagrilar.find({f, no});
      if (it != cagrilar.end()) it->second.onay = std::max(it->second.onay, static_cast<int>(j.sayi("asama")));
    } else if (tur == "nabiz") {
      nabiz++;
    }
  }
  void adim() {
    if (!acik) {
      kuyruk.clear();
      return;
    }
    if (h.t >= sonraki_merkez && m.c) m.c->seri_satir("{\"k\":\"merkez\"}"), sonraki_merkez = h.t + 30000;
    for (size_t i = 0; i < kuyruk.size();) {
      if (kuyruk[i].first > h.t) {
        i++;
        continue;
      }
      std::string s = kuyruk[i].second;
      kuyruk.erase(kuyruk.begin() + static_cast<long>(i));
      if (m.c) m.c->seri_satir(s);
    }
  }
};

}  // namespace benzetim
