#!/usr/bin/env node
// Fake PC bridge for testing the firmware on real hardware (docs/protocol.md).
// Node 22+ (global WebSocket), no dependencies.
//
//   node tools/fake-bridge.mjs [host]        host defaults to clawd.local
//
// First run pairs: the device shows a 6-digit code, type it here. The token is
// kept in tools/.fake-bridge.json. Then it streams demo data and lets you fire
// events from the keyboard:
//   p  permission request      c  cancel it ("answered in terminal")
//   w  session working          i  idle    a  asks (waiting)    e  session ended
//   d  "done" event             x  error event                   l  limits +10%
//   m  toggle music             u  offer an update               q  quit
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import readline from 'node:readline';

const host = process.argv[2] || 'clawd.local';
const store = join(dirname(fileURLToPath(import.meta.url)), '.fake-bridge.json');
let token = existsSync(store) ? JSON.parse(readFileSync(store, 'utf8')).token : null;
const subs = new Set();
let pct = 37, playing = true, permN = 0, lastPerm = null, pos = 30;
const now = () => Math.floor(Date.now() / 1000);

const rl = readline.createInterface({ input: process.stdin, output: process.stdout });
const ask = (q) => new Promise((r) => rl.question(q, r));

const ws = new WebSocket(`ws://${host}/ws`);
const send = (o) => ws.send(JSON.stringify(o));
const log = (...a) => console.log(new Date().toISOString().slice(11, 19), ...a);

ws.onopen = async () => {
  log('connected to', host);
  if (token) return send({ t: 'hello', token, v: 0 });
  send({ t: 'pair_start' });
  const code = (await ask('Code from the device screen: ')).replace(/\s/g, '');
  send({ t: 'pair', code, name: 'fake-bridge' });
};

ws.onmessage = (ev) => {
  const m = JSON.parse(ev.data);
  log('<-', ev.data);
  if (m.t === 'paired') {
    token = m.token;
    writeFileSync(store, JSON.stringify({ token }));
    send({ t: 'hello', token, v: 0 });
  } else if (m.t === 'welcome') {
    log(`device fw ${m.fw}, name ${m.name}. Keys: p c w i a e d x l m u q`);
    demo();
    setInterval(stream, 2000);
    setInterval(() => send({ t: 'ping' }), 15000);
  } else if (m.t === 'subscribe') {
    subs.clear();
    for (const t of m.topics) subs.add(t);
  } else if (m.t === 'error' && m.code === 'bad_token') {
    log('token rejected — deleting it, run again to pair');
    writeFileSync(store, '{}');
    process.exit(1);
  }
};
ws.onclose = () => { log('closed'); process.exit(0); };
ws.onerror = (e) => log('error', e.message || e);

function demo() {
  send({ t: 'limits', five_hour: { pct, resets_at: now() + 3 * 3600 }, seven_day: { pct: 12, resets_at: now() + 4 * 86400 }, at: now() });
  send({ t: 'session', sid: 's1', project: 'clawd-os', state: 'working', activity: 'Пишу тести…' });
  send({ t: 'tasks', sid: 's1', items: [
    { id: '1', title: 'Прочитати протокол', status: 'completed' },
    { id: '2', title: 'Написати парсер', status: 'in_progress' },
    { id: '3', title: 'Тести', status: 'pending' } ] });
  send({ t: 'stats', day: new Date().toISOString().slice(0, 10), tokens: 52000, sessions: 3, minutes: 95, lines_added: 420, lines_removed: 80 });
  send({ t: 'event', kind: 'done', project: 'clawd-os', text: 'Fake bridge під\'єднався', at: now() });
}

function stream() {
  if (subs.has('pc')) send({ t: 'pc', cpu: 20 + Math.random() * 60, cpu_temp: 55, gpu: 15, gpu_temp: 45, ram: 63, top: 'node' });
  if (subs.has('media')) {
    if (playing) pos = (pos + 2) % 215;
    send({ t: 'media', state: playing ? 'playing' : 'paused', title: 'Щедрик', artist: 'Leontovych', pos, dur: 215, source: 'fake' });
  }
}

readline.emitKeypressEvents(process.stdin);
if (process.stdin.isTTY) process.stdin.setRawMode(true);
process.stdin.on('keypress', (s, key) => {
  if (key && key.ctrl && key.name === 'c') process.exit(0);
  switch (s) {
    case 'p':
      lastPerm = 'p' + ++permN;
      send({ t: 'perm_request', id: lastPerm, sid: 's1', project: 'clawd-os', tool: 'Bash', summary: `npm run migrate #${permN}`, can_always: true });
      break;
    case 'c': if (lastPerm) send({ t: 'perm_cancel', id: lastPerm, reason: 'answered_in_terminal' }); break;
    case 'w': send({ t: 'session', sid: 's1', project: 'clawd-os', state: 'working', activity: 'Рефакторю…' }); break;
    case 'i': send({ t: 'session', sid: 's1', project: 'clawd-os', state: 'idle' }); break;
    case 'a': send({ t: 'session', sid: 's1', project: 'clawd-os', state: 'waiting' }); break;
    case 'e': send({ t: 'session', sid: 's1', state: 'ended' }); break;
    case 'd': send({ t: 'event', kind: 'done', project: 'clawd-os', text: 'Готово: тести зелені', at: now() }); break;
    case 'x': send({ t: 'event', kind: 'error', project: 'clawd-os', text: 'Збірка впала', at: now() }); break;
    case 'l': pct = Math.min(100, pct + 10); send({ t: 'limits', five_hour: { pct, resets_at: now() + 3 * 3600 }, seven_day: { pct: 12, resets_at: now() + 4 * 86400 }, at: now() }); break;
    case 'm': playing = !playing; break;
    case 'u': send({ t: 'update_available', fw: '9.9.9', assets: '1.0.0', notes: 'Тестове оновлення' }); break;
    case 'q': process.exit(0);
  }
});
