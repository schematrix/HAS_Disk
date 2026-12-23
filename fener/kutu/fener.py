#!/usr/bin/env python3
# HAS Fener kutu servisi: USB'deki fenerden gelen yardım çağrılarını diske yazar ve Kriz Masası'na sunar.
# HAS Fener box service: stores help calls from the fener on USB and serves the crisis board.
#
# Kullanım / usage:  fener.py sun | anahtar | ekle "Ad" [enlem boylam] --port P [--merkez]
#                    | liste | pin | csv | sil <fener no>          [--db dosya]
# Ortam / environment:  STATE_DIRECTORY  FENER_SERI  FENER_HTTP=8098  FENER_ANAHTAR
import csv
import fcntl
import hashlib
import hmac
import io
import json
import os
import re
import secrets
import select
import sqlite3
import sys
import termios
import threading
import time
import unicodedata
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ANAHTAR_DOSYASI = "/etc/has-fener/anahtar"
SATIR_EN_COK = 512               # USB satırı, bayt / USB line, bytes
AD_EN_COK, MESAJ_EN_COK, DUYURU_EN_COK = 40, 60, 120  # çekirdek sınırları / core limits, UTF-8 bytes
EN_BUYUK_GOVDE = 4096
KAPALI_SINIRI = 200              # panoya gönderilen kapanmış çağrı / closed calls sent to the board
OTURUM_SINIRI = 50
PENCERE = 600
IP_SINIRI, GENEL_SINIRI = 5, 30  # PENCERE içinde yanlış PIN / wrong PINs per window
SINIR_KAYDI = 1000

KIM_ARASI = 30.0      # fenere "kim" ve "merkez" / how often kim + merkez are sent
ARAMA_ARASI = 3.0     # fener henüz yanıt vermemişken / while the fener has not answered yet
SESSIZ_SINIRI = 90.0  # bu kadar ses yoksa bağlantı yok sayılır / silence that means no link
TEKRAR_ARASI = 600.0  # onaylanmamış durumlar yine de tekrarlanır / safety net for unconfirmed stages
YAZMA_ARASI = 0.05    # fenerin USB tamponu taşmasın / do not flood the fener's USB buffer
# Fener onay bekleyen en çok 128 durum tutar, fazlası en öncekileri (en acilleri) siler.
# The fener holds 128 unconfirmed stages; more would evict the first (most urgent) ones.
TEKRAR_SINIRI = 100

ASAMA_ADI = {1: "Kutuya ulaştı", 2: "Görüldü", 3: "Ekip yola çıktı", 4: "Tamamlandı"}
TUR_ADI = {1: "Enkaz altında", 2: "Yaralı", 3: "Yangın", 4: "Su / gıda", 5: "Barınma",
           6: "Güvendeyim", 7: "Acil düğme"}
YONLU = set("\u061c\u200e\u200f\u202a\u202b\u202c\u202d\u202e\u2066\u2067\u2068\u2069")

SEMA = """
CREATE TABLE IF NOT EXISTS fener(id INTEGER PRIMARY KEY, ad TEXT NOT NULL, enlem REAL, boylam REAL,
  son INTEGER NOT NULL DEFAULT 0, pil INTEGER NOT NULL DEFAULT 0, telefon INTEGER NOT NULL DEFAULT 0,
  bekleyen INTEGER NOT NULL DEFAULT 0, dk INTEGER NOT NULL DEFAULT 0, silindi INTEGER NOT NULL DEFAULT 0);
CREATE TABLE IF NOT EXISTS cagri(f INTEGER NOT NULL, no INTEGER NOT NULL, tur INTEGER, kisi INTEGER,
  ad TEXT, nott TEXT, iptal INTEGER, ilk INTEGER, son INTEGER, rssi INTEGER, atlama INTEGER,
  asama INTEGER NOT NULL DEFAULT 1, mesaj TEXT NOT NULL DEFAULT '', onay INTEGER NOT NULL DEFAULT 0,
  belirsiz INTEGER NOT NULL DEFAULT 0, degisti INTEGER NOT NULL DEFAULT 0,
  yeni INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(f, no));
CREATE TABLE IF NOT EXISTS gunluk(sira INTEGER PRIMARY KEY, zaman INTEGER, f INTEGER, no INTEGER,
  olay TEXT, asama INTEGER, metin TEXT, kim TEXT);
CREATE TABLE IF NOT EXISTS ayar(ad TEXT PRIMARY KEY, deger TEXT);
CREATE TABLE IF NOT EXISTS oturum(iz TEXT PRIMARY KEY, kim TEXT);
"""


def temiz(s):
    """Denetim ve yön karakterlerini atar / drops control and direction-override characters."""
    s = "".join(" " if c in "\t\r\n" else c for c in s
                if c in "\t\r\n" or (c not in YONLU and unicodedata.category(c) not in ("Cc", "Cs", "Co")))
    return re.sub(r"\s+", " ", unicodedata.normalize("NFC", s)).strip()


def tam(v, alt, ust, yoksa=None):
    return v if type(v) is int and alt <= v <= ust else yoksa


def kisa(v):
    return temiz(v[:400])[:200] if type(v) is str else ""


def pin_ozeti(pin, tuz):
    return hashlib.scrypt(pin.encode(), salt=bytes.fromhex(tuz), n=2 ** 14, r=8, p=1).hex()


# ---------------------------------------------------------------- kayıt / storage

