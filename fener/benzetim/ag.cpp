// fener-ag: sanal zamanlı ağ benzetimi. Yayılım modeli bir VARSAYIMDIR, saha ölçümü değildir.
// Virtual-time network simulation. The propagation model is an ASSUMPTION, not a field measurement.
//   fener-ag [--kisa] [--tohum N] [--adet N]
#include <cstdlib>

#include "hava.h"

using namespace benzetim;

namespace {

constexpr double TX_DBM = 22, PL_1M = 31.2;  // 869 MHz serbest uzay, 1 m; anten kazancı 0 dB sayıldı
const char* ANAHTAR = "000102030405060708090a0b0c0d0e0f";

struct Senaryo {
  const char* ad;
  int fener = 10, cagri = 40;  // merkez hariç fener sayısı
  double n = 3.8, golge = 8;   // yol kaybı üssü, log-normal gölgeleme (dB)
  double kayip = 0;
  uint64_t sure_dk = 120;
  uint64_t cagri_dk = 10;           // çağrılar ilk şu kadar dakikada açılır
  uint64_t kutu_kes = 0, kutu_don = 0;  // dakika
  uint64_t olum_dk = 0;             // en çok yolu taşıyan fener ölür
};

struct Sonuc {
  int acilan = 0, reddedilen = 0, kutuda = 0, telefonda = 0, yolda_istenen = 0, yolda = 0;
  int olen_cagri = 0, yolsuz_fener = 0, yolsuz_once = 0, fener = 0, kosu = 0;
  std::vector<double> kutu_sn, telefon_sn, yolda_sn;
  double gorev_ort = 0, gorev_en_kotu = 0, saat_en_kotu = 0, merkez_gorev = 0;
  unsigned carpisma = 0, yayin = 0;
};

// Ortalama bağlantı bütçesine göre merkeze yolu olan düğümler (ölü hariç)
std::vector<bool> erisen(const Hava& h, int olu) {
  int n = static_cast<int>(h.d.size());
  std::vector<bool> v(n, false);
  std::vector<int> sira{0};
  v[0] = true;
  for (size_t k = 0; k < sira.size(); k++)
    for (int i = 0; i < n; i++)
      if (!v[i] && i != olu && h.rssi(sira[k], i) >= DUYARLILIK) v[i] = true, sira.push_back(i);
  return v;
}

double yuzdelik(std::vector<double> v, double p) {
  if (v.empty()) return -1;
  std::sort(v.begin(), v.end());
  return v[static_cast<size_t>(p * static_cast<double>(v.size() - 1) + 0.5)];
}

void kos(const Senaryo& s, uint32_t tohum, Sonuc& r) {
  Hava h(tohum);
  std::mt19937 rng(tohum * 7919 + 13);
  auto rast = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); };
  int n = s.fener + 1;
  std::vector<std::pair<double, double>> yer{{0, 500}};
  for (int i = 1; i < n; i++) yer.push_back({rast(200, 3000), rast(0, 1000)});
  std::vector<double> kayip_db(static_cast<size_t>(n * n), 0);
  for (int a = 0; a < n; a++)
    for (int b = a + 1; b < n; b++) {
      double d = std::hypot(yer[a].first - yer[b].first, yer[a].second - yer[b].second);
      double g = TX_DBM - PL_1M - 10 * s.n * std::log10(std::max(d, 1.0)) - std::normal_distribution<double>(0, s.golge)(rng);
      kayip_db[static_cast<size_t>(a * n + b)] = kayip_db[static_cast<size_t>(b * n + a)] = g;
    }
  h.rssi = [&](int a, int b) { return kayip_db[static_cast<size_t>(a * n + b)]; };
  h.sonumleme = 2;
  h.kayip = s.kayip;
  for (int i = 0; i < n; i++) {
    Dugum& d = h.ekle(i + 1);
    h.ac(d);
    h.ayarla(d, "F" + std::to_string(i + 1), ANAHTAR);
  }
  Kutu kutu(h, *h.d[0]);

  // En çok feneri merkezden koparacak düğüm (eşitlikte merkeze en çok komşu olan)
  int olu = -1;
  if (s.olum_dk) {
    int en = -1;
    for (int i = 1; i < n; i++) {
      auto v = erisen(h, i);
      int kopan = n - 1 - static_cast<int>(std::count(v.begin(), v.end(), true));
      int komsu = 0;
      for (int j = 0; j < n; j++) komsu += j != i && h.rssi(i, j) >= DUYARLILIK + 6;
      int puan = kopan * 1000 + (h.rssi(0, i) >= DUYARLILIK ? komsu : 0);
      if (puan > en) en = puan, olu = i;
    }
  }
  {
    auto v = erisen(h, olu), once = erisen(h, -1);
    r.yolsuz_once += s.fener - (static_cast<int>(std::count(once.begin(), once.end(), true)) - 1);
    for (int i = 1; i < n; i++) r.yolsuz_fener += !v[i] && i != olu;
    r.fener += s.fener, r.kosu++;
  }

  struct Cagri {
    uint64_t an;
    int dugum;
    fener::Mac mac;
    int tur;
    long no = 0;
    uint64_t telefon = 0, yolda = 0;
    uint64_t yolda_iste = 0;
    bool bakilmaz = false;
  };
  std::vector<Cagri> c;
  const int turler[] = {1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 4, 4, 4, 4, 5, 5, 5, 6, 6, 6};
  for (int i = 0; i < s.cagri; i++) {
    fener::Mac m{{6, 0, 0, static_cast<uint8_t>(tohum), static_cast<uint8_t>(i >> 8), static_cast<uint8_t>(i)}};
    c.push_back({static_cast<uint64_t>(rast(60000, 60000 + s.cagri_dk * 60000.0)), 1 + i % s.fener, m, turler[rng() % 20]});
  }
  std::sort(c.begin(), c.end(), [](const Cagri& a, const Cagri& b) { return a.an < b.an; });

  uint64_t sonraki_bak = 0;
  size_t sirada = 0;
  while (h.t < s.sure_dk * 60000) {
    h.adim(50);
    kutu.acik = !(s.kutu_don && h.t >= s.kutu_kes * 60000 && h.t < s.kutu_don * 60000);
    kutu.adim();
    if (olu >= 0 && h.t >= s.olum_dk * 60000 && h.d[olu]->c) h.kes(*h.d[olu]);
    for (; sirada < c.size() && c[sirada].an <= h.t; sirada++) {
      Cagri& x = c[sirada];
      Dugum& d = *h.d[x.dugum];
      if (!d.c) {
        x.bakilmaz = true;
        continue;
      }
      auto y = d.c->http("POST", "/api/cagri", "{\"tur\":" + std::to_string(x.tur) + ",\"kisi\":2,\"not\":\"ikinci kat\"}", x.mac);
      if (y.kod == 201)
        x.no = J(y.json).sayi("no"), r.acilan++;
      else
        r.reddedilen++, x.bakilmaz = true;
    }
    if (h.t < sonraki_bak) continue;
    sonraki_bak = h.t + 2000;
    for (size_t i = 0; i < sirada; i++) {
      Cagri& x = c[i];
      if (x.bakilmaz) continue;
      auto it = kutu.cagrilar.find({x.dugum + 1, x.no});
      // ekip kayıttan 60 sn sonra "yola çıktık" der
      if (it != kutu.cagrilar.end() && !x.yolda_iste && kutu.acik && h.t >= it->second.ilk + 60000) {
        x.yolda_iste = h.t;
        kutu.asama(x.dugum + 1, x.no, 3, "yoldayiz");
      }
      Dugum& d = *h.d[x.dugum];
      if (!d.c || x.yolda || it == kutu.cagrilar.end()) continue;
      J j(d.c->http("GET", "/api/durum", "", x.mac).json);
      const cJSON* o = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j.j, "cagrilar"), 0);
      int a = o ? cJSON_GetObjectItemCaseSensitive(o, "asama")->valueint : 0;
      if (a >= 1 && !x.telefon) x.telefon = h.t;
      if (a >= 3) x.yolda = h.t;
    }
  }

  for (auto& x : c) {
    if (!x.no) continue;
    if (x.dugum == olu) {  // ölen fenerdeki çağrılar: fener geri gelene kadar bekler
      auto it = kutu.cagrilar.find({x.dugum + 1, x.no});
      if (it == kutu.cagrilar.end()) {
        r.olen_cagri++;
        continue;
      }
    }
    auto it = kutu.cagrilar.find({x.dugum + 1, x.no});
    if (it == kutu.cagrilar.end()) continue;
    r.kutuda++;
    r.kutu_sn.push_back((it->second.ilk - x.an) / 1000.0);
    if (x.telefon) r.telefonda++, r.telefon_sn.push_back((x.telefon - x.an) / 1000.0);
    if (x.yolda_iste) r.yolda_istenen++;
    if (x.yolda) r.yolda++, r.yolda_sn.push_back((x.yolda - x.yolda_iste) / 1000.0);
  }
  double gorev = 0;
  for (int i = 0; i < n; i++) {
    Dugum& d = *h.d[i];
    double g = 100.0 * static_cast<double>(d.hava_ms) / static_cast<double>(h.t);
    gorev += g / n;
    r.gorev_en_kotu = std::max(r.gorev_en_kotu, g);
    if (i == 0) r.merkez_gorev = std::max(r.merkez_gorev, g);
    uint64_t toplam = 0;
    size_t bas = 0;
    for (auto& [t, sure] : d.yayinlar) {
      toplam += sure;
      while (d.yayinlar[bas].first + 3600000 <= t) toplam -= d.yayinlar[bas++].second;
      r.saat_en_kotu = std::max(r.saat_en_kotu, toplam / 1000.0);
    }
  }
  r.gorev_ort += gorev;
  r.carpisma += h.carpisma, r.yayin += h.gonderilen;
}

