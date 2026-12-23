# HAS Fener kutu servisinin testleri: seri port yerine pty / box service tests, a pty stands in for the port
# Kullanım / usage:  python3 -m unittest discover -s tests -v
import csv
import http.client
import io
import json
import os
import re
import select
import signal
import socket
import sqlite3
import subprocess
import sys
import tempfile
import termios
import threading
import time
import tty
import unittest
from contextlib import closing
from unittest import mock

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BETIK = os.path.join(KOK, "fener", "kutu", "fener.py")
sys.path.insert(0, os.path.dirname(BETIK))
import fener  # noqa: E402

PARMAK = "abcd1234"


def bekle(kosul, sure=8.0, mesaj="koşul gerçekleşmedi"):
    bitis = time.monotonic() + sure
    while time.monotonic() < bitis:
        sonuc = kosul()
        if sonuc:
            return sonuc
        time.sleep(0.02)
    raise AssertionError(mesaj)


class SahteFener:
    """pty'nin öbür ucundaki fener / the fener at the other end of a pty."""

    def __init__(self, yol, kimlik=9, eslesti=True, parmak=PARMAK, otomatik=True, ayar_yanit=True):
        self.yol, self.kimlik, self.eslesti, self.parmak = yol, kimlik, eslesti, parmak
        self.otomatik, self.ayar_yanit = otomatik, ayar_yanit
        self.gelen, self.kilit = [], threading.Lock()
        self.ana = None
        self.dur = False
        self.tak()
        self.is_parcasi = threading.Thread(target=self._oku, daemon=True)
        self.is_parcasi.start()

    def tak(self):
        ana, self.kole = os.openpty()
        tty.setraw(self.kole)
        os.symlink(os.ttyname(self.kole), self.yol + ".yeni")
        os.replace(self.yol + ".yeni", self.yol)
        self.ana = ana

    def cikar(self):
        """Kablo çekildi / cable pulled."""
        with self.kilit:
            os.unlink(self.yol)
            os.close(self.ana)
            os.close(self.kole)
            self.ana = None

    def kapat(self):
        self.dur = True
        self.is_parcasi.join(3)
        if self.ana is not None:
            self.cikar()

    def selam(self):
        return {"k": "selam", "id": self.kimlik, "ad": "Merkez", "surum": 1,
                "eslesti": self.eslesti, "parmak": self.parmak}

    def ham(self, veri):
        with self.kilit:
            os.write(self.ana, veri)

    def yolla(self, nesne):
        self.ham((json.dumps(nesne, ensure_ascii=False) + "\n").encode())

    def cagri(self, f=7, no=1, **d):
        self.yolla({"k": "cagri", "f": f, "no": no, "tur": 1, "kisi": 2, "iptal": False, "yas": 0,
                    "ad": "Ayşe", "not": "3. kat", "rssi": -101, "atlama": 2, **d})

    def _oku(self):
        tampon = b""
        while not self.dur:
            with self.kilit:
                hazir = self.ana is not None and select.select([self.ana], [], [], 0)[0]
                try:
                    parca = os.read(self.ana, 4096) if hazir else b""
                except OSError:
                    parca = b""
            if not parca:
                time.sleep(0.01)
                continue
            *satirlar, tampon = (tampon + parca).split(b"\n")
            for satir in satirlar:
                assert len(satir) < 512, "satır sözleşmeden uzun / line too long"
                nesne = json.loads(satir)
                self.gelen.append(nesne)
                self._yanitla(nesne)

    def _yanitla(self, n):
        if n["k"] == "kim" and self.otomatik:
            self.yolla(self.selam())
        elif n["k"] == "ayar" and self.ayar_yanit:
            self.kimlik, self.eslesti = n["id"], True
            self.parmak = "f" + n["anahtar"][:7]
            self.yolla({"k": "ayarlandi", "id": n["id"]})

    def bulunan(self, k, bas=0, **alanlar):
        return [n for n in self.gelen[bas:] if n["k"] == k and all(n.get(a) == d for a, d in alanlar.items())]

    def bekle(self, k, bas=0, sure=8.0, **alanlar):
        return bekle(lambda: self.bulunan(k, bas, **alanlar), sure,
                     "gelmedi / never arrived: %s %s; gelen: %s" % (k, alanlar, self.gelen[bas:]))[0]


