// Testlerin ortak yardımcıları / helpers shared by the tests
const { expect } = require('@playwright/test');

const USER = process.env.HAS_USER || 'e2e-admin';
const PASS = process.env.HAS_PASS || 'e2e-password-0001';
// prepare.sh'nin indirdiği kitaplar (dosya adı .zim'siz) / books downloaded by prepare.sh (file name without .zim)
const BOOKS = (process.env.HAS_BOOKS || '').split(',').filter(Boolean);

// Sayfanın kendi betik hataları (Kiwix içeriği hariç) / the page's own script errors (not Kiwix content)
function watchErrors(page) {
  const errors = [];
  page.on('pageerror', (e) => errors.push(String(e)));
  page.on('console', (m) => {
    if (m.type() !== 'error') return;
    const url = (m.location() || {}).url || '';
    // Kiwix'in CSP başlığını eski Safari tanımıyor ('allow-downloads'); tarayıcının uyarısı, sayfanın hatası değil.
    // Older Safari does not know a flag in Kiwix's CSP header ('allow-downloads'); a browser warning, not a page error.
    if (/Content Security Policy/.test(m.text())) return;
    if (!url.includes('/kiwix/')) errors.push(`${m.text()} (${url})`);
  });
  return errors;
}

// Sayfa yatay kaymamalı (telefonda en sık bozulan şey) / no horizontal scrolling (what breaks most on phones)
async function expectNoHorizontalScroll(page) {
  const overflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth);
  expect(overflow, 'yatay kaydırma / horizontal overflow (px)').toBeLessThanOrEqual(1);
}

// API ile giriş; çerez sayfanın bağlamına yazılır / log in through the API; the cookie lands in the page context
async function login(page) {
  const r = await page.request.post('/admin/api/login', { data: { user: USER, password: PASS } });
  expect(r.status(), await r.text()).toBe(200);
}

async function themeOf(page) {
  return page.evaluate(() => document.documentElement.dataset.theme || 'light');
}

module.exports = { USER, PASS, BOOKS, watchErrors, expectNoHorizontalScroll, login, themeOf };
