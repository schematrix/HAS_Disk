/* HAS ortak arayüz betiği: tema ve dil. Ana sayfa, okuyucu, acil sayfası ve yönetim paneli <head>'de yükler.
   HAS shared UI script: theme and language. The homepage, reader, emergency page and admin panel load it in <head>.

   Metinler tek yerde: TEXT[bölüm][dil]. Yeni dil eklemek için her bölüme bir blok daha (ör. ar: {...}) yeter;
   eksik anahtar Türkçeden gelir. Sayfa kendi bölümünü HAS.t("bölüm.anahtar") ve HAS.apply("bölüm") ile kullanır.
   Texts live in one place: TEXT[section][language]. To add a language, add one more block to each section
   (e.g. ar: {...}); a missing key falls back to Turkish. A page uses its section with HAS.t("section.key") and
   HAS.apply("section").

   Seçimler tarayıcıda (has-theme, has-lang) ve tüm HAS sayfalarında ortak.
   Choices are kept in the browser (has-theme, has-lang) and shared by all HAS pages. */
(function () {
  var root = document.documentElement;

  // ------------------------------------------------------------ tema / theme
  var mq = window.matchMedia ? matchMedia("(prefers-color-scheme: dark)") : null;
  function themeChoice() {
    try {
      return localStorage.getItem("has-theme") || "system";
    } catch (e) {
      return "system";
    }
  }
  function applyTheme() {
    var c = themeChoice(),
      dark = c === "dark" || (c === "system" && !!mq && mq.matches);
    root.dataset.theme = dark ? "dark" : "light";
    root.dataset.themeChoice = c;
    root.style.colorScheme = dark ? "dark" : "light";
    document.dispatchEvent(new Event("has-theme"));
  }
  window.hasTheme = function (c) {
    try {
      localStorage.setItem("has-theme", c);
    } catch (e) {}
    applyTheme();
  };
  if (mq) {
    if (mq.addEventListener) mq.addEventListener("change", applyTheme);
    else mq.addListener(applyTheme);
  }
  applyTheme();

  // ------------------------------------------------------------ metinler / texts
  var TEXT = {
    home: {
      tr: {
        title: "HAS_PrepperDisk :: Ana Sayfa",
        skip: "İçeriğe geç",
        menu: "Ana menü",
        slogan: "Çevrimdışı bilgi arşivi — internet olmasa da açık",
        emergency: "Acil Durum",
        library: "Kütüphane",
        maps: "Haritalar",
        admin: "Yönetim",
        tSystem: "Tema: Sistem",
        tDark: "Tema: Koyu",
        tLight: "Tema: Açık",
        search: "Ara:",
        ph: "ilk yardım, su arıtma...",
        go: "Git",
        all: "Tüm kütüphane",
        crumb: "HAS_PrepperDisk Ana Sayfa",
        diskWarn: "Disk ve güç uyarısı",
        section: "Bölüm",
        lang: "Dil",
        size: "Boyut",
        status: "Durum",
        ready: "Hazır",
        notYet: "Henüz yüklenmedi",
        installed: "Kurulu",
        openLib: "Kütüphaneden açın",
        edition: (m, y) => `${m}/${y} sürümü`,
        others: "Diğer Kaynaklar",
        sysInfo: "Sistem bilgisi",
        serverTime: "Sunucu saati",
        stats: (t, r) =>
          `Toplam <b>${t}</b> kaynak var, bunlardan <b>${r}</b> tanesi kullanıma hazır.<br>Bu sayfa internet bağlantısı olmadan çalışır.`,
        runsOn: "Raspberry Pi 5 üzerinde çalışır",
        contents: "İçerikler: Wikipedia, OpenStreetMap, Kolibri — ilgili lisanslar altında",
      },
      en: {
        title: "HAS_PrepperDisk :: Home",
        skip: "Skip to content",
        menu: "Main menu",
        slogan: "Offline knowledge archive — open even without the internet",
        emergency: "Emergency",
        library: "Library",
        maps: "Maps",
        admin: "Admin",
        tSystem: "Theme: System",
        tDark: "Theme: Dark",
        tLight: "Theme: Light",
        search: "Search:",
        ph: "first aid, water treatment...",
        go: "Go",
        all: "Whole library",
        crumb: "HAS_PrepperDisk Home",
        diskWarn: "Disk and power warning",
        section: "Section",
        lang: "Language",
        size: "Size",
        status: "Status",
        ready: "Ready",
        notYet: "Not installed yet",
        installed: "Installed",
        openLib: "Open from the library",
        edition: (m, y) => `${m}/${y} edition`,
        others: "Other Sources",
        sysInfo: "System information",
        serverTime: "Server time",
        stats: (t, r) =>
          `There are <b>${t}</b> sources, <b>${r}</b> of them ready to use.<br>This page works without an internet connection.`,
        runsOn: "Runs on a Raspberry Pi 5",
        contents: "Contents: Wikipedia, OpenStreetMap, Kolibri — under their own licences",
      },
    },
    // Acil sayfasının çerçevesi; içerik (hayati bilgi) iki dilde acil.html'in içinde, kaynaklarıyla.
    // The emergency page's frame; the content (vital information) is in acil.html in both languages, with sources.
    emergency: {
      tr: {
        title: "HAS_PrepperDisk :: Acil Durum",
        skip: "İçeriğe geç",
        home: "HAS_PrepperDisk Ana Sayfa",
        here: "Acil Durum",
        tSystem: "Tema: Sistem",
        tDark: "Tema: Koyu",
        tLight: "Tema: Açık",
        footer: "HAS_PrepperDisk · Bu sayfa çevrimdışı çalışır, yazdırılabilir.",
      },
      en: {
        title: "HAS_PrepperDisk :: Emergency",
        skip: "Skip to content",
        home: "HAS_PrepperDisk Home",
        here: "Emergency",
        tSystem: "Theme: System",
        tDark: "Theme: Dark",
        tLight: "Theme: Light",
        footer: "HAS_PrepperDisk · This page works offline and can be printed.",
      },
    },
    reader: {
      tr: {
        skip: "İçeriğe geç",
        bar: "Okuyucu çubuğu",
        tSystem: "◐ Sistem",
        tDark: "● Koyu",
        tLight: "○ Açık",
        home: "Ana sayfa",
        library: "Kütüphane",
        book: "Kaynağın başı",
        all: "Tüm kaynaklar",
        search: "Ara",
        random: "Rastgele",
        ph: "Bu kaynakta ara…",
        phAll: "Tüm kaynaklarda ara…",
        phLang: "{lang} kaynaklarda ara…",
        slang: "Arama dili",
        langNames: { tur: "Türkçe", eng: "İngilizce", mul: "Çok dilli" },
        none: "Cihazda henüz kaynak yok. İçerik yönetim panelinden indirilebilir.",
        noKiwix: "Kütüphaneye ulaşılamadı.",
        libFallback: "Kitaplık sayfası bu tarayıcıda açılamadı. Cihazdaki kaynaklar:",
      },
      en: {
        skip: "Skip to content",
        bar: "Reader bar",
        tSystem: "◐ System",
        tDark: "● Dark",
        tLight: "○ Light",
        home: "Home",
        library: "Library",
        book: "Source start",
        all: "All sources",
        search: "Search",
        random: "Random",
        ph: "Search this source…",
        phAll: "Search all sources…",
        phLang: "Search {lang} sources…",
        slang: "Search language",
        langNames: { tur: "Turkish", eng: "English", mul: "multilingual" },
        none: "No sources on this device yet. Content can be downloaded from the admin panel.",
        noKiwix: "Could not reach the library.",
        libFallback: "The library page could not be shown in this browser. Sources on this device:",
      },
    },
    admin: {
      tr: {
        tSystem: "Tema: Sistem",
        tDark: "Tema: Koyu",
        tLight: "Tema: Açık",
        title: "Yönetim",
        skip: "İçeriğe geç",
        jobLog: "İş çıktısı",
        latest: "güncel sürüm",
        newVersion: "Yeni sürüm var",
        home: "Ana sayfa",
        logout: "çıkış",
        setup: "İlk kurulum",
        setupHelp:
          "Yönetici hesabını oluşturun. Kurulum kodu kutunun kayıtlarında yazar: Docker'da <code>docker compose logs has</code>, kutuda <code>sudo has-admin setup-code</code>.",
        code: "Kurulum kodu",
        user: "Kullanıcı adı",
        password: "Şifre",
        newPassword: "Şifre (en az 10 karakter)",
        repeat: "Şifre (tekrar)",
        create: "Hesabı oluştur",
        login: "Giriş",
        forgot:
          "Şifreyi unuttuysanız: Docker'da <code>docker compose exec has has-admin reset-password &lt;ad&gt;</code>, kutuda <code>sudo has-admin reset-password &lt;ad&gt;</code>.",
        status: "Durum",
        content: "İçerik",
        download: "Seçilenleri indir",
        verify: "Hepsini doğrula",
        verifySel: "Seçilenleri doğrula",
        chooseVerify: "Doğrulamak için cihazda olan içerik seçin.",
        delSel: "Seçilenleri sil",
        chooseDelete: "Silmek için cihazda olan içerik seçin.",
        onDeviceCount: "cihazda",
        selectGroup: "Bu gruptakilerin hepsini seç",
        langs: { tr: "Türkçe", en: "İngilizce", mul: "Çok dilli" },
        otherLang: "Diğer",
        contentHelp:
          "Liste: <code>config/content.conf</code>. İndirme yarıda kalırsa tekrar başlatın, kaldığı yerden sürer.",
        item: "İçerik",
        note: "Not",
        onDevice: "Cihazda",
        job: "İş",
        stop: "Durdur",
        noJob: "Henüz iş çalışmadı.",
        disk: "Disk",
        used: "dolu",
        free: "boş",
        total: "toplam",
        files: "dosya",
        services: "Servisler",
        service: "Servis",
        state: "Durum",
        installed: "Kurulu",
        notInstalled: "Kurulu değil",
        checked: "Son kontrol",
        yes: "var",
        no: "yok",
        del: "Sil",
        cancel: "Vazgeç",
        delTitle: "Silme onayı",
        delQuestion: "Silinecek dosya:",
        delQuestionMany: "Silinecek dosyalar:",
        delHelp: "Bu işlem geri alınamaz. Onaylamak için şifrenizi girin.",
        running: "çalışıyor",
        done: "bitti",
        error: "hata",
        mismatch: "Şifreler aynı değil.",
        choose: "İndirilecek içeriği seçin.",
        jobs: { download: "İndirme", verify: "Doğrulama", library: "Kütüphane yenileme" },
        dlStarted: "İndirme başladı: {n} içerik. İlerleme İş bölümünde.",
        jobDone: "{job} bitti.",
        jobFailed: "{job} hata ile bitti (çıkış {code}). Ayrıntı İş bölümünde.",
        close: "Kapat",
        rowQueued: "Sırada",
        rowDownloading: "İndiriliyor",
        rowDone: "İndirildi",
        rowFailed: "İndirilemedi (ayrıntı İş bölümünde)",
        errors: {
          json_required: "İstek JSON olmalı.",
          cross_origin: "Farklı bir siteden gelen istek reddedildi.",
          login_required: "Giriş yapın.",
          setup_done: "Kurulum zaten yapılmış.",
          bad_request: "Geçersiz istek.",
          wrong_setup_code: "Kurulum kodu yanlış.",
          wrong_login: "Kullanıcı adı ya da şifre yanlış.",
          wrong_password: "Şifre yanlış.",
          too_many_attempts: "Çok fazla deneme. {wait} sn sonra tekrar deneyin.",
          content_unreadable: "İçerik listesi okunamadı.",
          choose_content: "İndirilecek içeriği seçin.",
          not_in_list: "Bu içerik listede yok.",
          invalid_file: "Geçersiz dosya adı.",
          file_not_found: "Dosya bulunamadı.",
          busy: "Başka bir iş çalışıyor; bitmesini bekleyin.",
          invalid_name: "Kullanıcı adı 2-32 karakter olmalı: harf, rakam, . _ -",
          short_password: "Şifre en az 10 karakter olmalı.",
          server_error: "Sunucu hatası.",
        },
      },
      en: {
        tSystem: "Theme: System",
        tDark: "Theme: Dark",
        tLight: "Theme: Light",
        title: "Admin",
        skip: "Skip to content",
        jobLog: "Job output",
        latest: "latest",
        newVersion: "New version available",
        home: "Homepage",
        logout: "log out",
        setup: "First-run setup",
        setupHelp:
          "Create the admin account. The setup code is in the box's logs: <code>docker compose logs has</code> with Docker, <code>sudo has-admin setup-code</code> on the box.",
        code: "Setup code",
        user: "User name",
        password: "Password",
        newPassword: "Password (at least 10 characters)",
        repeat: "Password (again)",
        create: "Create account",
        login: "Log in",
        forgot:
          "Forgot the password: <code>docker compose exec has has-admin reset-password &lt;name&gt;</code> with Docker, <code>sudo has-admin reset-password &lt;name&gt;</code> on the box.",
        status: "Status",
        content: "Content",
        download: "Download selected",
        verify: "Verify all",
        verifySel: "Verify selected",
        chooseVerify: "Choose content that is on the device to verify.",
        delSel: "Delete selected",
        chooseDelete: "Choose content that is on the device to delete.",
        onDeviceCount: "on device",
        selectGroup: "Select everything in this group",
        langs: { tr: "Turkish", en: "English", mul: "Multilingual" },
        otherLang: "Other",
        contentHelp: "List: <code>config/content.conf</code>. If a download stops, start it again; it resumes.",
        item: "Item",
        note: "Note",
        onDevice: "On device",
        job: "Job",
        stop: "Stop",
        noJob: "No job has run yet.",
        disk: "Disk",
        used: "used",
        free: "free",
        total: "total",
        files: "files",
        services: "Services",
        service: "Service",
        state: "State",
        installed: "Installed",
        notInstalled: "Not installed",
        checked: "Last check",
        yes: "yes",
        no: "no",
        del: "Delete",
        cancel: "Cancel",
        delTitle: "Confirm delete",
        delQuestion: "File to delete:",
        delQuestionMany: "Files to delete:",
        delHelp: "This cannot be undone. Enter your password to confirm.",
        running: "running",
        done: "done",
        error: "error",
        mismatch: "Passwords do not match.",
        choose: "Choose content to download.",
        jobs: { download: "Download", verify: "Verification", library: "Library rebuild" },
        dlStarted: "Download started: {n} items. Progress is in the Job section.",
        jobDone: "{job} finished.",
        jobFailed: "{job} ended with an error (exit {code}). Details in the Job section.",
        close: "Close",
        rowQueued: "Queued",
        rowDownloading: "Downloading",
        rowDone: "Downloaded",
        rowFailed: "Failed (details in the Job section)",
        errors: {
          json_required: "The request must be JSON.",
          cross_origin: "A request from another site was refused.",
          login_required: "Please log in.",
          setup_done: "Setup is already done.",
          bad_request: "Bad request.",
          wrong_setup_code: "Wrong setup code.",
          wrong_login: "Wrong user name or password.",
          wrong_password: "Wrong password.",
          too_many_attempts: "Too many attempts. Try again in {wait} s.",
          content_unreadable: "Could not read the content list.",
          choose_content: "Choose content to download.",
          not_in_list: "This item is not in the list.",
          invalid_file: "Invalid file name.",
          file_not_found: "File not found.",
          busy: "Another job is running; wait for it to finish.",
          invalid_name: "User name must be 2-32 characters: letters, digits, . _ -",
          short_password: "Password must be at least 10 characters.",
          server_error: "Server error.",
        },
      },
    },
  };

  // ------------------------------------------------------------ dil / language
  var LOCALE = { tr: "tr-TR", en: "en-GB" };
  var LANGS = Object.keys(TEXT.home);
  var lang =
    (function () {
      try {
        return localStorage.getItem("has-lang");
      } catch (e) {
        return null;
      }
    })() || ((navigator.language || "tr").toLowerCase().indexOf("tr") === 0 ? "tr" : "en");
  if (LANGS.indexOf(lang) < 0) lang = "tr";

  function pick(obj, path) {
    return path.reduce(function (a, k) {
      return a != null && a[k] !== undefined ? a[k] : undefined;
    }, obj);
  }
  // "bölüm.anahtar[.alt]" → seçili dilde metin; yoksa Türkçe, o da yoksa anahtarın kendisi
  // "section.key[.sub]" → text in the selected language; else Turkish, else the key itself
  function t(key) {
    var p = key.split("."),
      sec = TEXT[p[0]] || {},
      rest = p.slice(1);
    var v = pick(sec[lang], rest);
    if (v === undefined) v = pick(sec.tr, rest);
    return v === undefined ? key : v;
  }
  // data-t (metin; data-html varsa HTML), data-tp (placeholder), data-tv (value),
  // data-title (title + aria-label), data-lang düğmeleri (aria-pressed), <html lang>
  // data-t (text; HTML with data-html), data-tp (placeholder), data-tv (value),
  // data-title (title + aria-label), data-lang buttons (aria-pressed), <html lang>
  function apply(section, scope) {
    var r = scope || document,
      s = section + ".";
    if (!root.hasAttribute("data-fixed-lang")) root.lang = lang;
    Array.prototype.forEach.call(r.querySelectorAll("[data-t]"), function (el) {
      var v = t(s + el.getAttribute("data-t"));
      if (el.hasAttribute("data-html")) el.innerHTML = v;
      else el.textContent = v;
    });
    Array.prototype.forEach.call(r.querySelectorAll("[data-tp]"), function (el) {
      el.placeholder = t(s + el.getAttribute("data-tp"));
    });
    Array.prototype.forEach.call(r.querySelectorAll("[data-tv]"), function (el) {
      el.value = t(s + el.getAttribute("data-tv"));
    });
    Array.prototype.forEach.call(r.querySelectorAll("[data-title]"), function (el) {
      var v = t(s + el.getAttribute("data-title"));
      el.title = v;
      el.setAttribute("aria-label", v);
    });
    Array.prototype.forEach.call(document.querySelectorAll("[data-lang]"), function (b) {
      b.setAttribute("aria-pressed", String(b.getAttribute("data-lang") === lang));
    });
  }
  function setLang(l) {
    if (LANGS.indexOf(l) < 0 || l === lang) return;
    lang = l;
    try {
      localStorage.setItem("has-lang", l);
    } catch (e) {}
    document.dispatchEvent(new Event("has-lang"));
  }
  // Dil düğmeleri: sayfada nerede olursa olsun / language buttons, wherever they are on the page
  document.addEventListener("click", function (e) {
    var b = e.target && e.target.closest ? e.target.closest("[data-lang]") : null;
    if (b) setLang(b.getAttribute("data-lang"));
  });
  if (!root.hasAttribute("data-fixed-lang")) root.lang = lang;

  window.HAS = {
    t: t,
    apply: apply,
    setLang: setLang,
    langs: LANGS,
    get lang() {
      return lang;
    },
    get locale() {
      return LOCALE[lang] || LOCALE.tr;
    },
  };
})();