class Depo:
    """Tek bağlantı, tek kilit. Komut satırı ayrı süreçtir, SQLite kilidi onu da korur."""

    def __init__(self, yol):
        self.lock = threading.RLock()
        self.db = sqlite3.connect(yol, timeout=10, isolation_level=None, check_same_thread=False)
        self.db.row_factory = sqlite3.Row
        # FULL: ULASTI yalnız veri gerçekten diskteyken söylenir / ULASTI only once the data is on disk
        for ayar in ("journal_mode=WAL", "synchronous=FULL"):
            self.db.execute("PRAGMA " + ayar)
        self.db.executescript(SEMA)

    @contextmanager
    def islem(self):
        """Ya hepsi ya hiçbiri; bloktan hatasız çıkmak "diske yazıldı" demektir / all or nothing."""
        with self.lock:
            self.db.execute("BEGIN IMMEDIATE")
            try:
                yield self.db
                self.db.execute("COMMIT")
            finally:
                if self.db.in_transaction:
                    self.db.execute("ROLLBACK")

    def oku(self, sql, degerler=()):
        with self.lock:
            return self.db.execute(sql, degerler).fetchall()

    def ayar(self, ad, yoksa=""):
        s = self.oku("SELECT deger FROM ayar WHERE ad=?", (ad,))
        return s[0][0] if s else yoksa

    @staticmethod
    def ayar_yaz(db, ad, deger):
        db.execute("INSERT OR REPLACE INTO ayar VALUES(?,?)", (ad, str(deger)))

    @staticmethod
    def gunluge(db, olay, f=None, no=None, asama=None, metin="", kim="fener"):
        db.execute("INSERT INTO gunluk(zaman,f,no,olay,asama,metin,kim) VALUES(?,?,?,?,?,?,?)",
                   (int(time.time()), f, no, olay, asama, metin, kim))

    @staticmethod
    def fener_gordu(db, f, **alanlar):
        """Ses veren fener kayıtta yoksa eklenir: hiçbir çağrı sahipsiz diye atılmaz."""
        db.execute("INSERT OR IGNORE INTO fener(id, ad) VALUES(?,?)", (f, "Kayıtsız fener %d" % f))
        alanlar.update(son=int(time.time()), silindi=0)
        db.execute("UPDATE fener SET %s WHERE id=?" % ",".join(a + "=?" for a in alanlar),
                   (*alanlar.values(), f))

    def cagri_yaz(self, f, no, v):
        """Gelen çağrıyı yazar; her tekrar kabul edilir, son gelen geçerlidir / last repeat wins."""
        simdi = int(time.time())
        with self.islem() as db:
            self.fener_gordu(db, f)
            eski = db.execute("SELECT * FROM cagri WHERE f=? AND no=?", (f, no)).fetchone()
            yeni = (v["tur"], v["kisi"], v["ad"], v["not"], int(v["iptal"]))
            if eski is None:
                # Saat yalnız gösterim içindir; hiçbir kayıt saate göre atılmaz ya da ezilmez.
                # The clock is for display only; nothing is ever dropped or overwritten because of it.
                db.execute("INSERT INTO cagri(f,no,tur,kisi,ad,nott,iptal,ilk,son,rssi,atlama) "
                           "VALUES(?,?,?,?,?,?,?,?,?,?,?)",
                           (f, no, *yeni, simdi - v["yas"], simdi, v["rssi"], v["atlama"]))
                self.gunluge(db, "yeni", f, no, 1, v["not"])
                return
            onceki = (eski["tur"], eski["kisi"], eski["ad"], eski["nott"], eski["iptal"])
            db.execute("UPDATE cagri SET tur=?,kisi=?,ad=?,nott=?,iptal=?,son=?,rssi=?,atlama=? "
                       "WHERE f=? AND no=?", (*yeni, simdi, v["rssi"], v["atlama"], f, no))
            if yeni != onceki:
                # Kapatılmış çağrıya yeni bilgi geldiyse pano yine öne çıkarır / resurfaces on the board
                tekrar_bak = int(eski["yeni"] or (eski["asama"] == 4 and not v["iptal"]))
                db.execute("UPDATE cagri SET degisti=?, yeni=? WHERE f=? AND no=?",
                           (simdi, tekrar_bak, f, no))
                olay = "iptal" if v["iptal"] and not eski["iptal"] else "guncelleme"
                self.gunluge(db, olay, f, no, eski["asama"],
                             "%s, %s kişi, %s: %s" % (TUR_ADI.get(v["tur"], v["tur"]), v["kisi"],
                                                      v["ad"], v["not"]))

    def onay_yaz(self, f, no, asama):
        with self.islem() as db:
            self.fener_gordu(db, f)
            s = db.execute("SELECT asama, onay FROM cagri WHERE f=? AND no=?", (f, no)).fetchone()
            if s and s["onay"] < min(asama, s["asama"]):
                db.execute("UPDATE cagri SET onay=? WHERE f=? AND no=?", (min(asama, s["asama"]), f, no))
                self.gunluge(db, "onay", f, no, asama)

    def asama_yaz(self, f, no, asama, mesaj, kim):
        with self.islem() as db:
            s = db.execute("SELECT * FROM cagri WHERE f=? AND no=?", (f, no)).fetchone()
            if s is None:
                raise Hata(404, "Böyle bir çağrı yok.")
            if asama < s["asama"]:
                raise Hata(409, "Bu çağrı zaten “%s” aşamasında; geri alınamaz." % ASAMA_ADI[s["asama"]])
            onay, belirsiz = s["onay"], s["belirsiz"]
            if asama > s["asama"]:
                belirsiz = 0
            elif mesaj and mesaj != s["mesaj"]:
                # ONAY yalnız aşamayı bildirir. Eskisi onaylanmadan mesaj değiştiyse gelecek ONAY
                # hangisine ait bilinemez / ONAY names only the stage, not the message.
                belirsiz = int(onay < asama)
                onay = min(onay, asama - 1)
            else:
                mesaj = s["mesaj"]
            db.execute("UPDATE cagri SET asama=?, mesaj=?, onay=?, belirsiz=?, yeni=0 WHERE f=? AND no=?",
                       (asama, mesaj, onay, belirsiz, f, no))
            if (asama, mesaj) != (s["asama"], s["mesaj"]) or s["yeni"]:
                self.gunluge(db, "asama", f, no, asama, mesaj, kim)

    def onaysizlar(self):
        """Ekibin verdiği aşamalar önce, sonra aciliyet / team-set stages first, then urgency."""
        return [(s["f"], s["no"]) for s in self.oku(
            "SELECT f, no FROM cagri WHERE onay < asama "
            "ORDER BY asama = 1, CASE WHEN tur IN (1,2,3,7) THEN tur ELSE 8 END, ilk")]

    def duyuru(self):
        return int(self.ayar("duyuru_no", "0")), self.ayar("duyuru_metin")

    def duyuru_yaz(self, metin, kim):
        with self.islem() as db:
            no = self.duyuru()[0] % 65535 + 1  # 0 = duyuru yok / none
            self.ayar_yaz(db, "duyuru_no", no)
            self.ayar_yaz(db, "duyuru_metin", metin)
            self.gunluge(db, "duyuru", metin=metin, kim=kim)

    def duyuru_yetis(self, gorulen):
        """Fenerde kutudakinden yeni bir numara varsa (kutu kaydı sıfırlanmış) öne geçer."""
        with self.islem() as db:
            no, metin = self.duyuru()
            if not 0 < (gorulen - no) & 0xFFFF < 0x8000:
                return False
            self.ayar_yaz(db, "duyuru_no", gorulen % 65535 + 1 if metin else gorulen)
            return bool(metin)

    def csv_metni(self):
        def hucre(v):
            # Elektronik tabloda formül çalışmasın / no formula execution in spreadsheets
            return "'" + v if isinstance(v, str) and v.lstrip()[:1] in ("=", "+", "-", "@", "＝", "＋", "－", "＠") else v

        def tarih(t):
            return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t)) if t else ""

        with self.lock:
            satirlar = self.oku("SELECT c.*, f.ad AS fener, f.enlem, f.boylam FROM cagri c "
                                "LEFT JOIN fener f ON f.id = c.f ORDER BY c.ilk, c.f, c.no")
            zamanlar = {(s["f"], s["no"], s["asama"]): (s["zaman"], s["kim"]) for s in self.oku(
                "SELECT * FROM gunluk WHERE olay='asama' ORDER BY sira DESC")}  # ilki kalır / first wins
        cikti = io.StringIO()
        yaz = csv.writer(cikti, delimiter=";", quoting=csv.QUOTE_ALL)
        yaz.writerow(["Fener no", "Fener", "Enlem", "Boylam", "Çağrı no", "Tür", "Kişi", "Ad", "Not",
                      "İptal", "Aşama", "Mesaj", "İlk", "Son", "Fener onayı", "Görüldü", "Gören",
                      "Yola çıkış", "Yola çıkaran", "Tamamlanma", "Kapatan"])
        for s in satirlar:
            satir = [s["f"], s["fener"], s["enlem"], s["boylam"], s["no"], TUR_ADI.get(s["tur"], s["tur"]),
                     s["kisi"], s["ad"], s["nott"], "evet" if s["iptal"] else "", ASAMA_ADI[s["asama"]],
                     s["mesaj"], tarih(s["ilk"]), tarih(s["son"]), ASAMA_ADI.get(s["onay"], "")]
            for a in (2, 3, 4):
                zaman, kim = zamanlar.get((s["f"], s["no"], a), (0, ""))
                satir += [tarih(zaman), kim]
            yaz.writerow(["" if v is None else hucre(v) for v in satir])
        return "\ufeff" + cikti.getvalue()