class Temel(unittest.TestCase):
    """Servis test sürecinde çalışır, süreler kısaltılır / in-process service with short timers."""

    def setUp(self):
        gecici = tempfile.TemporaryDirectory()
        self.addCleanup(gecici.cleanup)
        self.klasor = gecici.name
        self.db = os.path.join(self.klasor, "fener.db")
        self.port_yolu = os.path.join(self.klasor, "port")
        self.yama("ARAMA_ARASI", 0.3)
        self.yama("YAZMA_ARASI", 0.005)
        self.sunucu = None
        self.cerez = None

    def yama(self, ad, deger):
        p = mock.patch.object(fener, ad, deger)
        p.start()
        self.addCleanup(p.stop)

    def fener_tak(self, **k):
        f = SahteFener(self.port_yolu, **k)
        self.addCleanup(f.kapat)
        return f

    def baslat(self):
        depo = fener.Depo(self.db)
        with depo.islem() as db:
            depo.ayar_yaz(db, "parmak", PARMAK)
        self.sunucu = fener.Sunucu(depo, self.port_yolu)
        threading.Thread(target=self.sunucu.serve_forever, args=(0.02,), daemon=True).start()
        self.addCleanup(self.durdur, self.sunucu)
        return self.sunucu

    def durdur(self, sunucu=None):
        sunucu = sunucu or self.sunucu
        if getattr(sunucu, "kapali", False):
            return
        sunucu.kapali = True
        sunucu.shutdown()
        sunucu.server_close()
        sunucu.depo.db.close()

    def kur(self, **k):
        """Fener takılı, servis açık, bağlantı kurulmuş / plugged, started and linked."""
        f = self.fener_tak(**k)
        self.baslat()
        bekle(self.sunucu.seri.bagli, mesaj="bağlantı kurulamadı")
        return f

    def istek(self, yontem, yol, veri=None, ip="10.0.0.1", cerez=True, basliklar=None, govde=None):
        c = http.client.HTTPConnection("127.0.0.1", self.sunucu.server_address[1], timeout=10)
        h = {"X-Real-IP": ip, **(basliklar or {})}
        if cerez and self.cerez:
            h["Cookie"] = self.cerez
        if veri is not None:
            govde = json.dumps(veri).encode()
            h.setdefault("Content-Type", "application/json")
        c.request(yontem, "/fener/api/" + yol, govde, h)
        r = c.getresponse()
        ham = r.read()
        c.close()
        tur = r.headers.get("Content-Type", "")
        return r.status, json.loads(ham) if "json" in tur else ham.decode("utf-8"), r.headers

    def giris(self):
        pin = fener.pin_uret(self.sunucu.depo)
        kod, _, basliklar = self.istek("POST", "giris", {"pin": pin, "ad": "Deniz"})
        self.assertEqual(kod, 200)
        self.cerez = basliklar["Set-Cookie"].split(";")[0]
        return pin

    def masa(self):
        kod, veri, _ = self.istek("GET", "masa")
        self.assertEqual(kod, 200)
        return veri

    def cagri(self, f=7, no=1):
        return next((c for c in self.masa()["cagrilar"] if (c["f"], c["no"]) == (f, no)), None)

    def asama(self, asama, f=7, no=1, mesaj=""):
        return self.istek("POST", "asama", {"f": f, "no": no, "asama": asama, "mesaj": mesaj})[:2]


