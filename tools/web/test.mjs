// Tests the clawd.local web app (firmware/web/index.html) in jsdom against a
// mock of the device API (firmware/src/net/web.cpp). Run: node tools/web/test.mjs
import { readFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { JSDOM, VirtualConsole } from 'jsdom';

const here = dirname(fileURLToPath(import.meta.url));
const html = readFileSync(join(here, '..', '..', 'firmware', 'web', 'index.html'), 'utf8');
let failures = 0;
const check = (ok, what) => { console.log((ok ? 'ok:   ' : 'FAIL: ') + what); if (!ok) failures++; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

function deviceState() {
  const items = [
    [0, 'outfit', 'Шапка Санти', 0, 0, 0], [1, 'outfit', 'Шарф', 8, 0, -1], [5, 'outfit', 'Бант', 12, 0, -1],
    [8, 'outfit', 'Корона', 50, 5, -1], [16, 'room', 'Рослина', 10, 0, -1], [23, 'room', 'Ялинка', 0, 0, 0],
  ].map(([id, kind, name, price, level, season]) => ({ id, kind, name, price, level, season }));
  return {
    settings: { brightness: 70, volume: 50, dnd: false, auto_night: true, night_from: 23, night_to: 7, carousel: [0, 1, 3, 4, 5],
      city: 'Київ', lat: 50.45, lon: 30.52, ics: '', owner: '', bday_d: 0, bday_m: 0, focus: 25, sbreak: 5, lbreak: 15,
      tz_base: 120, tz_dst: true, photo_s: 0 },
    pet: { name: 'Clawd', xp: 340, level: 3, title: 'Помічник', next_xp: 600, cookies: 23, food: 70, mood: 80, energy: 60,
      outfit: -1, owned: (1 << 0) | (1 << 1), room: 0, badges: 3 },
    items,
    badge_list: [{ id: 0, name: 'Перша сесія', hint: 'h' }, { id: 1, name: 'Тиждень поспіль', hint: 'h' }],
    stats: { tokens: 3400000, sessions: 148, streak: 12, best: 19, pomodoros: 37, todos: 9, games: 4, today_tokens: 1, today_xp: 120 },
    todos: [{ id: 1, title: 'Купити <b>ялинку</b>', time: '18:00', done: false }, { id: 2, title: 'Подзвонити', time: '', done: true }],
    alarms: [{ id: 1, h: 7, m: 30, days: 31, on: true, label: '' }],
    sys: { fw: '1.0.0', assets: '-', wifi: true, ssid: 'Home', ip: '192.168.1.42', rssi: -55, sd: true, bridge: false, paired: true,
      bridge_name: 'DESKTOP', heap: 120000, min_heap: 90000, time_valid: true, cal_ok: false, cal_events: 0, weather_ok: true },
    photos: ['p1.jpg'],
  };
}

async function open({ key = 'testkey', state = deviceState() } = {}) {
  const requests = [];
  const errors = [];
  const vc = new VirtualConsole();
  vc.on('jsdomError', (e) => errors.push(String(e.message || e)));
  vc.on('error', (e) => errors.push(String(e)));
  const url = 'http://clawd.local/' + (key ? '?k=' + key : '');
  const dom = new JSDOM(html, {
    url, runScripts: 'dangerously', pretendToBeVisual: true, virtualConsole: vc,
    beforeParse(w) {
      w.confirm = () => true;
      w.scrollTo = () => {};  // not implemented in jsdom
      w.prompt = (q, d) => (q.startsWith('Час') ? '06:45' : 'будні');
      w.HTMLCanvasElement.prototype.getContext = () => null;
      w.fetch = async (path, opts = {}) => {
        const body = opts.body && typeof opts.body === 'string' ? JSON.parse(opts.body) : opts.body;
        const hdr = (opts.headers || {})['X-Clawd-Key'];
        requests.push({ path: String(path), method: opts.method || 'GET', body, key: hdr });
        const json = (o, status = 200) => ({ ok: status < 300, status, json: async () => o });
        if (hdr !== 'testkey') return json({ error: 'key' }, 401);
        if (String(path) === '/api/state') return json(state);
        if (String(path) === '/api/wifi/scan') return json([{ ssid: 'Home <script>', rssi: -40, open: false }, { ssid: 'Guest', rssi: -70, open: true }]);
        if (String(path) === '/api/pet') return json(body.op === 'buy' && body.id === 8 ? { ok: false, why: 'Потрібен рівень 5' } : { ok: true });
        return json({ ok: true });
      };
    },
  });
  await sleep(150);
  return { dom, w: dom.window, d: dom.window.document, requests, errors };
}

const click = (w, el) => el.dispatchEvent(new w.MouseEvent('click', { bubbles: true }));

// ---------------------------------------------------------------- without a key
{
  const { d, errors } = await open({ key: null });
  check(!d.querySelector('#nokey').classList.contains('hide'), 'without a key: "scan the QR on Clawd" is shown');
  check(d.querySelector('#nav').classList.contains('hide'), 'without a key: no navigation');
  check(errors.length === 0, 'without a key: no script errors ' + errors.join('; '));
}

// ---------------------------------------------------------------- with the key
const { w, d, requests, errors } = await open();
check(d.querySelector('#nokey').classList.contains('hide') && !d.querySelector('#ui').classList.contains('hide'), 'with the key: the app is shown');
check(requests.every((r) => r.key === 'testkey'), 'every request carries the key');
check(w.location.search === '', 'the key is removed from the address bar');
check(w.localStorage.getItem('clawd_key') === 'testkey', 'the key is remembered');

// tabs
for (const tab of ['data', 'clawd', 'system', 'device']) {
  click(w, d.querySelector(`nav button[data-go="${tab}"]`));
  const visible = [...d.querySelectorAll('section[data-tab]')].filter((s) => !s.classList.contains('hide')).map((s) => s.dataset.tab);
  check(visible.length === 1 && visible[0] === tab, `tab "${tab}" shows only its section`);
}

// device tab
check(d.querySelectorAll('#carousel .drag').length === 16, 'carousel editor lists all 16 apps');
check(d.querySelectorAll('#carousel .drag:not(.off)').length === 5, 'the 5 carousel apps are on');
check(d.querySelector('#brv').textContent === '70%', 'brightness value is shown');
check(d.querySelectorAll('#night_from option').length === 24, 'night schedule has 24 hours');
const bright = d.querySelector('#brightness');
bright.value = '40';
bright.dispatchEvent(new w.Event('input', { bubbles: true }));
await sleep(450);
check(requests.some((r) => r.path === '/api/settings' && r.body && r.body.brightness === 40), 'moving brightness saves it (debounced)');
const toggles = d.querySelectorAll('#carousel input[data-car]');
toggles[6].checked = true;  // turn an "off" app on
toggles[6].dispatchEvent(new w.Event('change', { bubbles: true }));
await sleep(50);
const car = requests.filter((r) => r.path === '/api/settings' && r.body && r.body.carousel).pop();
check(car && car.body.carousel.length === 6, 'switching an app on adds it to the carousel');
for (const t of d.querySelectorAll('#carousel input[data-car]')) if (t.checked) { t.checked = false; t.dispatchEvent(new w.Event('change', { bubbles: true })); }
await sleep(50);
check(d.querySelector('.toast') && /Хоч один екран/.test(d.body.textContent), 'the carousel cannot become empty');

// data tab
check(d.querySelectorAll('#todos .item').length === 2, 'to-dos are listed');
check(!d.querySelector('#todos b') && d.querySelector('#todos').textContent.includes('<b>ялинку</b>'), 'to-do titles are escaped (no HTML injection)');
d.querySelector('#tdnew').value = 'Нова справа';
d.querySelector('#tdtime').value = '09:15';
click(w, d.querySelector('#tdadd'));
await sleep(50);
check(requests.some((r) => r.path === '/api/todo' && r.body.op === 'add' && r.body.title === 'Нова справа' && r.body.time === '09:15'), 'adding a to-do sends title and time');
click(w, d.querySelector('#todos [data-tg="1"]'));
await sleep(50);
check(requests.some((r) => r.path === '/api/todo' && r.body.op === 'toggle' && r.body.id === 1), 'ticking a to-do toggles it');
click(w, d.querySelector('#aladd'));
await sleep(50);
check(requests.some((r) => r.path === '/api/alarm' && r.body.op === 'add' && r.body.h === 6 && r.body.m === 45 && r.body.days === 31), 'adding an alarm (06:45, weekdays)');
d.querySelector('#ics').value = 'https://calendar.example/a.ics';
click(w, d.querySelector('#icssave'));
await sleep(50);
check(requests.some((r) => r.path === '/api/settings' && r.body.ics === 'https://calendar.example/a.ics'), 'saving the ICS link');
check(d.querySelectorAll('#photos .ph').length === 1 && d.querySelector('#phadd'), 'photos grid with an add tile');
check(/photo\?name=p1_t\.jpg&k=testkey/.test(d.querySelector('#photos .ph').getAttribute('style')), 'photo thumbnails use the _t version and the key');

// clawd tab
check(d.querySelector('#lvl').textContent.includes('Рівень 3'), 'level is shown');
check(d.querySelectorAll('#items .tile').length === 6, 'wardrobe items are listed');
click(w, d.querySelector('#items [data-item="8"]'));
await sleep(80);
check(requests.some((r) => r.path === '/api/pet' && r.body.op === 'buy' && r.body.id === 8), 'tapping a locked item tries to buy it');
check(/Потрібен рівень 5/.test(d.body.textContent), 'the reason is shown when buying fails');
check(d.querySelectorAll('#badges .badge.on').length === 2, 'earned badges are highlighted');

// system tab
click(w, d.querySelector('#wscan'));
await sleep(80);
check(d.querySelectorAll('#wlist .item').length === 2, 'Wi-Fi scan lists networks');
check(!d.querySelector('#wlist script'), 'network names are escaped');
click(w, d.querySelector('#wlist .item'));
check(d.querySelector('#wssid').value === 'Home <script>', 'tapping a network fills its name');
d.querySelector('#wpass').value = 'secret';
click(w, d.querySelector('#wsave'));
await sleep(50);
check(requests.some((r) => r.path === '/api/wifi' && r.body.ssid === 'Home <script>' && r.body.pass === 'secret'), 'joining Wi-Fi sends name and password');
click(w, d.querySelector('#pair'));
await sleep(50);
check(requests.some((r) => r.path === '/api/system' && r.body.op === 'pair'), '"show code" opens pairing on the device');
check(d.querySelector('#bridgenow').textContent.includes('DESKTOP'), 'bridge status shows the paired PC');

check(errors.length === 0, 'no script errors during the whole session' + (errors.length ? ': ' + errors.join('; ') : ''));

console.log(failures ? `${failures} web app check(s) failed` : 'web app tests passed');
process.exit(failures ? 1 : 0);