void yaz(const Senaryo& s, const Sonuc& r) {
  printf("\n== %s\n", s.ad);
  printf("   1 merkez + %d fener, %d çağrı/koşu, n=%.1f, gölgeleme %.0f dB, ek kayıp %%%.0f, %llu dk, %d koşu\n", s.fener,
         s.cagri, s.n, s.golge, s.kayip * 100, static_cast<unsigned long long>(s.sure_dk), r.kosu);
  printf("   radyo yolu olmayan fener: %d/%d (ortalama bağlantı bütçesine göre)", r.yolsuz_fener, r.fener);
  if (s.olum_dk) printf(", ölümden önce %d", r.yolsuz_once);
  printf("\n");
  printf("   kutuya ulaşan: %d/%d (%%%.1f)", r.kutuda, r.acilan, r.acilan ? 100.0 * r.kutuda / r.acilan : 0);
  if (r.olen_cagri) printf(", ölen fenerde bekleyen: %d", r.olen_cagri);
  if (r.reddedilen) printf(", açılamayan: %d", r.reddedilen);
  printf("\n");
  auto satir = [](const char* ad, const std::vector<double>& v) {
    printf("   %-28s p50 %6.0f  p90 %6.0f  p99 %6.0f  en çok %6.0f sn\n", ad, yuzdelik(v, .5), yuzdelik(v, .9),
           yuzdelik(v, .99), yuzdelik(v, 1));
  };
  satir("çağrı -> kutu", r.kutu_sn);
  satir("çağrı -> telefonda ULASTI", r.telefon_sn);
  satir("kutu YOLDA -> telefonda", r.yolda_sn);
  printf("   telefonda ULASTI: %d/%d, YOLDA: %d/%d\n", r.telefonda, r.kutuda, r.yolda, r.yolda_istenen);
  printf("   görev döngüsü: ortalama %%%.2f, en yüklü düğüm %%%.2f (merkez %%%.2f); en yoğun saat %.0f sn (sınır 360)\n",
         r.gorev_ort / r.kosu, r.gorev_en_kotu, r.merkez_gorev, r.saat_en_kotu);
  printf("   yayın %u, çakışmayla kaybedilen alış %u\n", r.yayin, r.carpisma);
}

}  // namespace

