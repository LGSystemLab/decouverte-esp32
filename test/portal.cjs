// Exécuter avec Node.js, Playwright et Chromium ou Edge. Aucune carte requise.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { chromium } = require('playwright');

(async () => {
  const browser = await chromium.launch({headless: true, executablePath: process.env.ESP_BROWSER || undefined});
  try {
    const page = await browser.newPage({viewport: {width: 390, height: 844}});
    const problems = [];
    let status = {version: '1.0.0', phase: 'setup', portal: true, storage: true,
      hostname: 'esp32-decouverte', problem: ''};
    let scanCount = 0, submitted;
    const networks = [{ssid: 'Maison', open: false, rssi: -49},
      {ssid: 'Atelier', open: true, rssi: -68},
      {ssid: 'Jardin', open: false, rssi: -81}];
    page.on('pageerror', e => problems.push(e.message));
    page.on('console', message => { if (message.type() === 'error') problems.push(message.text()); });
    await page.route('**/*', async route => {
      const req = route.request();
      const p = new URL(req.url()).pathname;
      if (['/', '/app.js', '/style.css'].includes(p))
        return route.fulfill({path: path.join(__dirname, '../web', p === '/' ? 'index.html' : p.slice(1)),
          headers: {'Content-Security-Policy': "default-src 'self'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"}});
      if (p === '/favicon.ico') return route.fulfill({status: 204});
      if (p === '/api/status') return route.fulfill({json: status});
      assert.equal(req.headers()['x-esp32-portal'], '1');
      if (p === '/api/scan') {
        if (req.method() === 'POST') { scanCount = 0; return route.fulfill({status: 202, json: {}}); }
        return route.fulfill(++scanCount === 1 ? {status: 202, json: {}} : {json: {networks}});
      }
      if (p === '/api/wifi') {
        assert.equal(req.method(), 'POST');
        submitted = req.postDataJSON();
        status.phase = 'testing';
        return route.fulfill({status: 202, json: {}});
      }
      return route.abort();
    });
    const checkWidth = async () => assert.equal(await page.evaluate(() =>
      document.documentElement.scrollWidth <= window.innerWidth), true);
    const snap = async name => {
      if (process.env.ESP_PREVIEW) await page.screenshot({fullPage: true, path: '.pio/' + name + '.png'});
    };
    page.setDefaultTimeout(7500);
    await page.goto('http://esp.test/');
    await page.locator('.network').first().waitFor();
    assert.equal(await page.locator('.network').count(), 3);
    await checkWidth();
    await snap('portail-mobile');
    await page.getByText('Atelier').click();
    assert(await page.locator('#password').isDisabled());
    await page.locator('.network').first().focus();
    await page.keyboard.press('Enter');
    assert(await page.locator('#password').evaluate(el => document.activeElement === el));
    assert.equal(await page.locator('#ssid').inputValue(), 'Maison');
    await page.setViewportSize({width: 1250, height: 850});
    await snap('portail');
    await page.evaluate(() => displayNetworks([{ssid:'<b>SSID non interprété</b>',open:false,rssi:-82}]));
    assert.equal(await page.locator('.network b').count(), 0);
    assert(await page.locator('.network').first().textContent().then(s => s.includes('<b>SSID')));
    await page.evaluate(list => displayNetworks(list), networks);
    await page.locator('summary').click();
    await page.uncheck('#dhcp');
    assert(await page.locator('#ip').isVisible());
    await page.check('#dhcp');
    await page.fill('#password','abcdefgh');
    await page.click('#submit');
    await page.waitForFunction(() => document.getElementById('feedback').textContent.includes('Connexion en cours'));
    assert.equal(submitted.wifi.ssid, 'Maison');
    assert.deepEqual(submitted.network, {dhcp:true});
    status = {...status, phase:'setup', problem:'network'};
    await page.getByText(/Connexion impossible/).waitFor();
    await page.click('#submit');
    await page.getByText(/Connexion en cours/).waitFor();
    status = {...status, phase:'saved', ip:'192.168.1.23', ssid:'Maison',problem:''};
    await page.getByText(/Connexion réussie/).waitFor();
    assert.equal(await page.locator('#password').inputValue(), '');
    status = {...status, portal:false, phase:'online', ticks:1843, uptime:1845, signal:-57,
      webCore:0, mainCore:1, webStack:10312, mainStack:2910, heapFree:165132, heapTotal:281600,
      heapMin:143907, heapBlock:96503, fsUsed:12288, fsTotal:128 * 1024};
    await page.reload();
    await page.locator('#dashboard').waitFor();
    assert.equal(await page.locator('#setup').isVisible(), false);
    assert.equal(await page.locator('#network').textContent(), 'Maison');
    assert.equal(await page.locator('#ramBar').evaluate(el => Math.round(el.value)), 41);
    assert.equal(await page.locator('#fsBar').evaluate(el => el.value), 9.375);
    await page.evaluate(sample => {
      for (let i = 1; i <= 24; ++i) {
        dashboard({...sample, ticks:sample.ticks + 2 * i, uptime:sample.uptime + 2 * i});
      }
    }, status);
    await snap('tableau');
    await page.setViewportSize({width:320,height:680});
    await checkWidth();
    await snap('tableau-mobile');
    status = {...status, portal:true, storage:false, phase:'setup'};
    await page.reload();
    await page.getByText(/LittleFS ne peut pas/).waitFor();
    assert(await page.locator('#submit').isDisabled());
    await checkWidth();
    assert.deepEqual(problems, []);
    console.log('OK - scan, SSID, clavier, DHCP, essai échoué puis réussi, ressources, stockage indisponible et largeurs 320/390/1250.');
  } finally { await browser.close(); }
})().catch(error => { console.error(error); process.exitCode = 1; });