class Cagrilar(Temel):
    def test_yanit_ancak_diske_yazildiktan_sonra(self):
        f = self.kur()
        f.cagri(yas=120)
        d = f.bekle("durum", f=7, no=1)
        self.assertEqual((d["asama"], d["mesaj"]), (1, ""))
        # Başka bağlantı görüyorsa işlem tamamlanmıştır / visible to another connection = committed
        with closing(sqlite3.connect(self.db)) as db:
            ilk, not_ = db.execute("SELECT ilk, nott FROM cagri WHERE f=7 AND no=1").fetchone()
        self.assertEqual(not_, "3. kat")
        self.assertAlmostEqual(ilk, time.time() - 120, delta=5)
        self.assertEqual(self.sunucu.depo.oku("PRAGMA synchronous")[0][0], 2)  # FULL

    def test_her_tekrar_yanitlanir_son_gelen_gecerli(self):
        f = self.kur()
        self.giris()
        f.cagri()
        f.bekle("durum", no=1)
        ilk = self.cagri()["ilk"]
        self.assertEqual(self.asama(2, mesaj="Duyduk")[0], 200)
        bekle(lambda: f.bulunan("durum", asama=2))
        bas = len(f.gelen)
        f.cagri(kisi=5, yas=900, **{"not": "bacağım sıkıştı"})
        self.assertEqual(f.bekle("durum", bas)["asama"], 2)
        c = self.cagri()
        self.assertEqual((c["kisi"], c["not"], c["asama"], c["mesaj"], c["ilk"]),
                         (5, "bacağım sıkıştı", 2, "Duyduk", ilk))
        self.assertTrue(c["degisti"])
        bas = len(f.gelen)
        f.cagri(kisi=5, **{"not": "bacağım sıkıştı"})
        f.bekle("durum", bas, asama=2)
        self.assertEqual(len(self.masa()["cagrilar"]), 1)

    def test_kayit_yazilamazsa_yanit_yok(self):
        f = self.kur()
        self.giris()
        with closing(sqlite3.connect(self.db)) as db:
            db.execute("CREATE TRIGGER bozuk BEFORE INSERT ON cagri BEGIN SELECT RAISE(ABORT,'disk'); END")
            db.commit()
            with mock.patch("sys.stderr", io.StringIO()):
                f.cagri()
                bekle(lambda: self.sunucu.seri.kayit_hatasi)
                time.sleep(0.3)
            self.assertEqual(f.bulunan("durum"), [])
            m = self.masa()
            self.assertFalse(m["seri"])
            self.assertIn("YAZAMIYOR", m["uyari"])
            db.execute("DROP TRIGGER bozuk")
            db.commit()
        f.cagri()  # fener tekrarlar / the fener repeats
        f.bekle("durum", no=1, asama=1)
        self.assertTrue(self.masa()["seri"])

    def test_iptal_cagriyi_gizlemez(self):
        f = self.kur()
        self.giris()
        f.cagri()
        f.bekle("durum")
        bas = len(f.gelen)
        f.cagri(iptal=True)
        f.bekle("durum", bas, asama=1)
        c = self.cagri()
        self.assertEqual((c["iptal"], c["asama"], c["yeni"]), (True, 1, False))

    def test_kapatildiktan_sonra_yeni_bilgi_yine_one_cikar(self):
        f = self.kur()
        self.giris()
        f.cagri()
        f.bekle("durum")
        self.assertEqual(self.asama(4)[0], 200)
        f.cagri()  # aynı içerik: kapalı kalır / same content stays closed
        f.cagri(iptal=True)
        bekle(lambda: self.cagri()["iptal"])
        self.assertFalse(self.cagri()["yeni"])
        f.cagri(kisi=4)
        bekle(lambda: self.cagri()["yeni"])
        self.assertEqual(self.cagri()["asama"], 4)
        self.assertEqual(self.asama(4)[0], 200)  # insan gördü / a human acknowledged
        self.assertFalse(self.cagri()["yeni"])

    def test_saat_sicramasi_cagri_dusurmez(self):
        f = self.kur()
        self.giris()
        f.cagri(no=1)
        f.bekle("durum", no=1)
        ilk = self.cagri()["ilk"]
        with mock.patch.object(fener.time, "time", return_value=1000.0):  # Pi 1970'e döndü
            f.cagri(no=1, kisi=3)
            f.cagri(no=2, yas=50)
            f.bekle("durum", no=2)
            self.assertEqual(self.cagri(no=1)["kisi"], 3)
            self.assertEqual(self.cagri(no=1)["ilk"], ilk)
            self.assertEqual(self.cagri(no=2)["ilk"], 950)
            self.assertLess(next(x for x in self.masa()["fenerler"] if x["id"] == 7)["sessiz"], 5)
        self.assertEqual(len(self.masa()["cagrilar"]), 2)

    def test_tuhaf_alanlar_cagriyi_attirmaz(self):
        f = self.kur()
        self.giris()
        f.ham(json.dumps({"k": "cagri", "f": 40000, "no": 3, "tur": 99, "kisi": "x", "yas": -5,
                          "ad": "A\u202eli\x07\ud800", "not": None}).encode() + b"\n")
        f.bekle("durum", f=40000, no=3, asama=1)
        c = self.cagri(40000, 3)
        self.assertEqual((c["tur"], c["kisi"], c["ad"], c["not"], c["fener"]),
                         (99, 0, "Ali", "", "Kayıtsız fener 40000"))


