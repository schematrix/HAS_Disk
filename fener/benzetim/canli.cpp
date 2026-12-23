// fener-canli: gerçek zamanlı benzetim, uçtan uca denemeler için. Her fenerin HTTP sunucusu (127.0.0.1:9000+id)
// ve USB seri yerine geçen bir pty'si (<klasör>/usb<id>) vardır; telsiz benzetilir (varsayılan: zincir).
// Real-time simulation for end-to-end tests: one HTTP server and one pty per fener, simulated radio.
//   fener-canli <klasör> [--sayi 3] [--port 9000] [--kayip 0.1] [--hiz 1] [--ag hat|tam] [--anahtar 32hex] [--bos]
//               [--sayfa index.html] [-v]
// Komutlar (stdin ya da HTTP): kes 2, ver 2, dugme 2, kayip 0.3, durum, cik  |  /_sim/kes?id=2, /_sim/kayip?p=0.3
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "hava.h"

using namespace benzetim;

namespace {

volatile sig_atomic_t dur = 0;

uint64_t gercek_ms() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct Port {  // bir düğümün bilgisayar tarafı
  int dinle = -1, ana = -1, kole = -1;
  std::string satir, yol;
  bool yarim = false;
  uint64_t merkez_son = 0, merkez_enjekte = 0;  // gerçek ms / sanal ms
};

struct Baglanti {
  int fd;
  int dugum;
  uint64_t bas;
  std::string gelen;
};

Hava* hava;
std::vector<Port> portlar;
std::string klasor, sayfa;
bool ayrintili = false;

void pty_kapat(int i) {
  Port& p = portlar[i];
  if (p.ana >= 0) close(p.ana), close(p.kole), unlink(p.yol.c_str());
  p.ana = p.kole = -1;
  p.satir.clear(), p.yarim = false, p.merkez_son = 0;
}

void pty_ac(int i) {
  Port& p = portlar[i];
  p.ana = posix_openpt(O_RDWR | O_NOCTTY);
  if (p.ana < 0 || grantpt(p.ana) || unlockpt(p.ana)) return perror("pty"), exit(1);
  const char* ad = ptsname(p.ana);
  p.kole = open(ad, O_RDWR | O_NOCTTY);  // açık tutulur: okuyan yokken de hata vermez
  if (p.kole < 0) return perror("pty"), exit(1);
  termios t{};
  tcgetattr(p.kole, &t);
  cfmakeraw(&t);
  tcsetattr(p.kole, TCSANOW, &t);
  fcntl(p.ana, F_SETFL, O_NONBLOCK);
  p.yol = klasor + "/usb" + std::to_string(hava->d[i]->id);
  unlink(p.yol.c_str());
  if (symlink(ad, p.yol.c_str())) perror("symlink"), exit(1);
}

void usb_yaz(int i, const std::string& s) {
  Port& p = portlar[i];
  if (ayrintili) printf("[usb%d >] %s\n", hava->d[i]->id, s.c_str());
  if (p.ana < 0) return;
  std::string t = (p.yarim ? "\n" : "") + s + "\n";  // okunmayan dolu tampon satırı bölmüş olabilir
  ssize_t n = write(p.ana, t.data(), t.size());
  p.yarim = n > 0 && static_cast<size_t>(n) < t.size();
}

int bul(int id) {
  for (size_t i = 0; i < hava->d.size(); i++)
    if (hava->d[i]->id == id) return static_cast<int>(i);
  return -1;
}

std::string durum_json() {
  std::string s = "{\"t\":" + std::to_string(hava->t) + ",\"fenerler\":[";
  for (auto& d : hava->d) {
    char b[256];
    if (s.back() != '[') s += ',';
    if (!d->c) {
      snprintf(b, sizeof b, "{\"id\":%d,\"acik\":false}", d->id);
    } else {
      fener::Ozet o = d->c->ozet();
      snprintf(b, sizeof b,
               "{\"id\":%d,\"acik\":true,\"eslesti\":%s,\"merkez\":%s,\"kutu\":%s,\"cagri\":%d,\"bekleyen\":%d,"
               "\"yayin_ms\":%llu}",
               d->id, o.eslesti ? "true" : "false", o.merkez ? "true" : "false", o.kutu_var ? "true" : "false", o.acik,
               o.bekleyen, static_cast<unsigned long long>(d->hava_ms));
    }
    s += b;
  }
  return s + "]}";
}

// "kes 2" gibi bir komut; anlaşılmazsa false
bool komut(const std::string& k, double deger) {
  if (k == "cik") return dur = 1, true;
  if (k == "kayip") return hava->kayip = std::min(1.0, std::max(0.0, deger)), true;
  int i = bul(static_cast<int>(deger));
  if (i < 0) return false;
  Dugum& d = *hava->d[i];
  if (k == "kes") {
    if (d.c) hava->kes(d), pty_kapat(i);
  } else if (k == "ver") {
    if (!d.c) pty_ac(i), hava->ac(d);
  } else if (k == "dugme") {
    if (d.c) d.c->dugme();
  } else {
    return false;
  }
  return true;
}

void yanitla(int fd, int kod, const char* tur, const std::string& govde, const char* ek = "") {
  const char* ad = kod == 200 ? "OK" : kod == 201 ? "Created" : kod == 302 ? "Found" : "Error";
  std::ostringstream o;
  o << "HTTP/1.1 " << kod << ' ' << ad << "\r\nContent-Type: " << tur << "; charset=utf-8\r\nContent-Length: " << govde.size()
    << "\r\nCache-Control: no-store\r\nConnection: close\r\n" << ek << "\r\n" << govde;
  std::string s = o.str();
  for (size_t n = 0; n < s.size();) {
    ssize_t w = write(fd, s.data() + n, s.size() - n);
    if (w <= 0) {
      pollfd p{fd, POLLOUT, 0};
      if (poll(&p, 1, 1000) <= 0) return;
      continue;
    }
    n += static_cast<size_t>(w);
  }
}

// İstek tamamsa yanıtlar ve true döner
bool isle(Baglanti& b) {
  size_t son = b.gelen.find("\r\n\r\n");
  if (son == std::string::npos) return b.gelen.size() > 8192;
  std::istringstream bas(b.gelen.substr(0, son));
  std::string yontem, yol, satir;
  bas >> yontem >> yol;
  std::getline(bas, satir);
  size_t boy = 0;
  std::string telefon;
  while (std::getline(bas, satir)) {
    size_t i = satir.find(':');
    if (i == std::string::npos) continue;
    std::string ad = satir.substr(0, i), v = satir.substr(i + 1);
    for (auto& c : ad) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    v.erase(0, v.find_first_not_of(" \t"));
    while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
    if (ad == "content-length") boy = strtoul(v.c_str(), nullptr, 10);
    if (ad == "x-telefon") telefon = v;
  }
  if (boy > 8192) return true;
  if (b.gelen.size() < son + 4 + boy) return false;
  std::string govde = b.gelen.substr(son + 4, boy), y = yol.substr(0, yol.find('?'));

  if (y.rfind("/_sim/", 0) == 0) {
    size_t q = yol.find('=');
    std::string k = y.substr(6);
    if (k == "durum")
      yanitla(b.fd, 200, "application/json", durum_json());
    else if (komut(k, q == std::string::npos ? -1 : atof(yol.c_str() + q + 1)))
      yanitla(b.fd, 200, "application/json", "{}");
    else
      yanitla(b.fd, 404, "text/plain", "bilinmeyen komut\n");
    return true;
  }
  Dugum& d = *hava->d[b.dugum];
  if (!d.c) return true;  // elektrik yok: yanıt yok
  if (y == "/" || y == "/index.html") {
    std::ifstream f(sayfa, std::ios::binary);
    std::ostringstream o;
    o << f.rdbuf();
    if (f)
      yanitla(b.fd, 200, "text/html", o.str());
    else
      yanitla(b.fd, 404, "text/plain", "sayfa bulunamadi: " + sayfa + "\n");
  } else if (y.rfind("/api/", 0) == 0) {
    // Telefonun MAC'i yerine X-Telefon başlığının özeti
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : telefon) h = (h ^ c) * 1099511628211ull;
    fener::Mac mac{{2, 0, 0, 0, 0, 0xFE}};
    if (!telefon.empty())
      for (int i = 1; i < 6; i++) mac.b[i] = static_cast<uint8_t>(h >> (8 * i));
    fener::Yanit r = d.c->http(yontem, yol, govde, mac);
    yanitla(b.fd, r.kod, "application/json", r.json);
  } else {
    yanitla(b.fd, 302, "text/plain", "", "Location: /\r\n");
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  int sayi = 3, taban = 9000;
  double kayip = 0, hiz = 1;
  std::string anahtar = "000102030405060708090a0b0c0d0e0f", ag = "hat", ikili = argv[0];
  bool bos = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    const char* v = i + 1 < argc ? argv[i + 1] : nullptr;
    if (a == "--sayi" && v) sayi = atoi(argv[++i]);
    else if (a == "--port" && v) taban = atoi(argv[++i]);
    else if (a == "--kayip" && v) kayip = atof(argv[++i]);
    else if (a == "--hiz" && v) hiz = atof(argv[++i]);
    else if (a == "--ag" && v) ag = argv[++i];
    else if (a == "--anahtar" && v) anahtar = argv[++i];
    else if (a == "--sayfa" && v) sayfa = argv[++i];
    else if (a == "--bos") bos = true;
    else if (a == "-v") ayrintili = true;
    else if (a[0] != '-' && klasor.empty()) klasor = a;
    else klasor.clear(), i = argc;
  }
  if (klasor.empty() || sayi < 1 || sayi > 64 || hiz <= 0 || hiz > 1000 || anahtar.size() != 32) {
    fprintf(stderr,
            "kullanım: fener-canli <klasör> [--sayi N] [--port 9000] [--kayip 0.1] [--hiz 1] [--ag hat|tam]\n"
            "          [--anahtar 32hex] [--bos] [--sayfa index.html] [-v]\n");
    return 2;
  }
  if (sayfa.empty()) sayfa = SAYFA_YOLU;
  mkdir(klasor.c_str(), 0700);
  signal(SIGPIPE, SIG_IGN);
  signal(SIGINT, [](int) { dur = 1; });
  signal(SIGTERM, [](int) { dur = 1; });
  setvbuf(stdout, nullptr, _IOLBF, 0);

