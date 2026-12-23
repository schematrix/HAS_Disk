// Birim testleri: çatı yok, her test bir işlev. / Unit tests, no framework.
#include <cstdlib>
#include <set>
#include <tuple>

#include "hava.h"
#include "kod.h"

using namespace benzetim;
using fener::Mac;
using fener::Tip;
namespace kod = fener::kod;

static int hatalar = 0, denetim = 0;
#define DENE(...)                                                          \
  do {                                                                     \
    denetim++;                                                             \
    if (!(__VA_ARGS__)) {                                                  \
      hatalar++;                                                           \
      fprintf(stderr, "HATA %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
    }                                                                      \
  } while (0)

static const char* ANAHTAR = "000102030405060708090a0b0c0d0e0f";
static const uint8_t ANAHTAR_B[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
static const Mac TEL = {{2, 0, 0, 0, 0, 1}}, TEL2 = {{2, 0, 0, 0, 0, 2}};

static void sur(Hava& h, uint64_t ms, Kutu* k = nullptr, uint64_t adim = 50) {
  for (uint64_t son = h.t + ms; h.t < son;) {
    h.adim(adim);
    if (k) k->adim();
  }
}

// n düğümlü zincir; 0. düğüm merkez adayı. id'ler 1..n
struct Zincir {
  Hava h;
  explicit Zincir(int n, uint32_t tohum = 1) : h(tohum) {
    for (int i = 0; i < n; i++) {
      Dugum& d = h.ekle(i + 1);
      h.ac(d);
      h.ayarla(d, "F" + std::to_string(i + 1), ANAHTAR);
    }
  }
  Dugum& operator[](int i) { return *h.d[i]; }
};

static fener::Yanit post(Dugum& d, const std::string& govde, const Mac& kim = TEL, const char* yol = "/api/cagri") {
  return d.c->http("POST", yol, govde, kim);
}
static std::string cagri_json(int tur, int kisi = 1, const std::string& ad = "", const std::string& notu = "") {
  return "{\"tur\":" + std::to_string(tur) + ",\"kisi\":" + std::to_string(kisi) + ",\"ad\":\"" + ad + "\",\"not\":\"" + notu +
         "\"}";
}

struct Telefon {  // /api/durum içindeki tek çağrı
  bool var = false;
  long asama = -1, iptal = -1, kisi = -1, bekliyor = -1, yas = -1;
  std::string mesaj, ad, notu;
};
static Telefon bak(Dugum& d, long no, const Mac& kim = TEL) {
  J j(d.c->http("GET", "/api/durum", "", kim).json);
  Telefon t;
  const cJSON* x;
  cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(j.j, "cagrilar")) {
    if (cJSON_GetObjectItemCaseSensitive(x, "no")->valuedouble != no) continue;
    char* s = cJSON_PrintUnformatted(x);
    J o(s);
    cJSON_free(s);
    t = {true,       o.sayi("asama"),  o.sayi("iptal"), o.sayi("kisi"), o.sayi("bekliyor"), o.sayi("yas"),
         o.metin("mesaj"), o.metin("ad"), o.metin("not")};
  }
  return t;
}
// Sahte merkez: doğrudan paket üretir
static Paket paket(uint16_t kaynak, uint16_t acilis, uint16_t sira, Tip tip, const uint8_t* yuk, size_t n, uint8_t ttl = 5) {
  uint8_t p[fener::PAKET_EN_COK];
  size_t l = kod::paketle(ANAHTAR_B, {ttl, kaynak, acilis, sira, tip}, yuk, n, p);
  return Paket(p, p + l);
}
static Paket durum_paketi(uint16_t hedef, uint16_t no, uint8_t asama, const char* mesaj, uint8_t surum, uint16_t sira,
                          uint16_t kaynak = 99, uint16_t acilis = 1) {
  kod::Durum d{};
  d.hedef = hedef, d.no = no, d.asama = asama, d.surum = surum;
  strncpy(d.mesaj, mesaj, fener::MESAJ_EN_COK);
  uint8_t y[kod::YUK_EN_COK];
  return paket(kaynak, acilis, sira, Tip::DURUM, y, kod::yaz(d, y));
}
static void ver(Dugum& d, const Paket& p) { d.c->paket_geldi(p.data(), p.size(), -80, 5); }

static void kodlayici() {
  uint8_t y[kod::YUK_EN_COK];
  kod::Cagri c{};
  c.no = 300, c.tur = 1, c.kisi = 99, c.iptal = true, c.surum = 127, c.yas = 123456;
  memset(c.ad, 'a', fener::AD_EN_COK);
  memset(c.notu, 'n', fener::NOT_EN_COK);
  size_t n = kod::yaz(c, y);
  kod::Cagri c2{};
  DENE(kod::coz(y, n, c2));
  DENE(c2.no == 300 && c2.kisi == 99 && c2.iptal && c2.surum == 127 && c2.yas == 123456);
  DENE(strcmp(c.ad, c2.ad) == 0 && strcmp(c.notu, c2.notu) == 0);
  for (size_t k = 0; k < n; k++) DENE(!kod::coz(y, k, c2));
  DENE(!kod::coz(y, n + 1, c2));

  Paket p = paket(7, 3, 9, Tip::CAGRI, y, n);
  DENE(p.size() == n + 17 && p.size() <= fener::PAKET_EN_COK);
  kod::Baslik b{};
  uint8_t acik[kod::YUK_EN_COK];
  DENE(kod::paket_coz(ANAHTAR_B, p.data(), p.size(), b, acik) == static_cast<int>(n));
  DENE(b.kaynak == 7 && b.acilis == 3 && b.sira == 9 && b.tip == Tip::CAGRI && memcmp(acik, y, n) == 0);
  for (size_t i = 0; i < p.size(); i++) {  // ttl dışında her bayt doğrulanır
    Paket q = p;
    q[i] ^= 0x10;
    int r = kod::paket_coz(ANAHTAR_B, q.data(), q.size(), b, acik);
    DENE(i == 1 ? r == static_cast<int>(n) : r < 0);
  }
  uint8_t baska[16] = {1};
  DENE(kod::paket_coz(baska, p.data(), p.size(), b, acik) < 0);
  for (size_t k = 0; k < p.size(); k++) DENE(kod::paket_coz(ANAHTAR_B, p.data(), k, b, acik) < 0);
  DENE(kod::paketle(ANAHTAR_B, b, y, kod::YUK_EN_COK + 1, acik) == 0);

  kod::Durum d{7, 12, 3, "yoldayız", 5}, d2{};
  n = kod::yaz(d, y);
  DENE(kod::coz(y, n, d2) && d2.hedef == 7 && d2.no == 12 && d2.asama == 3 && d2.surum == 5 && !strcmp(d2.mesaj, "yoldayız"));
  d.asama = 5;
  DENE(!kod::coz(y, kod::yaz(d, y), d2));
  kod::Onay o{12, 2, 77}, o2{};
  DENE(kod::coz(y, kod::yaz(o, y), o2) && o2.no == 12 && o2.asama == 2 && o2.ozet == 77);
  kod::Nabiz v{3900, 100000, 3, 4, 500, 1}, v2{};
  DENE(kod::coz(y, kod::yaz(v, y), v2) && v2.pil_mv == 3900 && v2.calisma_dk == 100000 && v2.duyuru_no == 500);
  kod::Duyuru u{}, u2{};
  u.no = 4;
  memset(u.metin, 'x', fener::DUYURU_EN_COK);
  DENE(kod::coz(y, kod::yaz(u, y), u2) && u2.no == 4 && strlen(u2.metin) == fener::DUYURU_EN_COK);

  // rastgele yükler: çökmemeli, sınır aşmamalı
  std::mt19937 rng(5);
  for (int i = 0; i < 200000; i++) {
    size_t l = rng() % (kod::YUK_EN_COK + 1);
    std::vector<uint8_t> r(l);
    for (auto& x : r) x = static_cast<uint8_t>(rng());
    if (l > 10 && i % 2) r[9] = static_cast<uint8_t>(rng() % 30);
    kod::Cagri a;
    kod::Durum b1;
    kod::Onay e;
    kod::Nabiz f;
    kod::Duyuru g;
    if (kod::coz(r.data(), l, a)) DENE(strlen(a.ad) <= fener::AD_EN_COK && strlen(a.notu) <= fener::NOT_EN_COK);
    if (kod::coz(r.data(), l, b1)) DENE(strlen(b1.mesaj) <= fener::MESAJ_EN_COK);
    kod::coz(r.data(), l, e), kod::coz(r.data(), l, f), kod::coz(r.data(), l, g);
  }

  DENE(fener::yayin_suresi_ms(20) == 404);   // LoRa hesaplayıcısıyla aynı (403,5 ms)
  DENE(fener::yayin_suresi_ms(152) == 1469);  // 1468,4 ms
}

static std::string suz(const std::string& g, size_t en_cok) {
  std::vector<char> c(en_cok + 1);
  kod::temizle(g.data(), g.size(), c.data(), en_cok);
  return c.data();
}
static void metin_suzgeci() {
  DENE(suz("şğü", 5) == "şğ");  // karakter ortadan bölünmez
  DENE(suz("ab😀", 5) == "ab");
  DENE(suz("ab😀", 6) == "ab😀");
  DENE(suz(std::string("a\0b\x01\x7f", 5), 20) == "ab");
  DENE(suz("a\nb\tc", 20) == "a b c");
  DENE(suz("a\xc0\xafz", 20) == "az");      // uzun kodlama
  DENE(suz("a\xed\xa0\x80z", 20) == "az");  // vekil
  DENE(suz("a\xf4\x90\x80\x80z", 20) == "az");
  DENE(suz("a\xe2\x80\xaez", 20) == "az");  // yön değiştirici
  DENE(suz("a\xc5", 20) == "a");
  std::mt19937 rng(2);
  for (int i = 0; i < 20000; i++) {
    std::string s(rng() % 60, 0);
    for (auto& x : s) x = static_cast<char>(rng());
    std::string c = suz(s, 24);
    DENE(c.size() <= 24 && suz(c, 24) == c);
  }
}

static void http_kurallari() {
  Zincir z(1);
  Dugum& d = z[0];
  auto y = post(d, cagri_json(1, 2, "Ayşe", "2. kat"));
  DENE(y.kod == 201 && y.json == "{\"no\":1}");
  Telefon t = bak(d, 1);
  DENE(t.var && t.asama == 0 && t.kisi == 2 && t.ad == "Ayşe" && t.notu == "2. kat" && t.bekliyor == 1);
  DENE(!bak(d, 1, TEL2).var);  // başka telefon göremez
  y = post(d, "{\"tur\":1,\"kisi\":5}");  // aynı tür: güncelle, verilmeyen alanlar kalır
  DENE(y.kod == 200 && y.json == "{\"no\":1}" && bak(d, 1).kisi == 5 && bak(d, 1).notu == "2. kat");
  DENE(post(d, "{\"no\":1}", TEL2, "/api/iptal").kod == 404);
  DENE(post(d, "{\"no\":1}", TEL, "/api/iptal").kod == 200 && bak(d, 1).iptal == 1);
  DENE(post(d, "{\"no\":1}", TEL, "/api/iptal").kod == 200);
  DENE(post(d, "{\"no\":9}", TEL, "/api/iptal").kod == 404);
  // iptalden sonra aynı tür yeni çağrıdır; 10 dk'da en çok 4 yeni
  DENE(post(d, cagri_json(1)).kod == 201);
  DENE(post(d, cagri_json(2)).kod == 201);
  DENE(post(d, cagri_json(3)).kod == 201);
  DENE(post(d, cagri_json(4)).kod == 429);
  DENE(post(d, cagri_json(2, 7)).kod == 200);  // güncelleme sayılmaz
  DENE(post(d, cagri_json(4), TEL2).kod == 201);
  sur(z.h, 10 * 60000 + 1000);
  DENE(post(d, cagri_json(4)).kod == 201);
  // art arda değişiklik sınırı (flash ömrü)
  int reddedilen = 0;
  for (int i = 0; i < 40; i++) reddedilen += post(d, cagri_json(4, 1 + i % 90 + 1)).kod == 429;
  DENE(reddedilen == 20);

  for (const char* kotu : {"", "x", "[1]", "{\"tur\":0,\"kisi\":1}", "{\"tur\":7,\"kisi\":1}", "{\"tur\":1.5,\"kisi\":1}",
                           "{\"tur\":1,\"kisi\":0}", "{\"tur\":1,\"kisi\":100}", "{\"tur\":\"1\",\"kisi\":1}",
                           "{\"tur\":1e999,\"kisi\":1}", "{\"tur\":1,\"kisi\":1,\"ad\":5}", "{\"tur\":1}"})
    DENE(post(d, kotu).kod == 400);
  DENE(post(d, std::string(700, '[')).kod == 400);  // derin iç içe: özyineleme yok
  DENE(post(d, std::string(5000, ' ')).kod == 413);
  DENE(d.c->http("GET", "/api/cagri", "", TEL).kod == 405);
  DENE(d.c->http("GET", "/api/yok", "", TEL).kod == 404);
  DENE(d.c->http("GET", "/api/durum?x=1", "", TEL).kod == 200);
  std::mt19937 rng(3);
  const char* parca[] = {"{", "}", "\"tur\"", ":", "1", ",", "\"kisi\"", "[", "]", "\"", "\\", "null", "ş", "\xff"};
  for (int i = 0; i < 20000; i++) {
    std::string s;
    for (int k = rng() % 20; k > 0; k--) s += parca[rng() % 14];
    post(d, s);
    post(d, s, TEL, "/api/iptal");
  }
  // uzun alanlar karakter sınırında kesilir
  std::string uzun;
  for (int i = 0; i < 100; i++) uzun += "ş";
  y = post(d, cagri_json(5, 1, uzun, uzun), {{9, 9, 9, 9, 9, 9}});
  DENE(y.kod == 201);
  t = bak(d, J(y.json).sayi("no"), {{9, 9, 9, 9, 9, 9}});
  DENE(t.ad.size() == 24 && t.notu.size() == 100);
}

static Mac mac(int i) { return {{4, 0, 0, 0, static_cast<uint8_t>(i >> 8), static_cast<uint8_t>(i)}}; }

static void dolu_depo() {
  Zincir z(1);
  Dugum& d = z[0];
  Kutu k(z.h, d);
  k.acik = false;
  for (int i = 0; i < 32; i++) DENE(post(d, cagri_json(i < 2 ? 6 : 4), mac(i)).kod == 201);
  DENE(post(d, cagri_json(1), mac(100)).kod == 507);  // hiçbiri kutuda değil: hiçbiri atılmaz
  DENE(post(d, cagri_json(4), mac(101)).kod == 507);
  k.acik = true;
  sur(z.h, 60000, &k);
  DENE(bak(d, 1, mac(0)).asama == 1 && bak(d, 32, mac(31)).asama == 1);
  DENE(post(d, cagri_json(4), mac(101)).kod == 507);  // acil değil: güvendeyim'i itemez
  DENE(post(d, cagri_json(1), mac(100)).kod == 201);  // acil: en eski kutudaki güvendeyim gider
  DENE(!bak(d, 1, mac(0)).var && bak(d, 2, mac(1)).var);
  k.asama(1, 5, 4);  // biten çağrının yeri her zaman kullanılabilir
  sur(z.h, 10000, &k);
  DENE(post(d, cagri_json(4), mac(101)).kod == 201);
  DENE(!bak(d, 5, mac(4)).var);
  // silinen çağrı için gelen DURUM yine onaylanır, merkez sonsuza dek yinelemesin
  sur(z.h, 24 * 3600000ull + 60000, &k, 500);
  k.acik = false;
}

static void gorunum_suresi_ve_yas() {
  Zincir z(1);
  Dugum& d = z[0];
  Kutu k(z.h, d);
  DENE(post(d, cagri_json(1)).kod == 201);
  sur(z.h, 20 * 60000, &k, 200);
  long yas = bak(d, 1).yas;
  DENE(yas >= 1199 && yas <= 1201);
  z.h.kes(d);
  sur(z.h, 3600000, nullptr, 1000);
  z.h.ac(d);
  yas = bak(d, 1).yas;  // kapalı süre bilinemez; kayıp en çok 5 dk
  DENE(yas >= 900 && yas <= 1201);
  k.asama(1, 1, 4, "tamam");
  sur(z.h, 5000, &k);
  DENE(bak(d, 1).asama == 4);
  sur(z.h, 23 * 3600000ull, &k, 1000);
  z.h.kes(d);
  z.h.ac(d);
  DENE(bak(d, 1).var);
  sur(z.h, 3600000 + 600000, &k, 1000);
  DENE(!bak(d, 1).var);
}

static void asama_yalniz_ileri() {
  Zincir z(1);
  Dugum& d = z[0];
  post(d, cagri_json(1));
  ver(d, durum_paketi(1, 1, 3, "geliyoruz", 0, 1));
  DENE(bak(d, 1).asama == 3 && bak(d, 1).mesaj == "geliyoruz" && bak(d, 1).bekliyor == 0);
  ver(d, durum_paketi(1, 1, 1, "eski", 0, 2));
  DENE(bak(d, 1).asama == 3 && bak(d, 1).mesaj == "geliyoruz");
  ver(d, durum_paketi(1, 1, 3, "5 dk", 0, 3));
  DENE(bak(d, 1).mesaj == "5 dk");
  ver(d, durum_paketi(2, 1, 4, "baskasina", 0, 4));
  ver(d, durum_paketi(1, 7, 4, "olmayan", 0, 5));
  DENE(bak(d, 1).asama == 3);
  // eski sürüme verilen yanıt, düzeltmeyi onaylamaz
  post(d, cagri_json(1, 8));
  DENE(bak(d, 1).bekliyor == 1 && bak(d, 1).asama == 3);
  ver(d, durum_paketi(1, 1, 3, "5 dk", 0, 6));
  DENE(bak(d, 1).bekliyor == 1);
  ver(d, durum_paketi(1, 1, 3, "5 dk", kod::SURUM_BILINMIYOR, 7));
  DENE(bak(d, 1).bekliyor == 1);
  ver(d, durum_paketi(1, 1, 3, "5 dk", 1, 8));
  DENE(bak(d, 1).bekliyor == 0);
}

static void yeniden_oynatma_ve_aktarma() {
  Zincir z(1);
  Dugum& d = z[0];
  unsigned once = z.h.gonderilen;
  kod::Cagri c{};
  c.no = 1, c.tur = 1, c.kisi = 1;
  uint8_t y[kod::YUK_EN_COK];
  size_t n = kod::yaz(c, y);
  Paket p = paket(50, 2, 100, Tip::CAGRI, y, n);
  ver(d, p);
  sur(z.h, 5000);
  DENE(z.h.gonderilen == once + 1);  // bir kez aktarıldı
  ver(d, p);
  sur(z.h, 5000);
  DENE(z.h.gonderilen == once + 1);
  ver(d, paket(50, 2, 99, Tip::CAGRI, y, n));  // sırası bozuk ama yeni: aktarılır
  sur(z.h, 5000);
  DENE(z.h.gonderilen == once + 2);
  ver(d, paket(50, 2, 36, Tip::CAGRI, y, n));  // pencere dışı (64)
  ver(d, paket(50, 1, 500, Tip::CAGRI, y, n));  // eski açılış
  ver(d, paket(50, 2, 101, Tip::CAGRI, y, n, 0));  // ttl 0
  ver(d, paket(1, 9, 9, Tip::CAGRI, y, n));        // kendi yankımız
  sur(z.h, 5000);
  DENE(z.h.gonderilen == once + 2);
  // iki kopya daha duyulursa aktarmaz
  Paket q = paket(50, 2, 102, Tip::CAGRI, y, n), q2 = q;
  q2[1] = 4;
  ver(d, q), ver(d, q2), ver(d, q2);
  sur(z.h, 5000);
  DENE(z.h.gonderilen == once + 2);
  // eşleşmemiş fener telsizde susar
  Hava h;
  Dugum& e = h.ekle(1);
  h.ac(e);
  DENE(post(e, cagri_json(1)).kod == 201);
  sur(h, 600000);
  DENE(h.gonderilen == 0 && bak(e, 1).asama == 0);
  h.ayarla(e, "Yeni", ANAHTAR);  // eşleşince eski çağrı korunur ve gönderilir
  DENE(bak(e, 1).var);
  sur(h, 20000);
  DENE(h.gonderilen >= 1);
  h.ayarla(e, "Yeni", "ffffffffffffffffffffffffffffffff");  // anahtar değişti: eskiler silinir
  DENE(!bak(e, 1).var);
  h.kes(e), h.ac(e);
  DENE(!bak(e, 1).var);
}

// Yanıtı duyulan paket aktarılmaz; yanlış sürüm/aşama budamaz
static void aktarma_budama() {
  uint8_t y[kod::YUK_EN_COK];
  kod::Cagri c{};
  c.no = 4, c.tur = 1, c.kisi = 1, c.surum = 2;
  size_t n = kod::yaz(c, y);
  auto yayinlanan = [](Zincir& z, const std::vector<Paket>& gelen) {
    std::vector<int> tipler;
    z.h.dinle = [&](int, const Paket& p) { tipler.push_back(p[8]); };
    for (auto& p : gelen) ver(z[0], p);
    sur(z.h, 8000);
    return tipler;
  };
  uint8_t o_yuk[kod::YUK_EN_COK];
  auto onay = [&](uint8_t asama, const char* mesaj) {
    kod::Onay o{4, asama, static_cast<uint8_t>(kod::crc32(mesaj, strlen(mesaj)))};
    return paket(50, 1, 9, Tip::ONAY, o_yuk, kod::yaz(o, o_yuk));
  };
  const int CAGRI = 1, DURUM = 2, ONAY = 5;
  Paket cagri = paket(50, 1, 1, Tip::CAGRI, y, n);
  {  // aynı sürüme DURUM: çağrı kutuda, aktarma
    Zincir z(1);
    DENE(yayinlanan(z, {cagri, durum_paketi(50, 4, 1, "", 2, 1)}) == std::vector<int>{DURUM});
  }
  {  // eski sürüme DURUM: çağrı yine aktarılır
    Zincir z(1);
    auto t = yayinlanan(z, {cagri, durum_paketi(50, 4, 1, "", 1, 1)});
    DENE(std::count(t.begin(), t.end(), CAGRI) == 1 && std::count(t.begin(), t.end(), DURUM) == 1);
  }
  {  // aynı aşama+mesaja ONAY: DURUM aktarılmaz
    Zincir z(1);
    DENE(yayinlanan(z, {durum_paketi(50, 4, 3, "gel", 2, 1), onay(3, "gel")}) == std::vector<int>{ONAY});
  }
  {  // eski aşamanın gecikmiş ONAY'ı yeni DURUM'u budamaz
    Zincir z(1);
    auto t = yayinlanan(z, {durum_paketi(50, 4, 3, "gel", 2, 1), onay(1, "")});
    DENE(std::count(t.begin(), t.end(), DURUM) == 1);
  }
  {  // yeni kopya eskinin yerine geçer, tek aktarma
    Zincir z(1);
    DENE(yayinlanan(z, {cagri, paket(50, 1, 2, Tip::CAGRI, y, n)}) == std::vector<int>{CAGRI});
  }
}

static void rastgele_paketler() {
  Zincir z(2);
  std::mt19937 rng(11);
  uint8_t y[kod::YUK_EN_COK];
  for (int i = 0; i < 100000; i++) {
    size_t n = rng() % 200;
    std::vector<uint8_t> r(n);
    for (auto& x : r) x = static_cast<uint8_t>(rng());
    if (n > 9) r[0] = kod::SIHIR, r[8] = static_cast<uint8_t>(rng() % 8);
    z[1].c->paket_geldi(r.data(), r.size(), -50, static_cast<float>(rng() % 60) - 30);
  }
  // anahtarı bilen ama bozuk yük gönderen
  z[0].c->seri_satir("{\"k\":\"merkez\"}");
  for (int i = 0; i < 20000; i++) {
    size_t n = 1 + rng() % kod::YUK_EN_COK;
    for (size_t k = 0; k < n; k++) y[k] = static_cast<uint8_t>(rng() % (k < 8 ? 6 : 256));
    Paket p = paket(static_cast<uint16_t>(rng() % 200), 1, static_cast<uint16_t>(i), static_cast<Tip>(rng() % 8), y, n);
    ver(z[rng() % 2], p);
    if (i % 100 == 0) sur(z.h, 500);
  }
  DENE(post(z[1], cagri_json(1)).kod == 201);
}

static void seri_satirlari() {
  Zincir z(1);
  Dugum& d = z[0];
  std::vector<std::string> cikti;
  d.usb = [&](const std::string& s) { cikti.push_back(s); };
  d.c->seri_satir("{\"k\":\"kim\"}");
  DENE(cikti.size() == 1);
  J s(cikti[0]);
  DENE(s.metin("k") == "selam" && s.sayi("id") == 1 && s.metin("ad") == "F1" && s.sayi("eslesti") == 1);
  DENE(s.metin("parmak") == "be45cb26");  // sha256(00..0f)
  cikti.clear();
  d.c->seri_satir("log satiri");
  d.c->seri_satir("");
  DENE(cikti.empty());
  for (const char* kotu : {"{", "{}", "{\"k\":5}", "{\"k\":\"ne\"}", "{\"k\":\"durum\"}",
                           "{\"k\":\"durum\",\"f\":2,\"no\":1,\"asama\":9}", "{\"k\":\"durum\",\"f\":-1,\"no\":1,\"asama\":1}",
                           "{\"k\":\"durum\",\"f\":2,\"no\":1,\"asama\":1,\"mesaj\":3}", "{\"k\":\"duyuru\",\"no\":0}",
                           "{\"k\":\"ayar\",\"id\":2,\"ad\":\"x\",\"anahtar\":\"00\"}",
                           "{\"k\":\"ayar\",\"id\":2,\"ad\":\"x\",\"anahtar\":\"zz0102030405060708090a0b0c0d0e0f\"}",
                           "{\"k\":\"ayar\",\"id\":0,\"ad\":\"x\",\"anahtar\":\"000102030405060708090a0b0c0d0e0f\"}"}) {
    cikti.clear();
    d.c->seri_satir(kotu);
    DENE(cikti.size() == 1 && J(cikti[0]).metin("k") == "hata");
  }
  d.c->seri_satir("{" + std::string(600, 'a'));
  d.c->seri_satir("{\"k\":" + std::string(400, '['));
  std::mt19937 rng(9);
  const char* parca[] = {"{", "}", "\"k\"", ":", "\"durum\"", ",", "\"f\"", "1", "\"ayar\"", "\"no\"", "[", "\"", "\\"};
  for (int i = 0; i < 20000; i++) {
    std::string x = "{";
    for (int k = rng() % 30; k > 0; k--) x += parca[rng() % 13];
    d.c->seri_satir(x);
  }
  // merkez: kendi çağrısı ve nabzı USB'den, telsiz yok; en uzun satır 512'yi aşmaz
  std::string tirnak;
  for (int i = 0; i < 100; i++) tirnak += "\\\"";
  post(d, cagri_json(1, 99, tirnak, tirnak));
  unsigned once = z.h.gonderilen;
  cikti.clear();
  d.c->seri_satir("{\"k\":\"merkez\"}");
  sur(z.h, 3000);
  bool cagri = false, nabiz = false;
  for (auto& x : cikti) {
    DENE(x.size() <= 512);
    J j(x);
    if (j.metin("k") == "cagri") cagri = j.sayi("atlama") == -1 && j.sayi("f") == 1;
    if (j.metin("k") == "nabiz") nabiz = j.sayi("f") == 1;
  }
  DENE(cagri && nabiz && z.h.gonderilen == once);
  d.c->seri_satir("{\"k\":\"durum\",\"f\":1,\"no\":1,\"asama\":2,\"mesaj\":\"gördük\"}");
  DENE(bak(d, 1).asama == 2 && bak(d, 1).bekliyor == 0 && J(cikti.back()).metin("k") == "onay");
  DENE(d.c->ozet().merkez && d.c->ozet().kutu_var);
  sur(z.h, 91000);
  DENE(!d.c->ozet().merkez);  // kutu susunca merkezlik düşer
  sur(z.h, 46 * 60000, nullptr, 500);
  DENE(!d.c->ozet().kutu_var);
}

static void zincir_uctan_uca() {
  Zincir z(5);
  Kutu k(z.h, z[0]);
  Dugum& u = z[4];  // 4 atlama uzakta
  DENE(post(u, cagri_json(1, 3, "Ali")).kod == 201);
  sur(z.h, 120000, &k);
  DENE(k.cagrilar.count({5, 1}) && k.cagrilar[{5, 1}].ad == "Ali");
  DENE(bak(u, 1).asama == 1 && u.c->ozet().kutu_var);
  k.asama(5, 1, 3, "15 dakikaya oradayız");
  sur(z.h, 120000, &k);
  DENE(bak(u, 1).asama == 3 && bak(u, 1).mesaj == "15 dakikaya oradayız" && k.cagrilar[{5, 1}].onay == 3);
  k.kuyruk.push_back({z.h.t, "{\"k\":\"duyuru\",\"no\":2,\"metin\":\"Su okulda\"}"});
  sur(z.h, 300000, &k);
  for (int i = 0; i < 5; i++) DENE(J(z[i].c->http("GET", "/api/durum", "", TEL).json).metin("duyuru") == "Su okulda");
  // kapalıyken kaçıran fener nabzından sonra duyuruyu alır
  z.h.kes(z[2]);
  k.kuyruk.push_back({z.h.t, "{\"k\":\"duyuru\",\"no\":3,\"metin\":\"Yeni\"}"});
  sur(z.h, 300000, &k);
  z.h.ac(z[2]);
  sur(z.h, 600000, &k);
  DENE(J(u.c->http("GET", "/api/durum", "", TEL).json).metin("duyuru") == "Yeni");
  DENE(k.nabiz > 5);

  // kutu kapalı: merkezlik düşer, çağrı bekler, kutu dönünce ulaşır
  k.acik = false;
  sur(z.h, 100000, &k);
  DENE(!z[0].c->ozet().merkez);
  DENE(post(u, cagri_json(2)).kod == 201);
  sur(z.h, 20 * 60000, &k);
  DENE(bak(u, 2).asama == 0);
  k.acik = true;
  sur(z.h, 8 * 60000, &k);
  DENE(bak(u, 2).asama == 1 && k.cagrilar.count({5, 2}));

  // aradaki fener öldü: çağrı kaybolmaz, geri gelince ulaşır; fener reseti çağrıyı sürdürür
  z.h.kes(z[2]);
  DENE(post(u, cagri_json(3)).kod == 201);
  sur(z.h, 10 * 60000, &k);
  DENE(bak(u, 3).asama == 0);
  z.h.kes(u), z.h.ac(u);
  DENE(bak(u, 3).var && bak(u, 3).asama == 0);
  z.h.ac(z[2]);
  sur(z.h, 10 * 60000, &k);
  DENE(bak(u, 3).asama == 1);
}

// Kayıplı ortamda rastgele işlemler: sonunda kutu ile fener aynı şeyi bilmeli.
static void yakinsama() {
  int denenen = 0, iptaller = 0, asamalar = 0;
  for (uint32_t tohum = 1; tohum <= 25; tohum++) {
    Zincir z(4, tohum);
    Kutu k(z.h, z[0]);
    z.h.kayip = 0.3;
    std::mt19937 rng(tohum * 77);
    std::map<std::tuple<int, int, int>, long> nolar;  // (fener, telefon, tur)
    std::map<std::pair<long, long>, int> istenen;     // kutunun verdiği en yüksek aşama
    for (int i = 0; i < 40; i++) {
      int f = 1 + static_cast<int>(rng() % 3), tel = static_cast<int>(rng() % 2), tur = 1 + static_cast<int>(rng() % 3);
      unsigned is = rng() % 10;
      if (is < 6) {
        post(z[f], cagri_json(tur, 1 + static_cast<int>(rng() % 9), "", std::to_string(rng() % 5)), mac(tel));
      } else if (is < 7) {
        J j(z[f].c->http("GET", "/api/durum", "", mac(tel)).json);
        const cJSON* x = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j.j, "cagrilar"), 0);
        if (x) post(z[f], "{\"no\":" + std::to_string(cJSON_GetObjectItemCaseSensitive(x, "no")->valueint) + "}", mac(tel),
                    "/api/iptal");
      } else if (is < 8) {
        if (!k.cagrilar.empty() && z[0].c->ozet().merkez) {
          auto it = k.cagrilar.begin();
          std::advance(it, rng() % k.cagrilar.size());
          int a = std::min(4, it->second.asama + 1);
          k.asama(it->first.first, it->first.second, a, "m" + std::to_string(i));
        }
      } else if (is < 9) {
        int r = static_cast<int>(rng() % 4);
        z.h.kes(z[r]);
        sur(z.h, rng() % 30000, &k);
        z.h.ac(z[r]);
      }
      sur(z.h, rng() % 60000, &k);
      // telefon asla kutunun göndermediği bir aşama görmez
      for (int g = 1; g < 4; g++)
        for (int t = 0; t < 2; t++) {
          J j(z[g].c->http("GET", "/api/durum", "", mac(t)).json);
          const cJSON* x;
          cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(j.j, "cagrilar")) {
            long no = cJSON_GetObjectItemCaseSensitive(x, "no")->valueint;
            int a = cJSON_GetObjectItemCaseSensitive(x, "asama")->valueint;
            if (a > 0) DENE(k.cagrilar.count({g + 1, no}) && a <= k.cagrilar[{g + 1, no}].asama);
          }
        }
    }
    z.h.kayip = 0.1;
    sur(z.h, 45 * 60000, &k);
    // box durumu kaybetmiş olabilecek (merkez reseti) aşamaları yeniden yollar: kutunun yapması gereken
    for (auto& c : k.cagrilar)
      if (c.second.onay < c.second.asama) k.durum(c.first.first, c.first.second);
    sur(z.h, 45 * 60000, &k);
    for (int g = 1; g < 4; g++)
      for (int t = 0; t < 2; t++) {
        J j(z[g].c->http("GET", "/api/durum", "", mac(t)).json);
        const cJSON* x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(j.j, "cagrilar")) {
          char* s = cJSON_PrintUnformatted(x);
          J o(s);
          cJSON_free(s);
          auto it = k.cagrilar.find({g + 1, o.sayi("no")});
          bool ayni = it != k.cagrilar.end() && o.sayi("bekliyor") == 0 && o.sayi("kisi") == it->second.kisi &&
                      o.sayi("iptal") == it->second.iptal && o.metin("not") == it->second.notu &&
                      o.sayi("asama") == it->second.asama && o.metin("mesaj") == it->second.mesaj;
          if (!ayni) fprintf(stderr, "tohum %u fener %d: %s / kutu asama %d kisi %d\n", tohum, g + 1,
                             o.metin("mesaj").c_str(), it != k.cagrilar.end() ? it->second.asama : -1,
                             it != k.cagrilar.end() ? it->second.kisi : -1);
          DENE(ayni);
          denenen++, iptaller += o.sayi("iptal") == 1, asamalar += o.sayi("asama") > 1;
        }
      }
  }
  printf("  25 tohum, %%30 kayıp, resetler: %d çağrı uyuştu (%d iptal, %d ileri aşama)\n", denenen, iptaller, asamalar);
  DENE(denenen > 200 && iptaller > 20 && asamalar > 20);
}