class Hat(Temel):
    def test_port_ayarlari(self):
        f = self.kur()
        iflag, oflag, cflag, lflag, ispeed, ospeed, _ = termios.tcgetattr(f.kole)
        self.assertEqual((ispeed, ospeed), (termios.B115200, termios.B115200))
        self.assertFalse(cflag & termios.HUPCL)
        self.assertTrue(cflag & termios.CLOCAL)
        self.assertEqual(cflag & termios.CSIZE, termios.CS8)
        self.assertFalse(lflag & (termios.ECHO | termios.ICANON))
        self.assertFalse(oflag & termios.OPOST)
        f.bekle("kim")
        f.bekle("merkez")

    def test_duzenli_kim_ve_merkez(self):
        self.yama("KIM_ARASI", 0.3)
        f = self.kur()
        bekle(lambda: len(f.bulunan("kim")) >= 4 and len(f.bulunan("merkez")) >= 4)

    def test_copluk_ve_yarim_satirlar(self):
        f = self.kur()
        f.ham(b"\x00\xff\xfe rst:0x1 (POWERON)\r\nI (123) wifi: {not json}\n{bozuk\n[1,2]\n{\"k\":5}\n")
        f.ham(b"{\"k\":\"cagri\",\"f\":\"7\",\"no\":1}\n{\"k\":\"cagri\",\"f\":7,\"no\":0}\n")
        f.ham(b"{\"k\":\"cagri\",\"f\":1e999}\n{\"k\":" + b"[" * 900 + b"\n{\"k\":" + b"9" * 900 + b"\n")
        f.ham(b"x" * 5000)
        time.sleep(0.1)
        f.ham(b"{\"k\":\"cagri\",\"f\":7,\"no\":9}\n")  # uzun satırın kuyruğu / tail of the long line
        f.ham(b"{\"k\":\"cagri\",\"f\":7,")
        time.sleep(0.1)
        f.ham(b"\"no\":2,\"tur\":2,\"ad\":\"\xff\"}\r\n")
        f.bekle("durum", no=2)
        self.assertEqual([tuple(s) for s in self.sunucu.depo.oku("SELECT f, no FROM cagri")], [(7, 2)])

    def test_kablo_cikip_takilinca(self):
        f = self.kur()
        self.giris()
        f.cagri(no=1)
        f.cagri(no=2)
        f.bekle("durum", no=2)
        f.yolla({"k": "onay", "f": 7, "no": 2, "asama": 1})
        bekle(lambda: self.cagri(no=2)["onay"] == 1)
        f.cikar()
        bekle(lambda: not self.masa()["seri"])
        self.assertIn("bağlı değil", self.masa()["uyari"])
        self.assertEqual(self.asama(3, no=1, mesaj="15 dakikaya oradayız")[0], 200)  # kablo yokken
        bas = len(f.gelen)
        f.tak()
        d = f.bekle("durum", bas, no=1, asama=3)
        self.assertEqual(d["mesaj"], "15 dakikaya oradayız")
        time.sleep(0.2)
        self.assertEqual(f.bulunan("durum", bas, no=2), [])  # onaylanmış tekrar edilmez
        self.assertTrue(self.masa()["seri"])

    def test_fener_yeniden_baslayinca_onaysizlar_tekrar(self):
        f = self.kur()
        self.giris()
        f.cagri()
        f.bekle("durum")
        self.asama(2)
        bekle(lambda: f.bulunan("durum", asama=2))
        time.sleep(0.5)  # son "kim"in üstünden zaman geçsin / well after our last kim
        bas = len(f.gelen)
        f.yolla(f.selam())  # sorulmadan selam = yeniden başladı
        f.bekle("durum", bas, asama=2)
        f.yolla({"k": "nabiz", "f": 9, "pil": 0, "dk": 500, "atlama": -1})
        bas = len(f.gelen)
        f.yolla({"k": "nabiz", "f": 9, "pil": 0, "dk": 1, "atlama": -1})
        f.bekle("durum", bas, asama=2)

    def test_yanlis_ya_da_eslesmemis_merkez(self):
        for d, soz in ((dict(parmak="00000000"), "başka bir ağa"), (dict(eslesti=False), "eşleşmemiş")):
            with self.subTest(soz):
                f = self.fener_tak(**d)
                self.baslat()
                self.giris()
                bekle(lambda: soz in self.masa()["uyari"])
                self.assertFalse(self.masa()["seri"])
                self.durdur()
                f.kapat()

    def test_yanit_vermeyen_port_bagli_sayilmaz(self):
        self.fener_tak(otomatik=False)
        self.baslat()
        self.giris()
        time.sleep(0.3)
        self.assertFalse(self.masa()["seri"])

    def test_port_yokken_servis_calisir(self):
        self.baslat()
        self.giris()
        self.assertFalse(self.masa()["seri"])
        f = self.fener_tak()  # sonradan takıldı / plugged in later
        bekle(self.sunucu.seri.bagli)
        f.cagri()
        f.bekle("durum")


