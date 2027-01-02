// Hangi tarayıcı sürümüyle denendiği rapora yazılır / records which browser version the run used
const { test, expect } = require('@playwright/test');

test('tarayıcı sürümü / browser version', async ({ browser, browserName, page }, testInfo) => {
  const ua = await page.evaluate(() => navigator.userAgent);
  const line = `${testInfo.project.name}: ${browserName} ${browser.version()} (${ua})`;
  console.log(line);
  testInfo.annotations.push({ type: 'browser', description: line });
  expect(browser.version()).toBeTruthy();
});
