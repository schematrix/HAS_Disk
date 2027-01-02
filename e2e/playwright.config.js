// Tarayıcı testleri (Playwright): ana sayfa, okuyucu, acil sayfası, yönetim paneli; masaüstü ve telefon/tablet.
// Browser tests (Playwright): homepage, reader, emergency page, admin panel; desktop and phone/tablet.
//
// Düz CommonJS nesnesi (defineConfig değil): CI eski Playwright sürümlerini de (1.22'ye kadar) çalıştırır.
// A plain CommonJS object (not defineConfig): CI also runs older Playwright versions (back to 1.22).
//
// Sunucu: e2e/prepare.sh'nin açtığı HAS konteyneri (HAS_URL). Ayrıntı: e2e/README.md
// Server: the HAS container started by e2e/prepare.sh (HAS_URL). Details: e2e/README.md
const { devices } = require('@playwright/test');

// Cihaz adları sürümden sürüme değişir; ilk bulunan kullanılır, hiçbiri yoksa proje atlanır.
// Device names change between versions; the first one found is used, the project is skipped if none exists.
const pick = (...names) => names.map((n) => devices[n]).find(Boolean);

const targets = [
  // masaüstü, üç tarayıcı motoru / desktop, the three engines
  ['desktop-chromium', pick('Desktop Chrome')],
  ['desktop-firefox', pick('Desktop Firefox')],
  ['desktop-webkit', pick('Desktop Safari')],
  // Android telefon ve tablet (Chromium) / Android phone and tablet (Chromium)
  ['android-pixel', pick('Pixel 7', 'Pixel 5')],
  ['android-galaxy-s9', pick('Galaxy S9+')],
  ['android-tablet', pick('Galaxy Tab S4')],
  // iPhone ve iPad (WebKit); iPhone SE 320 px ile en dar ekran / iPhone and iPad (WebKit); iPhone SE is the narrowest at 320 px
  ['iphone-se', pick('iPhone SE')],
  ['iphone-large', pick('iPhone 15 Pro Max', 'iPhone 14 Pro Max', 'iPhone 13 Pro Max', 'iPhone 12 Pro Max')],
  ['ipad-mini', pick('iPad Mini')],
  // Android'de Firefox: Playwright Firefox'ta mobil kipini taklit etmez, telefon genişliği ve UA verilir.
  // Firefox on Android: Playwright does not emulate mobile mode in Firefox, so phone width and UA are set.
  [
    'android-firefox',
    {
      browserName: 'firefox',
      viewport: { width: 360, height: 740 },
      userAgent: 'Mozilla/5.0 (Android 14; Mobile; rv:131.0) Gecko/131.0 Firefox/131.0',
    },
  ],
];

module.exports = {
  testDir: 'tests',
  timeout: 90000,
  expect: { timeout: 15000 },
  forbidOnly: !!process.env.CI,
  retries: process.env.CI ? 1 : 0,
  // Tek sunucu, ortak durum (iş kuyruğu, giriş sınırı): testler sırayla.
  // One server with shared state (job queue, login limit): tests run one at a time.
  workers: 1,
  reporter: process.env.CI ? [['list'], ['github'], ['html', { open: 'never' }]] : [['list']],
  use: {
    baseURL: process.env.HAS_URL || 'http://127.0.0.1:18095',
    trace: 'retain-on-failure',
    screenshot: 'only-on-failure',
  },
  projects: targets.filter(([, device]) => device).map(([name, device]) => ({ name, use: { ...device } })),
};