class Pano(Temel):
    def test_asama_yalniz_ileri(self):
        f = self.kur()
        self.giris()
        f.cagri()
        f.bekle("durum")
        self.assertEqual(self.asama(3, mesaj="Geliyoruz")[0], 200)
        kod, veri = self.asama(2)
        self.assertEqual(kod, 409)
        self.assertIn("Ekip yola çıktı", veri["hata"])
        self.assertEqual(self.asama(1)[0], 400)
        self.assertEqual(self.asama(5)[0], 400)
        self.assertEqual(self.asama(3, no=99)[0], 404)
        self.assertEqual(self.asama(4, mesaj="ş" * 31)[0], 400)  # 62 bayt
        self.assertEqual(self.asama(3, mesaj="")[0], 200)
        self.assertEqual(self.cagri()["mesaj"], "Geliyoruz")  # boş mesaj silmez
        log = self.sunucu.depo.oku("SELECT asama, metin, kim, zaman FROM gunluk WHERE olay='asama'")
        self.assertEqual([tuple(s)[:3] for s in log], [(3, "Geliyoruz", "Deniz")])
        self.assertAlmostEqual(log[0]["zaman"], time.time(), delta=5)

    def test_onay_ve_mesaj_degisikligi(self):
        f = self.kur()
        self.giris()
        f.cagri()
        f.bekle("durum")
        onay = lambda a: f.yolla({"k": "onay", "f": 7, "no": 1, "asama": a})
        self.asama(3, mesaj="bir")
        self.assertEqual(self.cagri()["onay"], 0)
        onay(1)
        bekle(lambda: self.cagri()["onay"] == 1)
        onay(4)  # kutunun aşamasını aşamaz / never beyond the box's stage
        bekle(lambda: self.cagri()["onay"] == 3)
        # Onaylanmış mesaj değişirse yeni onay beklenir ve güvenilirdir
        self.asama(3, mesaj="iki")
        c = self.cagri()
        self.assertEqual((c["onay"], c["belirsiz"]), (2, False))
        f.bekle("durum", mesaj="iki")
        onay(3)
        bekle(lambda: self.cagri()["onay"] == 3)
        # Onaylanmamışken değişirse hangi mesajın onaylandığı bilinemez
        self.asama(3, mesaj="üç")
        self.asama(3, mesaj="dört")
        self.assertTrue(self.cagri()["belirsiz"])
        onay(3)
        bekle(lambda: self.cagri()["onay"] == 3)
        self.assertTrue(self.cagri()["belirsiz"])
        self.asama(4)
        c = self.cagri()
        self.assertEqual((c["onay"], c["belirsiz"]), (3, False))

    def test_cok_onaysiz_sirayla_tekrar_edilir(self):
        self.yama("TEKRAR_SINIRI", 3)
        f = self.kur()
        self.giris()
        for no in range(1, 8):
            f.cagri(no=no, tur=6 if no < 7 else 1)
        f.bekle("durum", no=7)
        self.asama(2, no=5)
        bekle(lambda: f.bulunan("durum", no=5, asama=2))
        time.sleep(0.5)
        gorulen = set()
        for tur in range(3):
            bas = len(f.gelen)
            f.yolla(f.selam())  # yeniden başladı / rebooted
            bekle(lambda: len(f.bulunan("durum", bas)) >= 3)
            time.sleep(0.1)
            sira = [d["no"] for d in f.bulunan("durum", bas)]
            self.assertEqual(len(sira), 3)
            if not tur:  # önce ekibin verdiği aşama, sonra enkaz
                self.assertEqual(sira[:2], [5, 7])
            gorulen.update(sira)
        self.assertEqual(gorulen, set(range(1, 8)))

    def test_fener_listesi(self):
        f = self.kur()
        self.giris()
        f.yolla({"k": "nabiz", "f": 7, "pil": 3400, "dk": 120, "bekleyen": 2, "telefon": 3, "duyuru": 0,
                 "rssi": -90, "atlama": 1, "surum": 1})
        bul = lambda: next((x for x in self.masa()["fenerler"] if x["id"] == 7), None)
        x = bekle(lambda: bul() and bul()["pil"] and bul())
        self.assertEqual((x["pil"], x["bekleyen"], x["telefon"]), (3400, 2, 3))
        self.assertLess(x["sessiz"], 5)
        self.assertIn(9, [x["id"] for x in self.masa()["fenerler"]])  # merkez selam ile

    def test_duyuru(self):
        f = self.kur()
        self.giris()
        kod, veri, _ = self.istek("POST", "duyuru", {"metin": "Okulda su dağıtılıyor"})
        self.assertEqual((kod, veri["no"]), (200, 1))
        f.bekle("duyuru", no=1, metin="Okulda su dağıtılıyor")
        self.assertEqual(self.istek("POST", "duyuru", {"metin": "ğ" * 61})[0], 400)
        self.durdur()
        bas = len(f.gelen)
        self.baslat()
        f.bekle("duyuru", bas, no=1)
        self.istek("POST", "duyuru", {"metin": ""})
        f.bekle("duyuru", no=2, metin="")
        # Fenerde daha yeni numara varsa (kutu kaydı sıfırlanmış) öne geçilir
        self.istek("POST", "duyuru", {"metin": "yeni"})
        f.yolla({"k": "nabiz", "f": 7, "dk": 1, "duyuru": 500, "atlama": 1})
        f.bekle("duyuru", no=501, metin="yeni")
        self.assertEqual(self.masa()["duyuru"], {"no": 501, "metin": "yeni"})

    def test_siralama_ve_kapalilar(self):
        self.yama("KAPALI_SINIRI", 2)
        f = self.kur()
        self.giris()
        for no in range(1, 6):
            f.cagri(no=no, tur=6)
        f.bekle("durum", no=5)
        for no in range(1, 5):
            self.asama(4, no=no)
        self.assertEqual(sum(c["asama"] == 4 for c in self.masa()["cagrilar"]), 2)
        self.assertEqual(sum(c["asama"] == 1 for c in self.masa()["cagrilar"]), 1)
        self.assertEqual(len(self.csv()), 6)  # CSV hepsini verir / CSV has them all

    def csv(self):
        kod, metin, basliklar = self.istek("GET", "cagrilar.csv")
        self.assertEqual(kod, 200)
        self.assertIn("attachment", basliklar["Content-Disposition"])
        self.assertTrue(metin.startswith("\ufeff"))
        return list(csv.reader(io.StringIO(metin[1:]), delimiter=";"))

    def test_csv_formul_calismaz(self):
        f = self.kur()
        self.giris()
        f.cagri(ad='=HYPERLINK("x")', **{"not": "  @SUM(1)"})
        f.cagri(no=2, ad="+1", **{"not": "-2;=3"})
        f.bekle("durum", no=2)
        self.asama(2, mesaj="=1+1")
        satirlar = self.csv()
        ad, not_, mesaj = (satirlar[0].index(x) for x in ("Ad", "Not", "Mesaj"))
        self.assertEqual(satirlar[1][ad], "'=HYPERLINK(\"x\")")
        self.assertEqual(satirlar[1][not_], "'@SUM(1)")
        self.assertEqual(satirlar[1][mesaj], "'=1+1")
        self.assertEqual((satirlar[2][ad], satirlar[2][not_]), ("'+1", "'-2;=3"))
        for satir in satirlar[1:]:
            self.assertFalse([h for h in satir if h[:1] in "=+-@" and h])
        self.assertEqual(satirlar[1][satirlar[0].index("Gören")], "Deniz")


