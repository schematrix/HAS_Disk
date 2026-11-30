// HAS okuyucusu: Kiwix içeriği HAS çubuğuyla / HAS reader: Kiwix content with the HAS bar
const { test, expect } = require('@playwright/test');
const { BOOKS, watchErrors, expectNoHorizontalScroll, themeOf } = require('./common');

const frameUrl = (page) =>
  page.evaluate(() => {
    try {
      return document.getElementById('frame').contentWindow.location.href;
    } catch (e) {
      return '';
    }
  });

test.describe('okuyucu, kitaplık olmadan / reader without a library', () => {
  test('Kiwix kataloğu yoksa mesaj, çerçeve gizli / no Kiwix catalog: a message, no frame', async ({ page }) => {
    await page.route('**/kiwix/catalog/**', (route) => route.abort());
    await page.goto('/home/reader.html');
    await expect(page.locator('#msg')).toBeVisible();
    await expect(page.locator('#msg')).toHaveText(/Kütüphaneye ulaşılamadı|Could not reach the library/);
    await expect(page.locator('#frame')).toBeHidden();
  });

  test('cihazda kitap yoksa mesaj, dil seçimi gizli / no books: a message, no language picker', async ({ page }) => {
    await page.route('**/kiwix/catalog/**', (route) =>
      route.fulfill({
        status: 200,
        contentType: 'application/atom+xml',
        body: '<feed xmlns="http://www.w3.org/2005/Atom"></feed>',
      }),
    );
    await page.goto('/home/reader.html');
    await expect(page.locator('#msg')).toHaveText(/henüz kaynak yok|No sources on this device/);
    await expect(page.locator('#frame')).toBeHidden();
    await expect(page.locator('#slang')).toBeHidden();
  });

  test('tek dilde kitap: dil seçimi gizli, aramada filtre yok / one language: no picker, no filter', async ({
    page,
  }) => {
    test.skip(!BOOKS.length, 'kitap yok / no books');
    const b = BOOKS[0];
    const feed = `<feed xmlns="http://www.w3.org/2005/Atom"><entry><title>Tek kitap</title><language>tur</language>
      <link type="text/html" href="/kiwix/content/${b}"/></entry></feed>`;
    await page.route('**/kiwix/catalog/**', (route) =>
      route.fulfill({ status: 200, contentType: 'application/atom+xml', body: feed }),
    );
    await page.goto(`/home/reader.html#${b}`);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${b}`);
    await page.selectOption('#books', '');
    await expect(page.locator('#slang')).toBeHidden();
    await page.fill('#q', 'a');
    await page.press('#q', 'Enter');
    await expect.poll(() => frameUrl(page)).toMatch(/\/kiwix\/search\?/);
    expect(await frameUrl(page)).not.toContain('books.filter.lang');
  });
});

test.describe('okuyucu / reader', () => {
  test.beforeEach(() => test.skip(!BOOKS.length, 'kitap yok / no books (prepare.sh)'));

  test('kitap çerçevede açılır, çubuk telefona sığar / the book opens in the frame, the bar fits phones', async ({
    page,
  }) => {
    const errors = watchErrors(page);
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${BOOKS[0]}`);
    await expect(page.frameLocator('#frame').locator('body')).not.toBeEmpty();
    await expectNoHorizontalScroll(page);
    // Çubuk en fazla iki satır / the bar takes at most two rows
    const barHeight = await page.locator('.bar').evaluate((e) => e.getBoundingClientRect().height);
    expect(barHeight).toBeLessThan(120);
    // İframe görünür alanı kaplar / the frame fills the visible area
    const frameHeight = await page.locator('#frame').evaluate((e) => e.getBoundingClientRect().height);
    expect(frameHeight).toBeGreaterThan(200);
    expect(errors).toEqual([]);
  });

  test('içerikteki bağlantı tıklanır, adres güncellenir / links inside the content work and update the address', async ({
    page,
  }) => {
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${BOOKS[0]}`);
    const frame = page.frameLocator('#frame');
    const link = frame.locator('a[href]:not([href^="http"]):not([href^="#"]):not([href^="mailto"])').first();
    await expect(link).toBeVisible();
    const before = await frameUrl(page);
    await link.click();
    await expect.poll(() => frameUrl(page)).not.toBe(before);
    // Adres çubuğu çerçevedeki sayfayı gösterir / the address bar follows the page in the frame
    await expect.poll(() => page.evaluate(() => location.hash)).toContain(BOOKS[0]);
  });

  test('kaynaklar arası geçiş / switching between sources', async ({ page }) => {
    test.skip(BOOKS.length < 2, 'iki kitap gerekir / needs two books');
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    for (const b of BOOKS) await expect(page.locator(`#books option[value="${b}"]`)).toHaveCount(1);
    await page.selectOption('#books', BOOKS[1]);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${BOOKS[1]}`);
    await expect(page).toHaveURL(new RegExp(`#${BOOKS[1].replace(/\./g, '\\.')}`));
  });

  test('hızlı kaynak değişiminde son seçim kalır / the last choice wins when switching sources quickly', async ({
    page,
  }) => {
    test.skip(BOOKS.length < 2, 'iki kitap gerekir / needs two books');
    // Önceki sayfanın geç gelen yüklemesi yeni seçimi ezmemeli (CI'da iPhone'da bir kez görüldü).
    // A late load of the previous page must not undo the new choice (seen once on the iPhone in CI).
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await expect(page.locator(`#books option[value="${BOOKS[1]}"]`)).toHaveCount(1);
    for (const b of [BOOKS[1], BOOKS[0], BOOKS[1]]) await page.selectOption('#books', b);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${BOOKS[1]}`);
    await expect(page.locator('#books')).toHaveValue(BOOKS[1]);
    await expect(page).toHaveURL(new RegExp(`#${BOOKS[1].replace(/\./g, '\\.')}`));
  });

  test('tüm kaynaklarda arama: farklı dillerde hata yok / searching all sources: no error with several languages', async ({
    page,
  }) => {
    test.skip(BOOKS.length < 2, 'iki dilde kitap gerekir / needs books in two languages');
    // Kiwix farklı dillerdeki kitaplarda birlikte aramayı reddeder (400 "Invalid request"); okuyucu dil filtresi ekler.
    // Kiwix refuses to search books in different languages together (400 "Invalid request"); the reader adds a language filter.
    const statuses = [];
    page.on('response', (r) => {
      if (r.url().includes('/kiwix/search')) statuses.push(r.status());
    });
    await page.goto('/home/reader.html#search?pattern=a');
    await expect.poll(() => frameUrl(page)).toMatch(/\/kiwix\/search\?.*books\.filter\.lang=(tur|eng)/);
    await expect(page.frameLocator('#frame').locator('body')).not.toContainText('Invalid request');
    expect(statuses.length).toBeGreaterThan(0);
    expect(statuses.filter((s) => s >= 400)).toEqual([]);
    await expect(page.locator('#q')).toHaveAttribute('placeholder', /(Türkçe|İngilizce|Turkish|English)/);
  });

  test('arama dili seçimi: yalnız tüm kaynaklarda görünür, seçilen dilde arar / search language: only with all sources, searches in the chosen language', async ({
    page,
  }) => {
    test.skip(BOOKS.length < 2, 'iki dilde kitap gerekir / needs books in two languages');
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${BOOKS[0]}`);
    // Bir kaynak seçiliyken dil seçimi gizli / hidden while a source is selected
    await expect(page.locator('#slang')).toBeHidden();
    await page.selectOption('#books', '');
    await expect(page.locator('#slang')).toBeVisible();
    const langs = await page.locator('#slang option').evaluateAll((o) => o.map((x) => x.value));
    expect(langs.length).toBeGreaterThan(1);
    for (const l of langs) {
      await page.selectOption('#slang', l);
      await page.fill('#q', 'a');
      await page.press('#q', 'Enter');
      await expect.poll(() => frameUrl(page)).toContain(`books.filter.lang=${l}`);
      await expect(page.frameLocator('#frame').locator('body')).not.toContainText('Invalid request');
    }
  });

  test('arama çerçevede, seçili kaynakta / search runs in the frame, in the selected source', async ({ page }) => {
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${BOOKS[0]}`);
    await page.fill('#q', 'water');
    await page.press('#q', 'Enter');
    await expect.poll(() => frameUrl(page)).toMatch(/\/kiwix\/search\?.*pattern=water/);
    expect(await frameUrl(page)).toContain(`books.name=${BOOKS[0]}`);
  });

  test('rastgele sayfa / random page', async ({ page }) => {
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await expect.poll(() => frameUrl(page)).toContain(`/kiwix/content/${BOOKS[0]}`);
    const before = await frameUrl(page);
    await page.click('#random');
    await expect.poll(() => frameUrl(page)).not.toBe(before);
    expect(await frameUrl(page)).toContain(`/kiwix/content/${BOOKS[0]}`);
  });

  test('ana sayfa düğmesi / home button', async ({ page }) => {
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await page.click('.bar a.home');
    await expect(page).toHaveURL(/\/home\/$/);
  });

  test('dil: TR ve EN / language: TR and EN', async ({ page }) => {
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await page.click('[data-lang="en"]');
    await expect(page.locator('html')).toHaveAttribute('lang', 'en');
    await expect(page.locator('#books option').first()).toHaveText(/all/i);
    await page.click('[data-lang="tr"]');
    await expect(page.locator('html')).toHaveAttribute('lang', 'tr');
  });

  test('tema seçimi / theme choice', async ({ page }) => {
    await page.goto(`/home/reader.html#${BOOKS[0]}`);
    await page.selectOption('#theme', 'dark');
    expect(await themeOf(page)).toBe('dark');
    await page.selectOption('#theme', 'light');
    expect(await themeOf(page)).toBe('light');
  });
});