// Her sakla() çağrısında elektriği kes (yazılmadan / yarım / yazıldıktan hemen sonra).
static void guc_kesme() {
  using Nonce = std::tuple<int, int, int, int>;
  int toplam_yazim = 0;
  for (int kes = 0; kes < 400; kes++) {
    for (int bicim = 0; bicim < 3; bicim++) {
      Hava h;
      Dugum& d = h.ekle(1);
      std::set<Nonce> nonceler;
      bool olu = false;
      h.dinle = [&](int, const Paket& p) {
        DENE(nonceler.insert({p[2] | p[3] << 8, p[4] | p[5] << 8, p[6] | p[7] << 8, p[8]}).second);
      };
      int sayac = 0;
      auto kancaci = [&](int nokta) {
        return [&, nokta](const char* ad, const void* p, size_t n) {
          if (olu) return;
          const uint8_t* b = static_cast<const uint8_t*>(p);
          if (sayac++ == nokta) {
            olu = true;
            if (bicim == 1) d.depo[ad].assign(b, b + n / 2);  // yarım yazım
            if (bicim == 2) d.depo[ad].assign(b, b + n);
            return;
          }
          d.depo[ad].assign(b, b + n);
        };
      };
      d.ort.sakla_kancasi = kancaci(kes);
      auto yolla = d.ort.yolla;
      d.ort.yolla = [&, yolla](const uint8_t* p, size_t n) { return olu ? false : yolla(p, n); };
      h.ac(d);
      h.ayarla(d, "F1", ANAHTAR);

      // senaryo: her adım sonunda elektrik hâlâ varsa beklenen değer güncellenir
      std::map<long, std::pair<int, int>> beklenen;  // no -> (kisi, asama)
      long en_yuksek_no = 0;
      int sira = 0;
      auto cagri = [&](int tur, int kisi, int tel) {
        auto y = post(d, cagri_json(tur, kisi), mac(tel));
        if (!olu && (y.kod == 200 || y.kod == 201)) {
          long no = J(y.json).sayi("no");
          beklenen[no].first = kisi;
          en_yuksek_no = std::max(en_yuksek_no, no);
        }
      };
      auto durum = [&](long no, int asama) {
        ver(d, durum_paketi(1, static_cast<uint16_t>(no), static_cast<uint8_t>(asama), "m", kod::SURUM_BILINMIYOR,
                            static_cast<uint16_t>(++sira)));
        if (!olu) beklenen[no].second = asama;
      };
      cagri(1, 2, 0), sur(h, 5000);
      cagri(2, 3, 1), durum(1, 1), sur(h, 5000);
      cagri(1, 4, 0), durum(2, 3), sur(h, 310000, nullptr, 500);
      if (!olu) h.ayarla(d, "Yeni ad", ANAHTAR);
      d.c->seri_satir("{\"k\":\"duyuru\",\"no\":5,\"metin\":\"d\"}");
      cagri(3, 1, 0), durum(1, 4), sur(h, 5000);
      auto y3 = post(d, "{\"no\":3}", mac(0), "/api/iptal");
      bool iptal_edildi = !olu && y3.kod == 200;
      sur(h, 5000);
      if (sayac <= kes) {
        toplam_yazim = sayac;
        if (bicim == 2) return (void)printf("  güç kesme: %d yazım noktası x 3 biçim\n", toplam_yazim);
        continue;
      }

      h.kes(d);
      // toparlanma açılışının ilk yazımı da yarıda kalsın, sonra temiz açılış
      olu = false, sayac = 0;
      d.ort.sakla_kancasi = kancaci(0);
      h.ac(d);
      sur(h, 30000);
      h.kes(d);
      olu = false;
      d.ort.sakla_kancasi = nullptr;
      h.ac(d);
      if (iptal_edildi) DENE(bak(d, 3, mac(0)).iptal == 1);
      if (kes >= 2) DENE(J(d.c->http("GET", "/api/durum", "", TEL).json).sayi("eslesti") == 1 || beklenen.empty());
      for (auto& [no, v] : beklenen) {
        Telefon t = bak(d, no, mac(no == 2 ? 1 : 0));
        DENE(t.var);  // 201 alan hiçbir çağrı kaybolmaz
        DENE(t.kisi >= v.first);
        DENE(t.asama >= v.second && t.asama <= (no == 2 ? 3 : 4));
      }
      auto y = post(d, cagri_json(4), mac(7));
      DENE(y.kod == 201 && J(y.json).sayi("no") > en_yuksek_no);  // numara yinelenmez
      sur(h, 30000);
      h.kes(d), h.ac(d);
      sur(h, 30000);
    }
  }
  DENE(false);  // döngü senaryodan kısa kaldı
}