class Guvenlik(Temel):
    def test_girissiz_hicbir_sey(self):
        self.baslat()
        for yontem, yol, veri in (("GET", "masa", None), ("GET", "cagrilar.csv", None),
                                  ("POST", "asama", {"f": 7, "no": 1, "asama": 2}),
                                  ("POST", "duyuru", {"metin": "x"}), ("POST", "cikis", {})):
            self.assertEqual(self.istek(yontem, yol, veri)[0], 401, yol)
        self.cerez = "fener_oturum=" + "a" * 32
        self.assertEqual(self.istek("GET", "masa")[0], 401)
        self.cerez = None
        self.assertEqual(self.istek("GET", "durum")[:2], (200, {"surum": 1}))
        self.assertEqual(self.istek("POST", "giris", {"pin": ""})[0], 401)  # PIN hiç üretilmemiş
        self.assertEqual(self.istek("GET", "yok")[0], 404)

    def test_cerez_ve_cikis(self):
        self.baslat()
        pin = fener.pin_uret(self.sunucu.depo)
        self.assertRegex(pin, r"^\d{8}$")
        _, _, h = self.istek("POST", "giris", {"pin": pin})
        for soz in ("HttpOnly", "SameSite=Strict", "Path=/fener/"):
            self.assertIn(soz, h["Set-Cookie"])
        self.cerez = h["Set-Cookie"].split(";")[0]
        with open(self.db, "rb") as d, open(self.db + "-wal", "rb") as w:
            ham = d.read() + w.read()
        self.assertNotIn(pin.encode(), ham)
        self.assertNotIn(self.cerez.split("=")[1].encode(), ham)
        self.assertEqual(self.istek("POST", "cikis", {})[0], 200)
        self.assertEqual(self.istek("GET", "masa")[0], 401)
        self.giris()
        fener.pin_uret(self.sunucu.depo)  # yeni PIN eski girişleri kapatır
        self.assertEqual(self.istek("GET", "masa")[0], 401)

    def test_pin_deneme_siniri(self):
        self.baslat()
        pin = fener.pin_uret(self.sunucu.depo)
        yanlis = "00000000" if pin != "00000000" else "11111111"
        dene = lambda p, ip: self.istek("POST", "giris", {"pin": p}, ip=ip, cerez=False)[0]
        for _ in range(7):
            self.assertEqual(dene(pin, "10.0.0.2"), 200)  # doğru giriş sayılmaz
        self.assertEqual([dene(yanlis, "10.0.0.1") for _ in range(6)], [401] * 5 + [429])
        self.assertEqual(dene(pin, "10.0.0.1"), 429)
        self.assertEqual(dene(pin, "10.0.0.2"), 200)
        for i in range(3, 8):
            for _ in range(5):
                self.assertEqual(dene(yanlis, "10.0.0.%d" % i), 401)
        self.assertEqual(dene(pin, "10.0.0.50"), 429)  # genel sınır / global limit
        self.assertEqual(dene(pin, "127.0.0.1"), 200)  # kutunun başındaki ekip
        with mock.patch.object(fener, "PENCERE", 0):
            self.assertEqual(dene(pin, "10.0.0.50"), 200)

    def test_bozuk_istekler(self):
        self.baslat()
        self.giris()
        veri = json.dumps({"metin": "x"}).encode()
        for tur in ("text/plain", "application/x-www-form-urlencoded"):
            self.assertEqual(self.istek("POST", "duyuru", govde=veri, basliklar={"Content-Type": tur})[0], 415)
        j = {"Content-Type": "application/json"}
        for govde in (b"{", b"[1]", b"\xff", b"[" * 3000):
            self.assertEqual(self.istek("POST", "asama", govde=govde, basliklar=j)[0], 400)
        self.assertEqual(self.istek("POST", "duyuru", govde=b"x" * 20000, basliklar=j)[0], 413)
        for govde in ({"f": True, "no": 1, "asama": 2}, {"f": 7, "no": 1, "asama": 2, "mesaj": 5}, {}):
            self.assertEqual(self.istek("POST", "asama", govde)[0], 400)
        self.assertEqual(self.sunucu.server_address[0], "127.0.0.1")