int main(int argc, char** argv) {
  bool kisa = false;
  uint32_t tohum = 1;
  int adet = 5;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--kisa") kisa = true;
    else if (a == "--tohum" && i + 1 < argc) tohum = static_cast<uint32_t>(atoi(argv[++i]));
    else if (a == "--adet" && i + 1 < argc) adet = std::max(1, atoi(argv[++i]));
    else {
      fprintf(stderr, "kullanım: fener-ag [--kisa] [--tohum N] [--adet N]\n");
      return 2;
    }
  }
  printf("fener-ag: yayılım modeli bir VARSAYIMDIR, saha ölçümü değildir.\n");
  printf("log-uzaklık yol kaybı (%.1f dB @1 m), %.0f dBm, duyarlılık %.0f dBm, yakalama %.0f dB, yarım çift yön,\n", PL_1M,
         TX_DBM, DUYARLILIK, YAKALAMA_DB);
  printf("paket başına 2 dB sönümleme; alan 3 km x 1 km, merkez bir uçta. Tohum %u.\n", tohum);

  std::vector<Senaryo> liste;
  Senaryo s;
  s.ad = "Temel";
  liste.push_back(s);
  if (!kisa) {
    s.ad = "En önemli aktarıcı 5. dakikada ölüyor", s.olum_dk = 5;
    liste.push_back(s);
    s = Senaryo{}, s.ad = "Kutu 2.-22. dakikalarda kapalı", s.kutu_kes = 2, s.kutu_don = 22;
    liste.push_back(s);
    s = Senaryo{}, s.ad = "%30 ek paket kaybı", s.kayip = 0.3;
    liste.push_back(s);
    s = Senaryo{}, s.ad = "Zor arazi (n=4.3, menzil ~700 m)", s.n = 4.3;
    liste.push_back(s);
    s = Senaryo{}, s.ad = "Çok zor arazi (n=4.6, ~500 m) ve aktarıcı ölümü", s.n = 4.6, s.olum_dk = 5;
    liste.push_back(s);
    s = Senaryo{}, s.ad = "Kalabalık: 30 fener, 200 çağrı", s.fener = 30, s.cagri = 200;
    liste.push_back(s);
    s = Senaryo{}, s.ad = "Aşırı yük: 30 fener, 600 çağrı, kutu 2.-32. dk kapalı", s.fener = 30, s.cagri = 600;
    s.kutu_kes = 2, s.kutu_don = 32, s.sure_dk = 180;
    liste.push_back(s);
  } else {
    liste[0].sure_dk = 40;
    adet = 2;
  }
  bool tamam = true;
  for (auto& x : liste) {
    Sonuc r;
    for (int k = 0; k < adet; k++) kos(x, tohum + static_cast<uint32_t>(k), r);
    yaz(x, r);
    // sınama: görev döngüsü hiç aşılmaz; kısa koşuda yolu olan her çağrı ulaşır
    tamam &= r.saat_en_kotu <= 360;
    if (kisa) tamam &= r.yolsuz_fener > 0 || r.kutuda == r.acilan;
  }
  printf("\n%s\n", tamam ? "sınama tamam" : "SINAMA BAŞARISIZ");
  return tamam ? 0 : 1;
}
