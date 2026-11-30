// Erişilebilirlik: axe-core ile WCAG 2.2 A/AA kuralları, her sayfa açık ve koyu temada.
// Accessibility: WCAG 2.2 A/AA rules with axe-core, every page in the light and dark theme.
//
// Kiwix'in içeriği (okuyucudaki çerçeve) HAS'ın değil, denetim dışında tutulur.
// Kiwix's content (the frame in the reader) is not HAS's own and is left out.
const path = require('path');
const { test, expect } = require('@playwright/test');
const { BOOKS, login } = require('./common');

const AXE = path.join(__dirname, '..', 'node_modules', 'axe-core', 'axe.min.js');
const TAGS = ['wcag2a', 'wcag2aa', 'wcag21a', 'wcag21aa', 'wcag22aa'];

async function audit(page, theme) {
  await page.evaluate((t) => window.hasTheme && window.hasTheme(t), theme);
  await page.addScriptTag({ path: AXE });
  const result = await page.evaluate(
    (tags) =>
      window.axe.run(
        { exclude: [['#frame']] },
        { runOnly: { type: 'tag', values: tags }, resultTypes: ['violations'] },
      ),
    TAGS,
  );
  return result.violations.map(
    (v) =>
      `${v.id} (${v.impact}): ${v.help} → ${v.nodes
        .slice(0, 3)
        .map((n) => n.target.join(' '))
        .join(' | ')}`,
  );
}

const pages = [
  { name: 'ana sayfa / homepage', url: '/home/', ready: '#forums td.cat' },
  { name: 'acil / emergency', url: '/home/acil.html', ready: 'body' },
  { name: 'acil, İngilizce / emergency, English', url: '/home/acil.html', ready: 'body', lang: 'en' },
  { name: 'okuyucu / reader', url: () => `/home/reader.html#${BOOKS[0] || 'library'}`, ready: '.bar' },
  { name: 'panel girişi / panel login', url: '/admin/', ready: '#login:not([hidden])' },
  { name: 'panel', url: '/admin/', ready: 'h3.grp', login: true },
];

for (const p of pages) {
  for (const theme of ['light', 'dark']) {
    test(`erişilebilirlik / accessibility: ${p.name}, ${theme}`, async ({ page }) => {
      if (p.login) await login(page);
      await page.goto(typeof p.url === 'function' ? p.url() : p.url);
      await page.waitForSelector(p.ready);
      if (p.lang) await page.click(`[data-lang="${p.lang}"]`);
      const violations = await audit(page, theme);
      expect(violations, violations.join('\n')).toEqual([]);
    });
  }
}

test('klavye: içeriğe atla bağlantısı ve görünür odak / keyboard: skip link and visible focus', async ({
  page,
  browserName,
}) => {
  test.skip(
    browserName === 'webkit',
    'WebKit Tab ile bağlantılara odaklanmaz (Safari varsayılanı) / WebKit does not tab to links by default',
  );
  for (const url of ['/home/', '/home/acil.html', '/admin/']) {
    await page.goto(url);
    await page.keyboard.press('Tab');
    const focused = await page.evaluate(() => {
      const el = document.activeElement;
      const s = getComputedStyle(el);
      return {
        cls: el.className,
        href: el.getAttribute('href'),
        outline: s.outlineStyle !== 'none' && parseFloat(s.outlineWidth) > 0,
      };
    });
    expect(focused.href, `${url}: ilk Tab içeriğe atlar / first Tab is the skip link`).toBe('#main');
    expect(focused.outline, `${url}: odak görünür / focus visible`).toBe(true);
  }
});