class KomutSatiri(unittest.TestCase):
    """Gerçek süreçler: fener.py sun ve yönetici komutları / real processes."""

    def setUp(self):
        gecici = tempfile.TemporaryDirectory()
        self.addCleanup(gecici.cleanup)
        self.klasor = gecici.name
        self.db = os.path.join(self.klasor, "fener.db")
        self.anahtar = os.path.join(self.klasor, "gizli", "anahtar")
        self.env = {**os.environ, "STATE_DIRECTORY": self.klasor, "FENER_ANAHTAR": self.anahtar}
        fener.Depo(self.db).db.close()

    def port(self, ad, **k):
        f = SahteFener(os.path.join(self.klasor, ad), **k)
        self.addCleanup(f.kapat)
        return f

    def cli(self, *a, kod=0):
        s = subprocess.run([sys.executable, "-I", "-X", "utf8", BETIK, *a], env=self.env,
                           capture_output=True, text=True, timeout=60)
        self.assertEqual(s.returncode, kod, s.stdout + s.stderr)
        return s.stdout + s.stderr

    def satirlar(self, sql):
        with closing(sqlite3.connect(self.db)) as db:
            return db.execute(sql).fetchall()

    def test_anahtar(self):
        self.cli("anahtar")
        with open(self.anahtar) as d:
            ilk = d.read()
        self.assertRegex(ilk, r"^[0-9a-f]{32}\n$")
        self.assertEqual(os.stat(self.anahtar).st_mode & 0o777, 0o600)
        self.cli("anahtar")
        with open(self.anahtar) as d:
            self.assertEqual(d.read(), ilk)  # asla üzerine yazılmaz

    def test_eslestirme(self):
        self.cli("anahtar")
        with open(self.anahtar) as d:
            anahtar = d.read().strip()
        a = self.port("a", eslesti=False, kimlik=0, parmak="")
        self.cli("ekle", "--merkez", "--port", a.yol)
        ayar = a.bulunan("ayar")[0]
        self.assertEqual(ayar, {"k": "ayar", "id": 1, "ad": "Merkez", "anahtar": anahtar})
        b = self.port("b", eslesti=False, kimlik=0, parmak="")
        self.cli("ekle", "Okul bahçesi", "41,0123,", "29.5", "--port", b.yol)
        self.assertEqual(self.satirlar("SELECT id, ad, enlem, boylam FROM fener ORDER BY id"),
                         [(1, "Merkez", None, None), (2, "Okul bahçesi", 41.0123, 29.5)])
        # Zaten bu ağdaysa numarası korunur / keeps its number
        self.cli("ekle", "Pazar yeri", "--port", b.yol)
        self.assertEqual(b.bulunan("ayar")[-1]["id"], 2)
        self.assertEqual(self.satirlar("SELECT ad, enlem FROM fener WHERE id=2"), [("Pazar yeri", 41.0123)])
        liste = self.cli("liste")
        self.assertIn("Pazar yeri", liste)
        self.assertIn("[MERKEZ]", liste)
        self.cli("sil", "2")
        self.assertNotIn("Pazar yeri", self.cli("liste"))
        self.cli("sil", "77", kod=1)
        c = self.port("c", eslesti=False, kimlik=0, parmak="")
        self.cli("ekle", "Cami", "--port", c.yol)
        self.assertEqual(c.bulunan("ayar")[0]["id"], 3)  # silinen numara yeniden verilmez

    def test_eslestirme_hatalari(self):
        a = self.port("a", eslesti=False, kimlik=0, parmak="")
        self.assertIn("anahtar", self.cli("ekle", "X", "--port", a.yol, kod=1))
        self.cli("anahtar")
        self.cli("ekle", "ğ" * 21, "--port", a.yol, kod=1)  # 42 bayt
        self.cli("ekle", "X", "100", "29", "--port", a.yol, kod=1)
        self.cli("ekle", "X", "41", "--port", a.yol, kod=2)
        self.cli("ekle", "X", kod=2)
        self.cli("ekle", "X", "--port", a.yol + "-yok", kod=1)
        # "selam" demeyen aygıta (ör. telsiz) anahtar gönderilmez
        telsiz = self.port("t", otomatik=False)
        self.assertIn("yanıt vermiyor", self.cli("ekle", "X", "--port", telsiz.yol, kod=1))
        self.assertEqual({n["k"] for n in telsiz.gelen}, {"kim"})
        # Onay gelmezse numara yine de ayrılmış kalır / the number stays reserved
        a.ayar_yanit = False
        self.cli("ekle", "Kayıp", "--port", a.yol, kod=1)
        self.assertEqual(self.satirlar("SELECT * FROM fener"), [])
        a.ayar_yanit = True
        self.cli("ekle", "Sağlam", "--port", a.yol)
        self.assertEqual(self.satirlar("SELECT id, ad FROM fener"), [(2, "Sağlam")])

    def test_pin_ve_csv(self):
        cikti = self.cli("pin", "--yoksa")
        self.assertTrue(re.search(r"^\s+\d{8}$", cikti, re.M))
        self.assertNotRegex(self.cli("pin", "--yoksa"), r"\d{8}")
        self.assertRegex(self.cli("pin"), r"\d{8}")
        self.assertIn("Fener no", self.cli("csv"))
        self.cli("yanlis", kod=2)
        os.unlink(self.db)
        self.cli("liste", kod=1)
        self.assertFalse(os.path.exists(self.db))  # komut satırı veritabanı yaratmaz

    def servis(self, port_yolu):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            http_port = s.getsockname()[1]
        p = subprocess.Popen([sys.executable, "-I", "-X", "utf8", BETIK, "sun"],
                             env={**self.env, "FENER_SERI": port_yolu, "FENER_HTTP": str(http_port)})
        self.addCleanup(p.wait)
        self.addCleanup(p.kill)

        def ayakta():
            c = http.client.HTTPConnection("127.0.0.1", http_port, timeout=1)
            try:
                c.request("GET", "/fener/api/durum")
                return c.getresponse().status == 200
            except OSError:
                return False
            finally:
                c.close()
        bekle(ayakta)
        return p

    def test_elektrik_kesintisi(self):
        """kill -9: yanıtlanan çağrı diskte, onaysız aşama ve duyuru yeniden gönderilir."""
        f = self.port("p")
        p = self.servis(f.yol)
        f.cagri()
        f.bekle("durum", asama=1, sure=15)
        p.send_signal(signal.SIGKILL)
        p.wait()
        depo = fener.Depo(self.db)
        depo.asama_yaz(7, 1, 3, "Yoldayız", "test")
        depo.duyuru_yaz("Toplanma alanı: okul", "test")
        depo.db.close()
        bas = len(f.gelen)
        self.servis(f.yol)
        f.bekle("durum", bas, asama=3, mesaj="Yoldayız", sure=15)
        f.bekle("duyuru", bas, no=1)


if __name__ == "__main__":
    unittest.main()
