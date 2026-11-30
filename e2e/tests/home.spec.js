// Ana sayfa ve acil sayfası / homepage and emergency page
const { test, expect } = require('@playwright/test');
const { BOOKS, watchErrors, expectNoHorizontalScroll, themeOf } = require('./common');

test.describe('ana sayfa / homepage', () => {
  test('açılır, telefonda taşmaz, hata yok / opens, fits phones, no errors', async ({ page }) => {
    const errors = watchErrors(page);
    await page.goto('/home/');
    await expect(page.locator('#search')).toBeVisible();
    await expectNoHorizontalScroll(page);
    expect(errors).toEqual([]);
  });

  test('menü kurulu servislere göre / menu follows the installed services', async ({ page }) => {
    await page.goto('/home/');
    await expect(page.locator('a[data-service="kiwix"]')).toBeVisible();
    await expect(page.locator('a[data-service="kiwix"]')).toHaveAttribute('href', '/home/reader.html#library');
    await expect(page.locator('a[data-service="has-admin iiab-admin"]')).toBeVisible();
    // Harita bu imajda yok: menüde görünmemeli / no map in this image: hidden in the menu
    await expect(page.locator('a[data-service="maps"]')).toBeHidden();
  });

  test('kurulu olmayan servis ve kitap bağlantısız / services and books not installed have no link', async ({
    page,
  }) => {
    await page.goto('/home/');
    await page.click('[data-lang="tr"]');
    // Harita bu imajda yok / no map in this image
    const map = page.locator('#forums tr', { hasText: 'Dünya Haritası' });
    await expect(map).toHaveCount(1);
    await expect(map.locator('a.fname')).toHaveCount(0);
    await expect(map).toContainText('Henüz yüklenmedi');
    // Türkçe Vikipedi indirilmedi / Turkish Wikipedia is not downloaded
    const wiki = page.locator('#forums tr', { hasText: 'Vikipedi (Türkçe)' });
    await expect(wiki.locator('a.fname')).toHaveCount(0);
    await expect(wiki).toContainText('Henüz yüklenmedi');
  });

  test('disk uyarısı yalnız sorun varken / the disk warning only when there is a problem', async ({ page }) => {
    await page.goto('/home/');
    await expect(page.locator('#forums td.cat').first()).toBeVisible();
    await expect(page.locator('#disk')).toBeHidden();
    await page.route('**/home/disk.json', (route) =>
      route.fulfill({
        status: 200,
        contentType: 'application/json',
        body: '{"warnings":["/library %95 dolu / 95% full"]}',
      }),
    );
    await page.reload();
    await expect(page.locator('#disk')).toBeVisible();
    await expect(page.locator('#disk')).toContainText('%95 dolu');
  });

  test('boş arama bir yere gitmez / an empty search goes nowhere', async ({ page }) => {
    await page.goto('/home/');
    await page.fill('#q', '   ');
    await page.press('#q', 'Enter');
    await page.waitForTimeout(500);
    await expect(page).toHaveURL(/\/home\/$/);
  });

  test('aramada kurulu kitaplar, arama okuyucuda açılır / installed books in search, results open in the reader', async ({
    page,
  }) => {
    await page.goto('/home/');
    for (const b of BOOKS) await expect(page.locator(`#book option[value="${b}"]`)).toHaveCount(1);
    await page.fill('#q', 'water');
    await page.locator('#search button, #search [type="submit"]').first().click();
    await expect(page).toHaveURL(/\/home\/reader\.html#search\?.*pattern=water/);
  });

  test('kitap bağlantısı okuyucuya gider / book links go to the reader', async ({ page }) => {
    test.skip(!BOOKS.length, 'kitap yok / no books');
    await page.goto('/home/');
    const link = page.locator(`a[href="/home/reader.html#${BOOKS[0]}"]`).first();
    await expect(link).toBeVisible();
    await link.click();
    await expect(page).toHaveURL(new RegExp(`/home/reader\\.html#${BOOKS[0].replace(/\./g, '\\.')}`));
  });

  test('dil: TR ve EN, tüm HAS sayfalarında ortak / language: TR and EN, shared by all HAS pages', async ({ page }) => {
    await page.goto('/home/');
    await page.click('[data-lang="en"]');
    await expect(page.locator('html')).toHaveAttribute('lang', 'en');
    await expect(page.locator('[data-t="emergency"]')).toHaveText('Emergency');
    await expect(page.locator('#forums td.cat').first()).toHaveText('Encyclopedia');
    await expect(page.locator('#book option').first()).toHaveText('Whole library');
    await expect(page.locator('#stats')).toContainText('ready to use');
    await expectNoHorizontalScroll(page);
    await page.reload();
    await expect(page.locator('[data-t="emergency"]')).toHaveText('Emergency');
    // Seçim panelde ve okuyucuda da geçerli / the choice also applies to the panel and the reader
    await page.goto('/admin/');
    await expect(page.locator('html')).toHaveAttribute('lang', 'en');
    await page.goto('/home/reader.html');
    await expect(page.locator('html')).toHaveAttribute('lang', 'en');
    await page.goto('/home/');
    await page.click('[data-lang="tr"]');
    await expect(page.locator('[data-t="emergency"]')).toHaveText('Acil Durum');
    await expect(page.locator('#forums td.cat').first()).toHaveText('Ansiklopedi');
  });

  test('tema: koyu, açık, sistem; yeniden yüklemede kalır / theme: dark, light, system; kept on reload', async ({
    page,
  }) => {
    await page.goto('/home/');
    const select = page.locator('select.theme').first();
    await select.selectOption('dark');
    expect(await themeOf(page)).toBe('dark');
    await page.reload();
    expect(await themeOf(page)).toBe('dark');
    await select.selectOption('light');
    expect(await themeOf(page)).toBe('light');
    // Sistem: cihazın ayarını izler / system follows the device setting
    await select.selectOption('system');
    await page.emulateMedia({ colorScheme: 'dark' });
    await expect.poll(() => themeOf(page)).toBe('dark');
    await page.emulateMedia({ colorScheme: 'light' });
    await expect.poll(() => themeOf(page)).toBe('light');
  });
});

test.describe('acil sayfası / emergency page', () => {
  test('112 görünür, taşmaz, hata yok / shows 112, fits, no errors', async ({ page }) => {
    const errors = watchErrors(page);
    await page.goto('/home/acil.html');
    await expect(page.locator('body')).toContainText('112');
    await expectNoHorizontalScroll(page);
    expect(errors).toEqual([]);
  });

  test('dil: TR ve EN, kaynak satırlarıyla / language: TR and EN, with source lines', async ({ page }) => {
    const errors = watchErrors(page);
    await page.goto('/home/acil.html');
    await page.click('[data-lang="tr"]');
    await expect(page.locator('.l-tr .alarm')).toBeVisible();
    await expect(page.locator('.l-en')).toBeHidden();
    await expect(page.locator('html')).toHaveAttribute('lang', 'tr');
    await page.click('[data-lang="en"]');
    await expect(page.locator('html')).toHaveAttribute('lang', 'en');
    await expect(page.locator('.l-tr')).toBeHidden();
    await expect(page.locator('.l-en .alarm')).toContainText('112');
    await expect(page.locator('#en-water')).toContainText('2 drops per quart or litre');
    await expect(page.locator('#en-during .src')).toContainText('translated from Turkish');
    await expect(page.locator('.skip')).toHaveText('Skip to content');
    // Her bölümün iki dilde de kaynak satırı var / every section has a source line in both languages
    expect(await page.locator('.l-en td.src').count()).toBe(await page.locator('.l-tr td.src').count());
    await expectNoHorizontalScroll(page);
    await page.click('[data-lang="tr"]');
    await expect(page.locator('.l-tr .alarm')).toBeVisible();
    expect(errors).toEqual([]);
  });

  test('yazdırırken dil, tema ve içindekiler gizli / printing hides language, theme and contents', async ({ page }) => {
    await page.goto('/home/acil.html');
    await page.click('[data-lang="tr"]');
    await page.emulateMedia({ media: 'print' });
    await expect(page.locator('.lang')).toBeHidden();
    await expect(page.locator('.l-tr .toc')).toBeHidden();
    await expect(page.locator('.crumb')).toBeHidden();
    // İçerik ve kaynaklar basılır / the content and sources are printed
    await expect(page.locator('.l-tr .alarm')).toBeVisible();
    await expect(page.locator('.l-tr td.src').first()).toBeVisible();
    await expect(page.locator('.l-en')).toBeHidden();
  });

  test('ana sayfadan açılır / opens from the homepage', async ({ page }) => {
    await page.goto('/home/');
    await page.locator('a[href="/home/acil.html"]').first().click();
    await expect(page).toHaveURL(/\/home\/acil\.html$/);
  });
});
