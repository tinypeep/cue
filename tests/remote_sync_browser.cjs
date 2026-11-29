// Optional browser regression test (28/11): the phone's subtitle menu follows the PC's automatic
// sync: its switch, "listening", the new delay a moment with "undo", "not sure" only when asked
// here, the delay by hand when it is off or for a subtitle of pictures. Requires playwright and Chromium.
const {chromium} = require('playwright');
const assert = require('assert');
const fs = require('fs'), http = require('http'), path = require('path');
const root = path.join(__dirname, '..'), out = path.join(root, 'build/remote-browser');
fs.mkdirSync(out, {recursive: true});
const html = fs.readFileSync(path.join(root, 'assets/remote/index.html'), 'utf8');
const catalog = JSON.parse(fs.readFileSync(path.join(root, 'i18n/pt-BR.json'), 'utf8'));
const pageHTML = html.replace('<script>', '<script nonce="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa">').replace('/*CUE_BOOT*/', 'window.CUE=' + JSON.stringify({lang: 'pt-BR', strings: catalog}) + ';');
const server = http.createServer((req, res) => {
  if (req.url === '/font.ttf') { res.setHeader('Content-Type', 'font/ttf'); res.end(fs.readFileSync(path.join(root, 'assets/fonts/CueOmni.ttf'))); return; }
  if (req.url.startsWith('/thumb') || req.url.startsWith('/list') || req.url.startsWith('/cover')) { res.statusCode = 404; res.end(); return; }
  res.setHeader('Content-Type', 'text/html'); res.end(pageHTML);
});
const base = {t: 'state', view: 'play', file: 'Twin Peaks - S01E06.mkv', media: 7, pos: 120, dur: 3600, speed: 1, vol: 100, paused: false, ended: false, audioOnly: false,
  sub: {has: true, on: true, delay: 0, sync: 1, ph: 0, undo: false, size: 44, sizeMin: 28, sizeMax: 72, pos: 93, posDefault: 93, posMin: 12, posMax: 97},
  audio: {n: 1, i: 0}, timer: {m: 0, left: 0}, next: '', color: '#a0508f'};
(async () => {
  await new Promise(r => server.listen(8128, '127.0.0.1', r));
  const browser = await chromium.launch({headless: true, executablePath: process.env.CUE_CHROMIUM_PATH || undefined, args: ['--no-sandbox', '--disable-dev-shm-usage']});
  const context = await browser.newContext({viewport: {width: 390, height: 844}, deviceScaleFactor: 2, isMobile: true, hasTouch: true});
  const page = await context.newPage(); const errors = []; page.on('pageerror', e => errors.push(e.message));
  await page.addInitScript(st => {
    localStorage.setItem('cue.token.v2', 'a'.repeat(64));
    window.__sent = [];
    window.WebSocket = class {
      constructor() { this.readyState = 0; setTimeout(() => { this.readyState = 1; this.onopen?.(); this.onmessage?.({data: '{"t":"chal","n":"0123456789abcdef0123456789abcdef"}'}); }, 5); }
      send(data) { const m = JSON.parse(data); window.__sent.push(m); if (m.t === 'auth') { window.__ws = this; setTimeout(() => { this.onmessage?.({data: JSON.stringify({t: 'hello', sid: 'a1b2c3d4e5f60718', pc: 'Cue PC'})}); this.onmessage?.({data: JSON.stringify(st)}); }, 5); } }
      close() { this.readyState = 3; }
    };
  }, base);
  await page.goto('http://127.0.0.1:8128'); await page.waitForTimeout(400);
  const push = async s => { await page.evaluate(s => window.__ws.onmessage({data: JSON.stringify(s)}), s); await page.waitForTimeout(450); };
  const shot = async name => { await page.waitForTimeout(250); await page.screenshot({path: path.join(out, name + '.png')}); };
const rows = () => page.evaluate(() => [...document.querySelectorAll('#rows .row')].map(r => [...r.children].map(c => c.textContent).join(' ').trim()));
  await page.locator('#bMenu').click(); await page.waitForTimeout(200);
  await page.locator('#rows button').first().click(); await page.waitForTimeout(500);
  const S = (sub) => Object.assign({}, base, {sub: Object.assign({}, base.sub, sub)});
  await push(S({sync: 1, ph: 0})); await shot('sync-1-on'); assert.deepEqual(await rows(), ['legenda ligada', 'sincronia automática ligada', 'tamanho 100%', 'posição padrão']);
  await push(S({sync: 1, ph: 1})); await shot('sync-2-listening'); assert.equal((await rows())[1], 'sincronia automática ouvindo'); assert.equal(await page.locator('#rows .listen').count(), 1);
  await push(S({sync: 1, ph: 2, delay: 1.2, undo: true})); await shot('sync-3-set'); assert.deepEqual((await rows()).slice(1, 3), ['sincronia automática +1,2 s', 'desfazer']);
  await push(S({sync: 0, ph: 0, delay: 0})); await page.locator('#rows button').nth(1).click(); await page.waitForTimeout(300); await push(S({sync: 1, ph: 1, delay: 0})); await push(S({sync: 1, ph: 3})); await shot('sync-4-unsure'); assert.equal((await rows())[1], 'sincronia automática sem certeza');
  await push(S({sync: 0, ph: 0, delay: -0.5})); await shot('sync-5-off'); assert.deepEqual((await rows()).slice(1, 3), ['sincronia automática desligada', 'atraso -0,5 s']);
  await push(S({sync: -1, ph: 0, delay: 0})); await shot('sync-6-pictures'); assert.deepEqual(await rows(), ['legenda ligada', 'atraso 0,0 s', 'tamanho 100%', 'posição padrão']);
  // a tap on the switch: what is sent
  await push(S({sync: 1, ph: 0}));
  await page.locator('#rows button').nth(1).click(); await page.waitForTimeout(300);
  const sent = await page.evaluate(() => window.__sent.filter(m => /subsync/.test(m.c || '')).map(m => m.c + ':' + m.v));
  assert.deepEqual(sent, ['subsync:1', 'subsync:0']);
  // an automatic answer not asked here: "not sure" says nothing (after the tap's hold, and 90 s after
  // the last ask: the phone's clock moved on)
  await page.waitForTimeout(2600); await page.evaluate(() => { const n = performance.now; performance.now = () => n.call(performance) + 100000; });
  await push(S({sync: 1, ph: 1})); await push(S({sync: 1, ph: 3}));
  assert.equal((await rows())[1], 'sincronia automática ligada');
  assert.deepEqual(errors, []);
  console.log('remote sync: passed');
  await browser.close(); server.close();
})().catch(e => { console.error(e); process.exit(1); });