  Hava h(static_cast<uint32_t>(gercek_ms()));
  hava = &h;
  h.kayip = kayip;
  if (ag == "tam") h.rssi = [](int, int) { return -90.0; };
  if (ayrintili)
    h.dinle = [&](int src, const Paket& p) {
      printf("[telsiz] %llu ms fener %d -> %zu bayt tip %d ttl %d\n", static_cast<unsigned long long>(h.t), h.d[src]->id,
             p.size(), p[8], p[1]);
    };
  portlar.resize(sayi);
  for (int i = 0; i < sayi; i++) {
    Dugum& d = h.ekle(i + 1);
    h.ac(d);
    if (!bos) h.ayarla(d, "Fener " + std::to_string(i + 1), anahtar.c_str());
    d.usb = [i](const std::string& s) { usb_yaz(i, s); };
    pty_ac(i);
    Port& p = portlar[i];
    p.dinle = socket(AF_INET, SOCK_STREAM, 0);
    int bir = 1;
    setsockopt(p.dinle, SOL_SOCKET, SO_REUSEADDR, &bir, sizeof bir);
    sockaddr_in adr{};
    adr.sin_family = AF_INET;
    adr.sin_port = htons(static_cast<uint16_t>(taban + i + 1));
    adr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(p.dinle, reinterpret_cast<sockaddr*>(&adr), sizeof adr) || listen(p.dinle, 64)) return perror("port"), 1;
    printf("fener %d: http://127.0.0.1:%d/  usb %s\n", i + 1, taban + i + 1, p.yol.c_str());
  }
  printf("hazir\n");

  std::vector<Baglanti> baglantilar;
  std::string girdi;
  bool girdi_acik = true;
  uint64_t bas = gercek_ms();
  while (!dur) {
    std::vector<pollfd> f;
    f.push_back({girdi_acik ? 0 : -1, POLLIN, 0});
    for (auto& p : portlar) f.push_back({p.dinle, POLLIN, 0}), f.push_back({p.ana, POLLIN, 0});
    for (auto& b : baglantilar) f.push_back({b.fd, POLLIN, 0});
    poll(f.data(), f.size(), 10);
    uint64_t simdi = gercek_ms();

    // sanal saati yetiştir (50 ms'lik adımlarla)
    uint64_t hedef = static_cast<uint64_t>(static_cast<double>(simdi - bas) * hiz);
    while (h.t < hedef) h.adim(std::min<uint64_t>(50, hedef - h.t));

    if (f[0].revents) {
      char c[256];
      ssize_t n = read(0, c, sizeof c);
      if (n <= 0) girdi_acik = false;
      else girdi.append(c, static_cast<size_t>(n));
      for (size_t i; (i = girdi.find('\n')) != std::string::npos; girdi.erase(0, i + 1)) {
        std::istringstream s(girdi.substr(0, i));
        std::string k;
        double v = -1;
        s >> k >> v;
        if (k == "durum") printf("%s\n", durum_json().c_str());
        else if (!k.empty()) printf("%s\n", komut(k, v) ? "tamam" : "bilinmeyen komut");
      }
    }
    for (int i = 0; i < sayi; i++) {
      Port& p = portlar[i];
      Dugum& d = *h.d[i];
      if (f[1 + 2 * i].revents & POLLIN) {
        int fd = accept(p.dinle, nullptr, nullptr);
        if (fd >= 0) fcntl(fd, F_SETFL, O_NONBLOCK), baglantilar.push_back({fd, i, simdi, ""});
      }
      if (p.ana >= 0 && (f[2 + 2 * i].revents & POLLIN)) {
        char c[1024];
        ssize_t n = read(p.ana, c, sizeof c);
        for (ssize_t k = 0; k < n && d.c; k++) {
          if (c[k] != '\n' && c[k] != '\r') {
            if (p.satir.size() <= 1024) p.satir += c[k];
            continue;
          }
          if (p.satir.empty()) continue;
          if (ayrintili) printf("[usb%d <] %s\n", d.id, p.satir.c_str());
          if (J(p.satir).metin("k") == "merkez") p.merkez_son = simdi;
          d.c->seri_satir(p.satir);
          p.satir.clear();
        }
      }
      // hızlandırılmış saatte kutunun 30 sn'lik "merkez"i seyrek kalır: gerçek 90 sn boyunca tazele
      if (hiz > 1 && d.c && p.merkez_son && simdi - p.merkez_son < 90000 && h.t - p.merkez_enjekte >= 30000) {
        d.c->seri_satir("{\"k\":\"merkez\"}");
        p.merkez_enjekte = h.t;
      }
    }
    for (size_t i = 0; i < baglantilar.size();) {
      Baglanti& b = baglantilar[i];
      char c[2048];
      ssize_t n = read(b.fd, c, sizeof c);
      bool bitti = n == 0 || simdi - b.bas > 5000;
      if (n > 0) b.gelen.append(c, static_cast<size_t>(n)), bitti = isle(b);
      if (bitti) {
        close(b.fd);
        baglantilar.erase(baglantilar.begin() + static_cast<long>(i));
      } else {
        i++;
      }
    }
  }
  for (int i = 0; i < sayi; i++) pty_kapat(i);
  return 0;
}