test.describe('kitaplık / library', () => {
  test.beforeEach(() => test.skip(!BOOKS.length, 'kitap yok / no books (prepare.sh)'));

  test('/kiwix/ okuyucunun kitaplığına gider / /kiwix/ goes to the reader library', async ({ page }) => {
    await page.goto('/kiwix/');
    await expect(page).toHaveURL(/\/home\/reader\.html#library/);
    await expect.poll(() => frameUrl(page)).toContain('/kiwix/?has=1');
  });

  test('kitaplıkta kitaba tıklayınca okuyucuda açılır / a book clicked in the library opens in the reader', async ({
    page,
  }, testInfo) => {
    await page.goto('/home/reader.html#library');
    const book = page.frameLocator('#frame').locator('a[href*="viewer#"]').first();
    const drawn = await book.waitFor({ timeout: 15000 }).then(
      () => true,
      () => false,
    );
    if (drawn) {
      await book.click();
    } else {
      // Eski tarayıcı: Kiwix kitaplığı liste çizemedi, okuyucu cihazdaki kaynakları düz liste olarak gösterir.
      // Older browser: Kiwix's library drew no list, the reader shows the sources on the device as a plain list.
      testInfo.annotations.push({
        type: 'note',
        description: 'Kiwix kitaplığı çizilmedi, yedek liste / Kiwix library not drawn, fallback list',
      });
      const fallback = page.locator('#msg ul.fallback a').first();
      await expect(fallback).toBeVisible({ timeout: 20000 });
      await fallback.click();
    }
    await expect(page).not.toHaveURL(/#library/);
    await expect.poll(() => frameUrl(page)).toContain('/kiwix/content/');
  });

  test('koyu temada kitaplık da koyu / the library follows the dark theme', async ({ page }) => {
    await page.goto('/home/reader.html#library');
    await expect.poll(() => frameUrl(page)).toContain('/kiwix/?has=1');
    await page.selectOption('#theme', 'dark');
    await expect
      .poll(() =>
        page.evaluate(() => {
          try {
            return !!document.getElementById('frame').contentDocument.getElementById('has-dark');
          } catch (e) {
            return false;
          }
        }),
      )
      .toBe(true);
  });
});
