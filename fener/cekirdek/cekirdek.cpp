// Açılış ve ana döngü. / Boot and main loop.
#include "ic.h"

namespace fener {

Cekirdek::Cekirdek(Ortam& o) : ic(new Ic(o)) {}
Cekirdek::~Cekirdek() = default;

void Cekirdek::basla() {
  Motor& c = *ic;
  if (c.basladi) return;
  c.yukle();
  uint64_t t = c.simdi();
  c.kova_t = c.saat_yazim = c.kirli_deneme = t;
  c.dakika_no = t / 60000;
  // Açılış sayacı kullanılmadan önce artırılıp diske yazılır: nonce asla yinelenmez
  if (c.sayac.acilis < 0xFFFF) c.sayac.acilis++;
  bool yazildi = c.sayac_yaz();
  c.radyo_tamam = yazildi && c.sayac.acilis < 0xFFFF;
  // Elektrik herkese aynı anda gelebilir: açık çağrılar ve nabız rastgele gecikmeyle
  for (auto& x : c.cagri)
    if (x.dolu && !x.d.onayli) x.deneme = 1, x.vade = t + c.arasi(1000, 8000);
  c.nabiz_vade = t + c.arasi(20000, 60000);
  c.basladi = true;
  c.selam();
}

void Cekirdek::adim() {
  Motor& c = *ic;
  if (!c.basladi) return;
  uint64_t t = c.simdi();
  if (c.merkez && t >= c.merkez_bitis) c.merkez_birak();
  c.kalici_adim();
  if (c.merkez) {  // kendi çağrılarımız ve nabzımız USB'den; her adımda en çok bir satır
    for (auto& x : c.cagri) {
      if (!x.dolu || x.d.onayli || x.vade > t) continue;
      c.seri_cagri(c.ayar.id, c.yerel_cagri(x), 0, -1);
      x.seri_surum = x.d.surum;
      if (x.deneme < 200) x.deneme++;
      x.vade = t + c.geri_cekilme(static_cast<uint8_t>(x.deneme - 1));
      break;
    }
    if (t >= c.nabiz_vade) {
      c.seri_nabiz(c.ayar.id, c.yerel_nabiz(), 0, -1);
      c.nabiz_vade = t + c.arasi(720000, 1080000);
    }
  }
  c.ag_adim();
}

}  // namespace fener