# ---------------------------------------------------------------- seri port

def seri_ac(yol):
    """115200 8N1 ham kip, HUPCL yok; başka süreç kullanıyorsa OSError / raw mode, exclusive."""
    fd = os.open(yol, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        cc = termios.tcgetattr(fd)[6]
        cc[termios.VMIN], cc[termios.VTIME] = 1, 0  # veri yoksa EAGAIN, koparsa boş / EAGAIN vs EOF
        termios.tcsetattr(fd, termios.TCSANOW, [
            termios.IGNBRK | termios.IGNPAR, 0, termios.CS8 | termios.CREAD | termios.CLOCAL, 0,
            termios.B115200, termios.B115200, cc])
        termios.tcflush(fd, termios.TCIOFLUSH)
    except BaseException:
        os.close(fd)
        raise
    return fd


def seri_gonder(fd, veri):
    satir = (json.dumps(veri, ensure_ascii=False, separators=(",", ":")) + "\n").encode()
    bitis = time.monotonic() + 2
    while satir:
        if time.monotonic() > bitis:
            raise OSError("seri porta yazılamıyor / serial write timed out")
        if select.select([], [fd], [], 0.2)[1]:
            satir = satir[os.write(fd, satir):]


class Satirlar:
    """Bayt akışını JSON nesnelerine böler; bozuk, yarım ve uzun satırları atar."""

    def __init__(self):
        self.tampon, self.at = b"", False

    def ekle(self, parca):
        *tamam, self.tampon = (self.tampon + parca).split(b"\n")
        for satir in tamam:
            if self.at:  # çok uzun satırın kuyruğu / tail of an oversized line
                self.at = False
                continue
            satir = satir.strip()
            if not satir.startswith(b"{") or len(satir) > 2 * SATIR_EN_COK:
                continue
            try:
                veri = json.loads(satir.decode("utf-8", "replace"))
            except (ValueError, RecursionError):
                continue
            if type(veri) is dict:
                yield veri
        if len(self.tampon) > 2 * SATIR_EN_COK:
            self.tampon, self.at = b"", True


class Seri(threading.Thread):
    """Porttaki tek okuyan ve yazan budur. Diğerleri yalnız kuyruğa ekler."""

    def __init__(self, depo, yol):
        super().__init__(daemon=True)
        self.depo, self.yol = depo, yol
        self.kilit = threading.Lock()
        self.hemen, self.sonra = {}, {}  # sıralı küme / ordered sets
        self.uyan_oku, self.uyan_yaz = os.pipe()
        os.set_blocking(self.uyan_oku, False)
        os.set_blocking(self.uyan_yaz, False)
        self.dur = False
        self.fd = None
        self.son_selam = None   # bu fd'de son geçerli selam / last good selam on this fd
        self.son_kim = 0.0
        self.tekrar_sirasi = 0
        self.sorun = ""         # fenerin bildirdiği eşleşme sorunu / pairing problem
        self.kayit_hatasi = False
        self.duyuldu = {}       # fener no -> monotonic; saat sıçramasından etkilenmez / clock-proof
        self.yazildi = {}

    # ---- diğer iş parçacıkları / from other threads
    def kuyrukla(self, *anahtar, sonra=False):
        with self.kilit:
            if not sonra:
                self.sonra.pop(anahtar, None)
                self.hemen[anahtar] = None
            elif anahtar not in self.hemen:
                self.sonra[anahtar] = None
        try:
            os.write(self.uyan_yaz, b".")
        except BlockingIOError:
            pass

    def durdur(self):
        self.dur = True
        self.kuyrukla("kim")
        self.join(5)
        os.close(self.uyan_oku)
        os.close(self.uyan_yaz)

    def bagli(self):
        son = self.son_selam
        return self.fd is not None and son is not None and time.monotonic() - son < SESSIZ_SINIRI

    def uyari(self):
        if self.kayit_hatasi:
            return "Kutu gelen kayıtları diske YAZAMIYOR (disk dolu ya da bozuk olabilir)."
        if not self.yol:
            return "Kutuda fener portu ayarlanmamış."
        if self.sorun:
            return self.sorun
        if not self.bagli():
            return "Kutunun feneri bağlı değil ya da yanıt vermiyor. USB kablosunu kontrol et."
        return ""

    # ---- iş parçacığı / the thread itself
    def run(self):
        onceki = ""
        while not self.dur:
            try:
                self._oturum()
            except Exception as e:  # bu iş parçacığı asla ölmemeli / must never die
                sorun = "%s %s" % (type(e).__name__, e)
                if sorun != onceki:  # her saniye aynı satır yazılmasın / do not repeat every second
                    print("fener: seri:", sorun, file=sys.stderr)
                    onceki = sorun
            self._kapat()
            self._bekle(1.0)

    def _bekle(self, sure, fdler=()):
        hazir = select.select([self.uyan_oku, *fdler], [], [], max(0.0, sure))[0]
        if self.uyan_oku in hazir:
            os.read(self.uyan_oku, 4096)
        return hazir

    def _kapat(self):
        fd, self.fd, self.son_selam = self.fd, None, None
        if fd is not None:
            try:
                os.close(fd)
            except OSError:
                pass

    def _oturum(self):
        """Port açık kaldığı sürece döner / runs for as long as the port stays usable."""
        if not self.yol or not os.path.exists(self.yol):
            return
        self.fd = seri_ac(self.yol)
        aygit = os.fstat(self.fd).st_rdev
        satirlar = Satirlar()
        son_duyulan = sonraki_kim = time.monotonic()
        sonraki_tekrar = son_duyulan + TEKRAR_ARASI
        sonraki_yazma = 0.0
        while not self.dur:
            an = time.monotonic()
            # Sessiz port ya da değişen aygıt: yeniden aç / silent or replaced device: reopen
            if an - son_duyulan > SESSIZ_SINIRI or os.stat(self.yol).st_rdev != aygit:
                return
            if an >= sonraki_kim:
                self.kuyrukla("kim")
                self.kuyrukla("merkez")
                sonraki_kim = an + (KIM_ARASI if self.bagli() else ARAMA_ARASI)
            if an >= sonraki_tekrar:
                self._tekrarla()
                sonraki_tekrar = an + TEKRAR_ARASI
            bekleme = min(sonraki_kim - an, 1.0)
            if self.hemen or self.sonra:
                bekleme = min(bekleme, sonraki_yazma - an)
            if self.fd in self._bekle(bekleme, [self.fd]):
                try:
                    parca = os.read(self.fd, 4096)
                except BlockingIOError:
                    parca = None
                if parca == b"":
                    return
                for veri in satirlar.ekle(parca or b""):
                    if veri.get("k") == "hata":
                        print("fener: fener hata bildirdi / reported:", kisa(veri.get("neden")), file=sys.stderr)
                    elif veri.get("k") in ("selam", "cagri", "nabiz", "onay"):
                        son_duyulan = time.monotonic()
                        self._geldi(veri)
            if time.monotonic() >= sonraki_yazma and self._yaz():
                sonraki_yazma = time.monotonic() + YAZMA_ARASI

    def _yaz(self):
        with self.kilit:
            kuyruk = self.hemen or self.sonra
            if not kuyruk:
                return False
            anahtar = next(iter(kuyruk))
            del kuyruk[anahtar]
        tur = anahtar[0]
        if tur in ("kim", "merkez"):
            satir = {"k": tur}
        elif tur == "duyuru":
            no, metin = self.depo.duyuru()
            satir = {"k": "duyuru", "no": no, "metin": metin} if no else None
        else:  # gönderirken okunur: eski aşama yenisinin önüne geçemez / read at send time
            s = self.depo.oku("SELECT asama, mesaj FROM cagri WHERE f=? AND no=?", anahtar[1:])
            satir = s and {"k": "durum", "f": anahtar[1], "no": anahtar[2],
                           "asama": s[0]["asama"], "mesaj": s[0]["mesaj"]}
        if not satir:
            return False
        if tur == "kim":
            self.son_kim = time.monotonic()
        seri_gonder(self.fd, satir)
        return True

    def _tekrarla(self):
        """Fener onaylamadığı her şeyi yeniden alır (yeniden başlamış olabilir)."""
        self.kuyrukla("merkez")
        self.kuyrukla("duyuru", sonra=True)
        liste = self.depo.onaysizlar()
        if len(liste) > TEKRAR_SINIRI:  # sırayla hepsine yer açılır / rotate so all get a turn
            bas = self.tekrar_sirasi % len(liste)
            liste = (liste[bas:] + liste[:bas])[:TEKRAR_SINIRI]
            self.tekrar_sirasi += TEKRAR_SINIRI
        for f, no in liste:
            self.kuyrukla("durum", f, no, sonra=True)

    def _geldi(self, veri):
        try:
            k = veri["k"]
            if k == "selam":
                self._selam(veri)
                return
            f = tam(veri.get("f"), 1, 65535)
            if f is None:
                return
            self.duyuldu[f] = time.monotonic()
            if k == "nabiz":
                self._nabiz(f, veri)
            else:
                no = tam(veri.get("no"), 1, 65535)
                if no is None:
                    return
                if k == "onay":
                    self.depo.onay_yaz(f, no, tam(veri.get("asama"), 1, 4, 0))
                else:
                    # Tanımadığımız değer çağrıyı attırmaz / an odd field never drops a call
                    self.depo.cagri_yaz(f, no, {
                        "tur": tam(veri.get("tur"), 0, 255, 0), "kisi": tam(veri.get("kisi"), 0, 255, 0),
                        "ad": kisa(veri.get("ad")), "not": kisa(veri.get("not")),
                        "iptal": veri.get("iptal") is True, "yas": tam(veri.get("yas"), 0, 2 ** 32 - 1, 0),
                        "rssi": tam(veri.get("rssi"), -200, 50, 0), "atlama": tam(veri.get("atlama"), -1, 5, 0)})
                    # cagri_yaz döndüyse kayıt diskte: her tekrar yanıtlanır / stored, so answer
                    self.kuyrukla("durum", f, no)
            self.kayit_hatasi = False
        except sqlite3.Error as e:
            # Yanıt yok: fener çağrıyı tekrarlamayı sürdürür / no answer, so the fener keeps retrying
            self.kayit_hatasi = True
            print("fener: KAYIT HATASI / storage error:", e, file=sys.stderr)

    def _selam(self, veri):
        f = tam(veri.get("id"), 1, 65535)
        parmak = self.depo.ayar("parmak")
        if veri.get("eslesti") is not True:
            self.sorun = "Kutudaki fener eşleşmemiş: sudo ./scripts/fener.sh kur"
        elif parmak and veri.get("parmak") != parmak:
            self.sorun = "Kutudaki fener başka bir ağa ait: çağrılar buraya ULAŞMAZ."
        else:
            self.sorun = ""
        an = time.monotonic()
        yeni_baglanti = not self.bagli()
        # Sorulmadan gelen selam fenerin yeniden başladığını gösterir / unsolicited selam = rebooted
        yeniden_basladi = an - self.son_kim > ARAMA_ARASI
        self.son_selam = None if self.sorun else an
        if self.sorun or f is None:
            return
        self.duyuldu[f] = an
        if an - self.yazildi.get(f, -1e9) > 300:  # 30 sn'de bir SD karta yazma / spare the SD card
            with self.depo.islem() as db:
                self.depo.fener_gordu(db, f)
            self.yazildi[f] = an
        if yeni_baglanti or yeniden_basladi:
            self._tekrarla()

    def _nabiz(self, f, veri):
        dk = tam(veri.get("dk"), 0, 2 ** 32 - 1, 0)
        with self.depo.islem() as db:
            eski = db.execute("SELECT dk FROM fener WHERE id=?", (f,)).fetchone()
            self.depo.fener_gordu(db, f, pil=tam(veri.get("pil"), 0, 65535, 0), dk=dk,
                                  telefon=tam(veri.get("telefon"), 0, 255, 0),
                                  bekleyen=tam(veri.get("bekleyen"), 0, 255, 0))
        duyuru = tam(veri.get("duyuru"), 0, 65535)
        if duyuru is not None and self.depo.duyuru_yetis(duyuru):
            self.kuyrukla("duyuru")
        # Kutudaki fenerin çalışma süresi geri gittiyse yeniden başlamıştır / gateway rebooted
        if tam(veri.get("atlama"), -1, 5) == -1 and eski and dk < eski["dk"]:
            self._tekrarla()


# ---------------------------------------------------------------- HTTP

class Sinir:
    """Pencere başına yanlış deneme sayacı, belleği sınırlı / bounded per-key attempt counter."""

    def __init__(self):
        self.kayit = {}

    def say(self, anahtar):
        an = time.monotonic()
        k = self.kayit.get(anahtar)
        if k is None or an - k[0] >= PENCERE:
            if len(self.kayit) >= SINIR_KAYDI:
                self.kayit = {i: v for i, v in self.kayit.items() if an - v[0] < PENCERE}
            if len(self.kayit) >= SINIR_KAYDI:
                del self.kayit[next(iter(self.kayit))]
            k = self.kayit[anahtar] = [an, 0]
        return k


class Hata(Exception):
    def __init__(self, kod, mesaj):
        super().__init__(kod, mesaj)


# İstek günlüğü yok: isimler ve konumlar kişisel veri / no request log: personal data
class Istek(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    timeout = 30

    def log_message(self, *_):
        pass

    def version_string(self):
        return "fener"

    def do_GET(self):
        if self.headers.get("Content-Length") or self.headers.get("Transfer-Encoding"):
            self.close_connection = True
        self._calistir(self._get)

    def do_POST(self):
        self._calistir(self._post)

    def _calistir(self, is_):
        basliklar = {}
        try:
            kod, veri = is_(basliklar)
        except Hata as h:
            kod, veri = h.args[0], {"hata": h.args[1]}
        except OSError:
            raise
        except Exception as e:
            print("fener:", type(e).__name__, e if isinstance(e, sqlite3.Error) else "", file=sys.stderr)
            kod, veri = 500, {"hata": "Kutuda bir sorun oluştu. Yeniden dene."}
        if isinstance(veri, str):
            govde = veri.encode()
        else:
            govde = json.dumps(veri, ensure_ascii=False).encode()
            basliklar["Content-Type"] = "application/json; charset=utf-8"
        self.send_response(kod)
        for ad, deger in basliklar.items():
            self.send_header(ad, deger)
        self.send_header("Content-Length", str(len(govde)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        if self.close_connection:
            self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(govde)

    def _oturum(self):
        for parca in (self.headers.get("Cookie") or "").split(";"):
            ad, _, deger = parca.strip().partition("=")
            if ad == "fener_oturum" and re.fullmatch(r"[A-Za-z0-9_-]{20,64}", deger):
                s = self.server.depo.oku("SELECT iz, kim FROM oturum WHERE iz=?",
                                         (hashlib.sha256(deger.encode()).hexdigest(),))
                if s:
                    return s[0]
        raise Hata(401, "Önce PIN ile giriş yap.")

    def _ip(self):
        return (self.headers.get("X-Real-IP") or self.client_address[0])[:64]

    def _get(self, basliklar):
        yol = self.path.partition("?")[0]
        if yol == "/fener/api/durum":
            return 200, {"surum": 1}
        if yol not in ("/fener/api/masa", "/fener/api/cagrilar.csv"):
            raise Hata(404, "Böyle bir adres yok.")
        self._oturum()
        if yol.endswith(".csv"):
            basliklar["Content-Type"] = "text/csv; charset=utf-8"
            basliklar["Content-Disposition"] = 'attachment; filename="cagrilar.csv"'
            return 200, self.server.depo.csv_metni()
        return 200, self.server.masa()

    def _govde(self):
        uzunluk = set(self.headers.get_all("Content-Length") or ["0"])
        deger = uzunluk.pop()
        if uzunluk or "Transfer-Encoding" in self.headers or not re.fullmatch(r"[0-9]{1,9}", deger):
            self.close_connection = True
            raise Hata(400, "Geçersiz istek.")
        n = int(deger)
        if n > EN_BUYUK_GOVDE:
            self.close_connection = True
            kalan = min(n, 65536)
            while kalan > 0 and (parca := self.rfile.read(min(kalan, 4096))):
                kalan -= len(parca)
            raise Hata(413, "İstek çok büyük.")
        ham = self.rfile.read(n)
        if len(ham) < n:
            self.close_connection = True
            raise Hata(400, "İstek yarım kaldı.")
        return ham

    def _post(self, basliklar):
        ham = self._govde()
        isleyici = {"/fener/api/giris": self._giris, "/fener/api/cikis": self._cikis,
                    "/fener/api/asama": self._asama, "/fener/api/duyuru": self._duyuru}.get(self.path)
        if not isleyici:
            raise Hata(404, "Böyle bir adres yok.")
        # Başka sitedeki form JSON gönderemez (CSRF) / a cross-site form cannot send JSON
        if self.headers.get("Content-Type", "").split(";")[0].strip().lower() != "application/json":
            raise Hata(415, "İstek JSON olmalı.")
        try:
            veri = json.loads(ham.decode("utf-8"))
        except (ValueError, RecursionError):
            raise Hata(400, "Geçersiz istek.") from None
        if type(veri) is not dict:
            raise Hata(400, "Geçersiz istek.")
        return isleyici(veri, basliklar)

    def _giris(self, veri, basliklar):
        pin, ad = veri.get("pin"), veri.get("ad", "")
        if type(pin) is not str or len(pin) > 32 or type(ad) is not str or len(ad) > 100:
            raise Hata(400, "Geçersiz istek.")
        ip, depo, sunucu = self._ip(), self.server.depo, self.server
        with sunucu.giris_kilidi:  # denemeler sırayla, sayaç yarışı olmasın / serialise attempts
            sayaclar = [(sunucu.sinir.say(ip), IP_SINIRI)]
            # Kutunun kendisinden giriş genel sınıra takılmaz: biri ağdan ekibi kilitleyemesin.
            # Logins made on the box itself skip the global limit, so nobody can lock the team out.
            if ip not in ("127.0.0.1", "::1"):
                sayaclar.append((sunucu.genel_sinir.say(""), GENEL_SINIRI))
            if any(k[1] >= sinir for k, sinir in sayaclar):
                raise Hata(429, "Çok fazla yanlış deneme. 10 dakika sonra yeniden dene.")
            tuz, ozet = depo.ayar("pin_tuz"), depo.ayar("pin_ozet")
            if not ozet or not hmac.compare_digest(pin_ozeti(pin.strip(), tuz), ozet):
                for k, _ in sayaclar:
                    k[1] += 1
                raise Hata(401, "PIN yanlış.")
        jeton = secrets.token_urlsafe(24)
        with depo.islem() as db:
            db.execute("INSERT INTO oturum VALUES(?,?)",
                       (hashlib.sha256(jeton.encode()).hexdigest(), temiz(ad)[:30] or ip))
            db.execute("DELETE FROM oturum WHERE rowid NOT IN "
                       "(SELECT rowid FROM oturum ORDER BY rowid DESC LIMIT ?)", (OTURUM_SINIRI,))
        basliklar["Set-Cookie"] = ("fener_oturum=%s; Path=/fener/; Max-Age=604800; HttpOnly; SameSite=Strict"
                                   % jeton)
        return 200, {"tamam": True}

    def _cikis(self, veri, basliklar):
        s = self._oturum()
        with self.server.depo.islem() as db:
            db.execute("DELETE FROM oturum WHERE iz=?", (s["iz"],))
        basliklar["Set-Cookie"] = "fener_oturum=; Path=/fener/; Max-Age=0; HttpOnly; SameSite=Strict"
        return 200, {"tamam": True}

    def _asama(self, veri, basliklar):
        kim = self._oturum()["kim"]
        f, no = tam(veri.get("f"), 1, 65535), tam(veri.get("no"), 1, 65535)
        asama, mesaj = tam(veri.get("asama"), 2, 4), veri.get("mesaj", "")
        if f is None or no is None or asama is None or type(mesaj) is not str or len(mesaj) > 500:
            raise Hata(400, "Geçersiz istek.")
        mesaj = temiz(mesaj)
        if len(mesaj.encode()) > MESAJ_EN_COK:
            raise Hata(400, "Mesaj çok uzun (en çok yaklaşık %d harf)." % MESAJ_EN_COK)
        self.server.depo.asama_yaz(f, no, asama, mesaj, kim)
        self.server.seri.kuyrukla("durum", f, no)
        return 200, {"tamam": True}

    def _duyuru(self, veri, basliklar):
        kim = self._oturum()["kim"]
        metin = veri.get("metin")
        if type(metin) is not str or len(metin) > 1000:
            raise Hata(400, "Geçersiz istek.")
        metin = temiz(metin)
        if len(metin.encode()) > DUYURU_EN_COK:
            raise Hata(400, "Duyuru çok uzun (en çok yaklaşık %d harf)." % DUYURU_EN_COK)
        self.server.depo.duyuru_yaz(metin, kim)
        self.server.seri.kuyrukla("duyuru")
        return 200, {"no": self.server.depo.duyuru()[0]}


class Sunucu(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, depo, seri_yolu, port=0):
        super().__init__(("127.0.0.1", port), Istek)
        self.depo = depo
        self.seri = Seri(depo, seri_yolu)
        # Genel sayaç ayrı: çok sayıda IP onu tablodan düşüremesin / kept apart so it cannot be evicted
        self.sinir, self.genel_sinir, self.giris_kilidi = Sinir(), Sinir(), threading.Lock()
        self.seri.start()

    def server_close(self):
        super().server_close()
        if self.seri.is_alive():
            self.seri.durdur()

    def handle_error(self, request, client_address):
        print("fener:", sys.exc_info()[0].__name__, file=sys.stderr)

    def masa(self):
        depo, seri = self.depo, self.seri
        sorgu = ("SELECT c.*, f.ad AS fener, f.enlem, f.boylam FROM cagri c "
                 "LEFT JOIN fener f ON f.id = c.f WHERE %s")
        with depo.lock:  # tutarlı bir görüntü / one consistent snapshot
            # Açık çağrılar asla kırpılmaz / open calls are never truncated
            cagrilar = (depo.oku(sorgu % "c.asama < 4 OR c.yeni = 1")
                        + depo.oku(sorgu % "c.asama = 4 AND c.yeni = 0 ORDER BY c.son DESC LIMIT %d"
                                   % KAPALI_SINIRI))
            fenerler = depo.oku("SELECT * FROM fener WHERE silindi = 0 ORDER BY id")
            no, metin = depo.duyuru()
        an, simdi = time.monotonic(), int(time.time())

        def sessiz(s):
            if s["id"] in seri.duyuldu:
                return int(an - seri.duyuldu[s["id"]])
            return max(0, simdi - s["son"]) if s["son"] else None

        alanlar = ("f", "no", "fener", "enlem", "boylam", "tur", "kisi", "ad", "asama", "mesaj", "ilk",
                   "son", "rssi", "atlama", "onay", "degisti")
        return {
            "seri": seri.bagli() and not seri.kayit_hatasi,
            "uyari": seri.uyari(),
            "cagrilar": [{**{a: c[a] for a in alanlar}, "not": c["nott"], "iptal": bool(c["iptal"]),
                          "yeni": bool(c["yeni"]), "belirsiz": bool(c["belirsiz"])} for c in cagrilar],
            "fenerler": [{**{a: f[a] for a in ("id", "ad", "enlem", "boylam", "son", "pil", "telefon",
                                               "bekleyen")}, "sessiz": sessiz(f)} for f in fenerler],
            "duyuru": {"no": no, "metin": metin},
            "simdi": simdi,
        }


# ---------------------------------------------------------------- komut satırı / CLI

def anahtar_oku():
    yol = os.environ.get("FENER_ANAHTAR") or ANAHTAR_DOSYASI
    try:
        with open(yol) as d:
            anahtar = d.read().strip()
    except OSError as e:
        raise SystemExit("Ağ anahtarı okunamadı / cannot read the network key: %s (%s)\n"
                         "Önce / first: sudo ./scripts/fener.sh kur" % (yol, e.strerror))
    if not re.fullmatch(r"[0-9a-f]{32}", anahtar):
        raise SystemExit("Ağ anahtarı bozuk / network key is malformed: " + yol)
    return anahtar


def anahtar_yap():
    """Yoksa üretir; var olanın üzerine asla yazmaz / creates once, never overwrites."""
    yol = os.environ.get("FENER_ANAHTAR") or ANAHTAR_DOSYASI
    os.makedirs(os.path.dirname(yol), mode=0o700, exist_ok=True)
    try:
        fd = os.open(yol, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    except FileExistsError:
        anahtar_oku()
        return False
    with os.fdopen(fd, "w") as d:
        d.write(secrets.token_hex(16) + "\n")
        d.flush()
        os.fsync(d.fileno())
    return True


def bekle(fd, satirlar, istek, kosul, sure=8.0, aralik=1.0):
    """İsteği aralıklarla yineleyip koşula uyan yanıtı bekler / resend until a matching answer."""
    bitis, sonraki = time.monotonic() + sure, 0.0
    while time.monotonic() < bitis:
        if time.monotonic() >= sonraki:
            seri_gonder(fd, istek)
            sonraki = time.monotonic() + aralik
        if select.select([fd], [], [], 0.1)[0]:
            try:
                parca = os.read(fd, 4096)
            except BlockingIOError:
                continue
            if not parca:
                raise OSError("bağlantı koptu / disconnected")
            for veri in satirlar.ekle(parca):
                if veri.get("k") == "hata" and istek["k"] == "ayar":
                    raise SystemExit("Fener hata bildirdi / the fener reported: %s" % veri.get("neden"))
                if kosul(veri):
                    return veri
    return None


def esle(depo, port, ad, konum, merkez):
    anahtar = anahtar_oku()
    try:
        fd = seri_ac(port)
    except OSError as e:
        raise SystemExit("Port açılamadı / cannot open %s: %s" % (port, e.strerror or e))
    try:
        satirlar = Satirlar()
        # Anahtar yalnız "selam" diyen aygıta gönderilir / the key only goes to a device that says selam
        selam = bekle(fd, satirlar, {"k": "kim"}, lambda v: v.get("k") == "selam")
        if not selam:
            raise SystemExit("Bu portta bir HAS Fener yanıt vermiyor / no fener answers on " + port)
        parmak = depo.ayar("parmak")
        eski_no = tam(selam.get("id"), 1, 65535)
        kayitli = depo.oku("SELECT * FROM fener WHERE id=?", (eski_no,)) if eski_no else []
        bizden = bool(selam.get("eslesti") is True and parmak and selam.get("parmak") == parmak and kayitli)
        with depo.islem() as db:
            if bizden:  # zaten bu ağda: numarası değişmez / already ours, keeps its number
                no = eski_no
                ad = ad or kayitli[0]["ad"]
            else:
                # Numara göndermeden ÖNCE ayrılır: yanıt kaybolsa da iki fenere verilmez.
                # The number is reserved BEFORE sending, so two feners can never share one.
                no = max(int(depo.ayar("son_no", "0")),
                         db.execute("SELECT COALESCE(MAX(id), 0) FROM fener").fetchone()[0]) + 1
                if no > 65534:
                    raise SystemExit("Fener numarası kalmadı / out of fener numbers")
                depo.ayar_yaz(db, "son_no", no)
        ad = ad or "Merkez"
        tamam = bekle(fd, satirlar, {"k": "ayar", "id": no, "ad": ad, "anahtar": anahtar},
                      lambda v: v.get("k") == "ayarlandi" and v.get("id") == no, aralik=2.0)
        if not tamam:
            raise SystemExit("Fener ayarı onaylamadı, yeniden dene / no confirmation, try again")
        son = bekle(fd, satirlar, {"k": "kim"},
                    lambda v: v.get("k") == "selam" and v.get("id") == no and v.get("eslesti") is True)
        if not son or type(son.get("parmak")) is not str:
            raise SystemExit("Fener yeni ayarı bildirmedi, yeniden dene / could not verify, try again")
    finally:
        os.close(fd)
    with depo.islem() as db:
        db.execute("INSERT OR IGNORE INTO fener(id, ad) VALUES(?,?)", (no, ad))
        db.execute("UPDATE fener SET ad=?, silindi=0 WHERE id=?", (ad, no))
        if konum:
            db.execute("UPDATE fener SET enlem=?, boylam=? WHERE id=?", (*konum, no))
        depo.ayar_yaz(db, "parmak", son["parmak"])
        if merkez:
            depo.ayar_yaz(db, "merkez", no)
        depo.gunluge(db, "esleme", no, metin=ad, kim="yonetici")
    print("Fener %d eşlendi / paired: %s%s" % (no, ad, " (güncellendi / updated)" if bizden else ""))


def konum_coz(a, b):
    try:
        enlem, boylam = (float(x.strip().rstrip(",;").replace(",", ".")) for x in (a, b))
    except ValueError:
        raise SystemExit("Konum anlaşılmadı / bad coordinates: %s %s" % (a, b))
    if not (-90 <= enlem <= 90 and -180 <= boylam <= 180):
        raise SystemExit("Konum aralık dışı / coordinates out of range")
    return enlem, boylam


def pin_uret(depo):
    pin, tuz = "%08d" % secrets.randbelow(10 ** 8), secrets.token_hex(16)
    with depo.islem() as db:
        depo.ayar_yaz(db, "pin_tuz", tuz)
        depo.ayar_yaz(db, "pin_ozet", pin_ozeti(pin, tuz))
        db.execute("DELETE FROM oturum")  # eski girişler kapanır / old logins end
    return pin


KULLANIM = ('Kullanım / usage: fener.py sun | anahtar | ekle "Ad" [enlem boylam] --port P [--merkez]\n'
            "                  | liste | pin [--yoksa] | csv | sil <fener no>   [--db dosya]")


def main(argv):
    argv, secenek = list(argv), {}
    for ad in ("--db", "--port"):
        if ad in argv[:-1]:
            i = argv.index(ad)
            secenek[ad] = argv[i + 1]
            del argv[i:i + 2]
    merkez, yoksa = "--merkez" in argv, "--yoksa" in argv
    argv = [a for a in argv if a not in ("--merkez", "--yoksa")]
    komut, *kalan = argv or [""]
    sayilar = {"sun": (0,), "anahtar": (0,), "ekle": (0, 1, 3), "liste": (0,), "pin": (0,),
               "csv": (0,), "sil": (1,)}
    if len(kalan) not in sayilar.get(komut, ()) or (komut == "ekle" and "--port" not in secenek):
        print(KULLANIM, file=sys.stderr)
        return 2
    os.umask(0o077)
    if komut == "anahtar":
        print("Yeni ağ anahtarı üretildi / new network key" if anahtar_yap()
              else "Ağ anahtarı zaten var / network key exists")
        return 0
    yol = secenek.get("--db")
    if not yol and os.environ.get("STATE_DIRECTORY"):
        yol = os.path.join(os.environ["STATE_DIRECTORY"], "fener.db")
    # root veritabanı yaratırsa servis ona yazamaz / a root-created database locks the service out
    if not yol or (komut != "sun" and not os.path.isfile(yol)):
        print("Kayıt yok / no database: %s" % yol, file=sys.stderr)
        return 1
    depo = Depo(yol)
    sys.stdout.reconfigure(errors="replace")
    if komut == "sun":
        port = int(os.environ.get("FENER_HTTP") or 8098)
        with Sunucu(depo, os.environ.get("FENER_SERI", ""), port) as sunucu:
            sunucu.serve_forever()
    elif komut == "ekle":
        ad = temiz(kalan[0]) if kalan else ""
        if len(ad.encode()) > AD_EN_COK or (kalan and not ad):
            print("Ad 1-%d bayt olmalı (Türkçe harfler 2 bayt) / name must be 1-%d bytes"
                  % (AD_EN_COK, AD_EN_COK), file=sys.stderr)
            return 1
        if not ad and not merkez:
            print(KULLANIM, file=sys.stderr)
            return 2
        esle(depo, secenek["--port"], ad, konum_coz(*kalan[1:]) if len(kalan) == 3 else None, merkez)
    elif komut == "liste":
        for f in depo.oku("SELECT * FROM fener WHERE silindi=0 ORDER BY id"):
            konum = "%.5f %.5f" % (f["enlem"], f["boylam"]) if f["enlem"] is not None else "-"
            son = time.strftime("%Y-%m-%d %H:%M", time.localtime(f["son"])) if f["son"] else "-"
            pil = "%.2f V" % (f["pil"] / 1000) if f["pil"] else "-"
            print("%3d  %-24s  konum %-22s son %-16s pil %s%s"
                  % (f["id"], f["ad"], konum, son, pil,
                     "  [MERKEZ]" if str(f["id"]) == depo.ayar("merkez") else ""))
    elif komut == "pin":
        if not (yoksa and depo.ayar("pin_ozet")):
            print("Kriz Masası PIN'i (şimdi yaz bir yere, bir daha gösterilmez) / board PIN, shown once:\n"
                  "\n    %s\n" % pin_uret(depo))
        else:
            print("PIN değişmedi. Yenisi için / unchanged, for a new one: sudo ./scripts/fener.sh pin")
    elif komut == "csv":
        sys.stdout.write(depo.csv_metni())
    else:
        with depo.islem() as db:
            n = db.execute("UPDATE fener SET silindi=1 WHERE id=?",
                           (kalan[0] if kalan[0].isdigit() else -1,)).rowcount
            if n:
                depo.gunluge(db, "sil", int(kalan[0]), kim="yonetici")
        if not n:
            print("Böyle bir fener yok / no such fener", file=sys.stderr)
            return 1
        print("Listeden silindi; çağrıları duruyor. Yine ses verirse listeye döner.\n"
              "Removed from the list; its calls are kept. It returns if heard again.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