static void nonce_ve_sira_tasmasi() {
  // 65535'ten fazla özgün gönderim: sıra taşınca açılış sayacı artar, (açılış,sıra) yinelenmez
  Zincir z(1);
  Dugum& d = z[0];
  post(d, cagri_json(1));
  std::set<std::pair<int, int>> gorulen;
  int en_buyuk_acilis = 0, ilk_acilis = 0;
  bool yinelendi = false;
  z.h.dinle = [&](int, const Paket& p) {
    int a = p[4] | p[5] << 8, s = p[6] | p[7] << 8;
    yinelendi |= !gorulen.insert({a, s}).second;
    if (!ilk_acilis) ilk_acilis = a;
    en_buyuk_acilis = std::max(en_buyuk_acilis, a);
  };
  uint16_t sira = 0, acilis = 1;
  while (gorulen.size() < 66000 && z.h.t < 100ull * 24 * 3600000) {
    if (++sira == 0) acilis++;
    ver(d, durum_paketi(1, 1, 1, "x", 0, sira, 99, acilis));
    sur(z.h, 3900, nullptr, 100);
  }
  DENE(gorulen.size() >= 66000 && !yinelendi && en_buyuk_acilis == ilk_acilis + 1);
  z.h.kes(d), z.h.ac(d);
  sur(z.h, 120000);
  DENE(!yinelendi && en_buyuk_acilis == ilk_acilis + 2);
}

