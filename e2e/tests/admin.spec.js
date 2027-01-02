// Yönetim paneli / admin panel
const { test, expect } = require('@playwright/test');
const { USER, PASS, BOOKS, watchErrors, expectNoHorizontalScroll, login, themeOf } = require('./common');

async function openPanel(page) {
  await login(page);
  await page.goto('/admin/');
  await page.click('[data-lang="tr"]');
  await expect(page.locator('#panel')).toBeVisible();
  await expect(page.locator('h3.grp').first()).toBeVisible();
  // Bildirim yalnız iş başlayınca/bitince görünür / the notice only shows when a job starts or ends
  await expect(page.locator('#toast')).toBeHidden();
}

test.describe('yönetim paneli / admin panel', () => {
  test('arayüzden giriş ve çıkış / log in and out through the page', async ({ page }) => {
    const errors = watchErrors(page);
    await page.goto('/admin/');
    await expect(page.locator('#login')).toBeVisible();
    await expectNoHorizontalScroll(page);
    await page.fill('#login input[name="user"]', USER);
    await page.fill('#login input[name="password"]', PASS);
    await page.click('#login button');
    await expect(page.locator('#panel')).toBeVisible();
    await expect(page.locator('#who')).toContainText(USER);
    await page.click('#out');
    await expect(page.locator('#login')).toBeVisible();
    expect(errors).toEqual([]);
  });

  test('hata metni seçili dilde / error text in the selected language', async ({ page }) => {
    // Sunucu cevabı taklit edilir: gerçek yanlış şifre ortak giriş sınırını tüketirdi.
    // The server answer is mocked: a real wrong password would use up the shared login limit.
    await page.route('**/admin/api/login', (route) =>
      route.fulfill({
        status: 401,
        contentType: 'application/json',
        body: JSON.stringify({ error_code: 'wrong_login', message: 'Wrong user name or password.' }),
      }),
    );
    await page.goto('/admin/');
    await page.click('[data-lang="tr"]');
    await page.fill('#login input[name="user"]', USER);
    await page.fill('#login input[name="password"]', 'yanlis-sifre');
    await page.click('#login button');
    await expect(page.locator('#err')).toHaveText('Kullanıcı adı ya da şifre yanlış.');
    await page.click('[data-lang="en"]');
    await page.click('#login button');
    await expect(page.locator('#err')).toHaveText('Wrong user name or password.');
  });

  test('içerik dile göre gruplu, telefonda taşmaz / content grouped by language, fits phones', async ({ page }) => {
    const errors = watchErrors(page);
    await openPanel(page);
    const groups = page.locator('h3.grp');
    await expect(groups.nth(0)).toContainText('Türkçe');
    await expect(groups.nth(1)).toContainText('İngilizce');
    await expect(groups.nth(0)).toContainText(/\d+\/\d+ cihazda/);
    // Her grubun kendi tablosu var / each group has its own table
    expect(await page.locator('#content table.ct').count()).toBe(await groups.count());
    await page.click('[data-lang="en"]');
    await expect(groups.nth(0)).toContainText('Turkish');
    await expect(groups.nth(1)).toContainText('English');
    await expectNoHorizontalScroll(page);
    expect(errors).toEqual([]);
  });

  test('grup seçimi ve gruplar arası seçim / group select and selection across groups', async ({ page }) => {
    await openPanel(page);
    const trGroup = page.locator('h3.grp').nth(0);
    const trBox = trGroup.locator('input[data-group]');
    const trRows = page.locator('#content table.ct').nth(0).locator('input[data-prefix]');
    const enRows = page.locator('#content table.ct').nth(1).locator('input[data-prefix]');
    const n = await trRows.count();
    expect(n).toBeGreaterThan(1);

    await trBox.check();
    for (let i = 0; i < n; i++) await expect(trRows.nth(i)).toBeChecked();
    // Bir satırı kaldırınca grup kutusu yarım seçili / unchecking one row makes the group box indeterminate
    await trRows.nth(0).uncheck();
    expect(await trBox.evaluate((e) => e.indeterminate)).toBe(true);
    // Aynı anda İngilizceden de seçilebilir / English items can be selected at the same time
    await enRows.nth(0).check();
    expect(await page.locator('#content input[data-prefix]:checked').count()).toBe(n);
    // Yarım seçili kutuya tıklamak hepsini seçer, ikinci tıklama hepsini kaldırır (tarayıcının davranışı).
    // Clicking a half-selected box selects all, a second click clears all (browser behaviour).
    await trBox.click();
    for (let i = 0; i < n; i++) await expect(trRows.nth(i)).toBeChecked();
    await trBox.click();
    for (let i = 0; i < n; i++) await expect(trRows.nth(i)).not.toBeChecked();
    await expect(enRows.nth(0)).toBeChecked();
  });

  test('seçim yenilemede korunur / the selection survives a refresh', async ({ page }) => {
    await openPanel(page);
    const row = page.locator('#content table.ct').nth(1).locator('input[data-prefix]').nth(2);
    await row.check();
    // Dil değiştirmek tabloyu yeniden çizer / switching language redraws the tables
    await page.click('[data-lang="en"]');
    await expect(page.locator('h3.grp').nth(0)).toContainText('Turkish');
    await expect(page.locator('#content table.ct').nth(1).locator('input[data-prefix]').nth(2)).toBeChecked();
  });

  test('seçim yoksa uyarı / a warning without a selection', async ({ page }) => {
    await openPanel(page);
    await page.click('#dl');
    await expect(page.locator('#err')).toHaveText('İndirilecek içeriği seçin.');
    // Yalnız cihazda olmayan seçiliyse doğrulama uyarır / verify warns when nothing selected is on the device
    const missing = page.locator('#content input[data-prefix][data-file=""]').first();
    await missing.check();
    await page.click('#verifySel');
    await expect(page.locator('#err')).toHaveText('Doğrulamak için cihazda olan içerik seçin.');
    await page.click('#delSel');
    await expect(page.locator('#err')).toHaveText('Silmek için cihazda olan içerik seçin.');
    await expect(page.locator('#confirm')).toBeHidden();
  });

  test('seçilenleri doğrula / verify selected', async ({ page }) => {
    test.skip(!BOOKS.length, 'kitap yok / no books');
    await openPanel(page);
    await page.locator(`#content input[data-file="${BOOKS[0]}.zim"]`).check();
    await page.click('#verifySel');
    await expect(page.locator('#err')).toBeHidden();
    await expect(page.locator('#jobname')).toContainText('Doğrulama');
    await expect(page.locator('#jobname')).toContainText('bitti', { timeout: 120000 });
    await expect(page.locator('#log')).toContainText(BOOKS[0]);
    // Seçilmeyen kitap doğrulanmadı / the book that was not selected was not verified
    if (BOOKS[1]) await expect(page.locator('#log')).not.toContainText(BOOKS[1]);
  });

  test('silme onayı penceresi, vazgeç / delete confirmation dialog, cancel', async ({ page }) => {
    test.skip(!BOOKS.length, 'kitap yok / no books');
    await openPanel(page);
    const file = `${BOOKS[0]}.zim`;
    await page.click(`button[data-del="${file}"]`);
    await expect(page.locator('#confirm')).toBeVisible();
    await expect(page.locator('#confirmFile')).toHaveText(file);
    await expect(page.locator('#confirmPw')).toHaveValue('');
    await page.click('#confirmCancel');
    await expect(page.locator('#confirm')).toBeHidden();
    await expect(page.locator(`button[data-del="${file}"]`)).toBeVisible();
  });

  test('indirme başlayınca seçim kalkar / starting a download clears the selection', async ({ page }) => {
    // Gerçek indirme başlatılmaz (ortak iş kuyruğu), sunucu cevabı taklit edilir.
    // No real download is started (shared job queue); the server answer is mocked.
    let sent = null;
    await page.route('**/admin/api/download', (route) => {
      sent = route.request().postDataJSON();
      return route.fulfill({ status: 202, contentType: 'application/json', body: '{"started":true}' });
    });
    await openPanel(page);
    const table = page.locator('#content table.ct').first();
    const boxes = table.locator('input[data-prefix]');
    const group = page.locator('#content input[data-group]').first();
    await group.check();
    await page.click('#dl');
    await expect.poll(() => sent && sent.prefixes.length).toBe(await boxes.count());
    for (let i = 0; i < (await boxes.count()); i++) await expect(boxes.nth(i)).not.toBeChecked();
    await expect(group).not.toBeChecked();
    await expect(page.locator('#toast')).toBeVisible();
    await expect(page.locator('#toastMsg')).toContainText('İndirme başladı');
    await page.click('#toastClose');
    await expect(page.locator('#toast')).toBeHidden();
  });

  test('indirme sürerken satır durumu ve bitince bildirim / row status during a download and a notice at the end', async ({
    page,
  }) => {
    // İş durumu taklit edilir: önce iki içerik indiriliyor/sırada, sonra iş biter.
    // The job state is mocked: first two items downloading/queued, then the job ends.
    await openPanel(page);
    const missing = page.locator('#content input[data-prefix][data-file=""]');
    const [a, b] = [await missing.nth(0).getAttribute('data-prefix'), await missing.nth(1).getAttribute('data-prefix')];
    let calls = 0;
    await page.route('**/admin/api/job', (route) => {
      calls++;
      const running = calls < 3;
      const body = {
        name: 'download',
        items: [a, b],
        running,
        exitCode: 0,
        lines: running
          ? [
              '>> Kiwix kataloğu alınıyor / fetching Kiwix catalog',
              `>> ${a}_2026-01.zim indiriliyor / downloading (1 MB)`,
              '#### 42.5%',
            ]
          : [`OK ${a}_2026-01.zim tamamlandı / done`, `OK ${b}_2026-01.zim tamamlandı / done`],
      };
      return route.fulfill({ status: 200, contentType: 'application/json', body: JSON.stringify(body) });
    });
    await page.evaluate(() => job());
    await expect(page.locator(`[data-jobst="${a}"]`)).toHaveText('İndiriliyor 42.5%');
    await expect(page.locator(`[data-jobst="${b}"]`)).toHaveText('Sırada');
    await expect(page.locator('#toastMsg')).toHaveText('İndirme bitti.', { timeout: 15000 });
    await expect(page.locator(`[data-jobst="${a}"]`)).toBeHidden();
  });

  test('seçilenleri sil penceresi, vazgeç / delete selected dialog, cancel', async ({ page }) => {
    test.skip(!BOOKS.length, 'kitap yok / no books');
    await openPanel(page);
    const files = BOOKS.map((b) => `${b}.zim`);
    for (const f of files) await page.locator(`#content input[data-file="${f}"]`).check();
    // Cihazda olmayan seçim pencereye girmez / a selected item that is not on the device stays out
    await page.locator('#content input[data-prefix][data-file=""]').first().check();
    await page.click('#delSel');
    await expect(page.locator('#confirm')).toBeVisible();
    await expect(page.locator('#confirmQ')).toHaveText(files.length > 1 ? 'Silinecek dosyalar:' : 'Silinecek dosya:');
    await expect(page.locator('#confirmFile')).toHaveText(files.join('\n'));
    await expect(page.locator('#confirmPw')).toHaveValue('');
    await page.click('#confirmCancel');
    await expect(page.locator('#confirm')).toBeHidden();
    for (const f of files) await expect(page.locator(`button[data-del="${f}"]`)).toBeVisible();
  });

  test('iş yokken durdur ve satır durumları gizli / without a running job, Stop and row status are hidden', async ({
    page,
  }) => {
    await page.route('**/admin/api/job', (route) =>
      route.fulfill({
        status: 200,
        contentType: 'application/json',
        body: '{"name":"","running":false,"exitCode":0,"lines":[]}',
      }),
    );
    await openPanel(page);
    await expect(page.locator('#stop')).toBeHidden();
    const rows = page.locator('[data-jobst]');
    for (let i = 0; i < (await rows.count()); i++) await expect(rows.nth(i)).toBeHidden();
  });

  test('silmede yanlış şifre: pencere açık kalır, hata görünür / wrong password on delete: the dialog stays, the error shows', async ({
    page,
  }) => {
    test.skip(!BOOKS.length, 'kitap yok / no books');
    // Gerçek sunucuya yanlış şifre gönderilmez (ortak giriş sınırı); cevap taklit edilir.
    // No wrong password reaches the real server (shared login limit); the answer is mocked.
    await page.route('**/admin/api/delete', (route) =>
      route.fulfill({
        status: 403,
        contentType: 'application/json',
        body: '{"error_code":"wrong_password","message":"Wrong password."}',
      }),
    );
    await openPanel(page);
    const file = `${BOOKS[0]}.zim`;
    await page.click(`button[data-del="${file}"]`);
    await page.fill('#confirmPw', 'yanlis-sifre-123');
    await page.click('#confirmOk');
    await expect(page.locator('#confirmErr')).toBeVisible();
    await expect(page.locator('#confirmErr')).toHaveText('Şifre yanlış.');
    await expect(page.locator('#confirm')).toBeVisible();
    await expect(page.locator('#confirmPw')).toHaveValue('');
    await page.click('#confirmCancel');
    await expect(page.locator(`button[data-del="${file}"]`)).toBeVisible();
  });

  test('kurulum formu: şifreler aynı değilse istek gitmez / setup form: mismatched passwords send nothing', async ({
    page,
  }) => {
    let sent = 0;
    await page.route('**/admin/api/session', (route) =>
      route.fulfill({ status: 200, contentType: 'application/json', body: '{"setup":true,"user":""}' }),
    );
    await page.route('**/admin/api/setup', (route) => {
      sent++;
      return route.fulfill({ status: 500, contentType: 'application/json', body: '{}' });
    });
    await page.goto('/admin/');
    await page.click('[data-lang="tr"]');
    await expect(page.locator('#setup')).toBeVisible();
    await expect(page.locator('#login')).toBeHidden();
    await expect(page.locator('#panel')).toBeHidden();
    await page.fill('#setup input[name="code"]', 'abcde-12345');
    await page.fill('#setup input[name="user"]', 'deneme');
    await page.fill('#setup input[name="password"]', 'sifre-0000000001');
    await page.fill('#setup input[name="password2"]', 'sifre-0000000002');
    await page.locator('#setup button').first().click();
    await expect(page.locator('#err')).toHaveText('Şifreler aynı değil.');
    expect(sent).toBe(0);
  });

  test('oturum düşerse giriş ekranına döner / an expired session returns to the login form', async ({ page }) => {
    await openPanel(page);
    await page.route('**/admin/api/status', (route) =>
      route.fulfill({
        status: 401,
        contentType: 'application/json',
        body: '{"error_code":"login_required","message":"Log in first."}',
      }),
    );
    await page.route('**/admin/api/session', (route) =>
      route.fulfill({ status: 200, contentType: 'application/json', body: '{"setup":false,"user":""}' }),
    );
    await page.evaluate(() => refresh());
    await expect(page.locator('#login')).toBeVisible();
    await expect(page.locator('#panel')).toBeHidden();
  });

  test('tema seçimi / theme choice', async ({ page }) => {
    await openPanel(page);
    await page.selectOption('#theme', 'dark');
    expect(await themeOf(page)).toBe('dark');
    await page.selectOption('#theme', 'light');
    expect(await themeOf(page)).toBe('light');
  });
});