static void gorev_dongusu() {
  // 40 fenerlik çağrı yağmuru aktaran tek fener: her 1 saatlik pencerede <= 360 sn, acile %40 ayrılır
  Zincir z(1);
  Dugum& d = z[0];
  kod::Cagri c{};
  c.no = 1, c.tur = 4, c.kisi = 1;  // düşük öncelik
  memset(c.notu, 'x', 100);
  uint8_t y[kod::YUK_EN_COK];
  size_t n = kod::yaz(c, y);
  uint16_t sira = 0;
  for (int i = 0; i < 3 * 3600; i++) {
    ver(d, paket(50, 1, ++sira, Tip::CAGRI, y, n));
    sur(z.h, 1000, nullptr, 100);
  }
  auto pencere = [&] {
    uint64_t en_cok = 0, toplam = 0;
    size_t bas = 0;
    for (auto& [t, s] : d.yayinlar) {
      toplam += s;
      while (d.yayinlar[bas].first + 3600000 <= t) toplam -= d.yayinlar[bas++].second;
      en_cok = std::max(en_cok, toplam);
    }
    return en_cok;
  };
  DENE(pencere() <= 216000 + 1500);
  DENE(pencere() > 150000);
  // acil trafik ayrılan payı kullanabilir ama %10'u aşamaz
  c.tur = 1;
  n = kod::yaz(c, y);
  for (int i = 0; i < 3 * 3600; i++) {
    ver(d, paket(50, 1, ++sira, Tip::CAGRI, y, n));
    sur(z.h, 1000, nullptr, 100);
  }
  DENE(pencere() <= 360000 && pencere() > 300000);
  printf("  görev döngüsü: en yoğun saatte %.1f sn yayın\n", pencere() / 1000.0);
}

// Kutu yokken çok çağrılı fener tek çağrılık hava harcar; kutu dönünce hepsi ulaşır.
static void tikaniklik() {
  Zincir z(2);
  Kutu k(z.h, z[0]);
  k.acik = false;
  for (int i = 0; i < 32; i++) post(z[1], cagri_json(1 + i % 3), mac(i));
  sur(z.h, 30 * 60000, &k, 100);
  size_t once = z[1].yayinlar.size();
  sur(z.h, 60 * 60000, &k, 100);
  DENE(z[1].yayinlar.size() - once <= 32);  // saatte ~12 yineleme + nabız, 32x12 değil
  k.acik = true;
  uint64_t bas = z.h.t;
  while (k.cagrilar.size() < 32 && z.h.t < bas + 3600000) sur(z.h, 1000, &k, 100);
  DENE(k.cagrilar.size() == 32);
  printf("  32 çağrı, kutu döndükten %.0f sn sonra hepsi kutuda\n", (z.h.t - bas) / 1000.0);
}

// İlk nabız yolda kaybolursa fener 15 dk "kutu yok" demesin; düzenli hâlde nabız seyrek kalsın
static void kayip_nabiz() {
  Zincir z(2);
  Kutu k(z.h, z[0]);
  z.h.kayip = 1;
  sur(z.h, 65000, &k);  // ilk nabız 20-60. saniyede gitti ve kayboldu
  DENE(z[1].yayinlar.size() == 1);
  z.h.kayip = 0;
  sur(z.h, 90000, &k);
  DENE(J(z[1].c->http("GET", "/api/durum", "", TEL).json).sayi("kutu") == 1);
  size_t once = z[1].yayinlar.size();
  sur(z.h, 3 * 3600000, &k, 100);
  size_t n = z[1].yayinlar.size() - once;
  DENE(n >= 9 && n <= 16);  // 15 dk ±%20
  k.acik = false;           // kutu saatlerce kapalı: yine seyrek (kendi nabzı + komşununkini aktarma)
  sur(z.h, 3600000, &k, 100);
  once = z[1].yayinlar.size();
  sur(z.h, 3 * 3600000, &k, 100);
  DENE(z[1].yayinlar.size() - once <= 32);
}

int main() {
  struct {
    const char* ad;
    void (*f)();
  } testler[] = {{"kodlayici", kodlayici},
                 {"metin süzgeci", metin_suzgeci},
                 {"http kuralları", http_kurallari},
                 {"dolu depo", dolu_depo},
                 {"yaş ve görünme süresi", gorunum_suresi_ve_yas},
                 {"aşama yalnız ileri", asama_yalniz_ileri},
                 {"yeniden oynatma, aktarma, eşleşme", yeniden_oynatma_ve_aktarma},
                 {"aktarma budama", aktarma_budama},
                 {"rastgele paketler", rastgele_paketler},
                 {"seri satırları", seri_satirlari},
                 {"zincir uçtan uca", zincir_uctan_uca},
                 {"kayıplı yakınsama", yakinsama},
                 {"güç kesme", guc_kesme},
                 {"sıra taşması", nonce_ve_sira_tasmasi},
                 {"görev döngüsü", gorev_dongusu},
                 {"tıkanıklık", tikaniklik},
                 {"kayıp nabız", kayip_nabiz}};
  for (auto& t : testler) {
    int once = hatalar;
    printf("%s\n", t.ad);
    fflush(stdout);
    t.f();
    if (hatalar != once) printf("  -> %d hata\n", hatalar - once);
  }
  printf("%zu test, %d denetim, %d hata\n", sizeof testler / sizeof *testler, denetim, hatalar);
  return hatalar ? 1 : 0;
}
