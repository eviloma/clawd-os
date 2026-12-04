#!/usr/bin/env node
// Boots the real ESP32 firmware (env:qemu = env:cyd without Wi-Fi) in
// Espressif's QEMU and drives the bridge protocol over the UART.
//   node tools/qemu-test.mjs            (builds firmware env:qemu first)
// QEMU: https://github.com/espressif/qemu/releases — or set QEMU=path/to/qemu-system-xtensa
// VERBOSE=1 prints the whole serial log.
import { spawn, execFileSync } from 'node:child_process';
import { existsSync, mkdirSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import os from 'node:os';

const fw = join(dirname(fileURLToPath(import.meta.url)), '..', 'firmware');
const QEMU = process.env.QEMU || (process.platform === 'win32' ? 'D:/tools/qemu/qemu/bin/qemu-system-xtensa.exe' : 'qemu-system-xtensa');
const run = (cmd, args) => execFileSync(cmd, args, { cwd: fw, stdio: ['ignore', 'pipe', 'inherit'] }).toString();

console.log('== build env:qemu');
run('pio', ['run', '-e', 'qemu']);
const b = join(fw, '.pio', 'build', 'qemu');
const app0 = join(os.homedir(), '.platformio', 'packages', 'framework-arduinoespressif32', 'tools', 'partitions', 'boot_app0.bin');
mkdirSync(join(fw, 'build'), { recursive: true });
const img = join(fw, 'build', 'qemu-flash.bin');
run('pio', ['pkg', 'exec', '-p', 'tool-esptoolpy', '--', 'esptool.py', '--chip', 'esp32', 'merge_bin', '--fill-flash-size', '4MB',
  '-o', img, '0x1000', join(b, 'bootloader.bin'), '0x8000', join(b, 'partitions.bin'), '0xe000', app0, '0x10000', join(b, 'firmware.bin')]);
if (!existsSync(QEMU)) { console.error('QEMU not found:', QEMU); process.exit(2); }

let q, buf = '', failures = 0;
const waiters = [];
// Starts QEMU on the flash image (which it writes back — state survives restarts).
function boot() {
  buf = '';
  q = spawn(QEMU, ['-nographic', '-machine', 'esp32', '-m', '4M', '-drive', `file=${img},if=mtd,format=raw`]);
  q.stdout.on('data', (d) => {
    buf += d.toString();
    let i;
    while ((i = buf.indexOf('\n')) >= 0) {
      const line = buf.slice(0, i).replace(/\r$/, '');
      buf = buf.slice(i + 1);
      if (process.env.VERBOSE) console.log('  |', line);
      if (/Guru Meditation|Backtrace:|abort\(\)|assert failed/.test(line)) { console.log('CRASH:', line); failures++; }
      for (const w of [...waiters]) if (w.re.test(line)) { waiters.splice(waiters.indexOf(w), 1); w.ok(line.match(w.re)); }
    }
  });
}
const stop = () => new Promise((r) => { q.once('exit', r); q.kill(); });
console.log('== boot in QEMU');
boot();
const expect = (re, ms = 15000) => new Promise((ok, fail) => {
  const w = { re, ok };
  waiters.push(w);
  setTimeout(() => { if (waiters.includes(w)) { waiters.splice(waiters.indexOf(w), 1); fail(new Error('timeout waiting for ' + re)); } }, ms);
});
// Paced like a real 115200-baud link: QEMU's UART model otherwise delivers
// bytes faster than its FIFO drains and drops them (an emulator artefact).
const outq = [];
const pump = setInterval(() => { const m = outq.shift(); if (m) q.stdin.write(m); }, 5);
const send = (o) => outq.push(JSON.stringify(o) + '\n');
const check = (ok, what) => { console.log((ok ? 'ok:   ' : 'FAIL: ') + what); if (!ok) failures++; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const VERBOSE_RESEND = !!process.env.VERBOSE;
const DIAG = /# heap (\d+) min (\d+) screen (-?\d+) time (\d) perms (\d+) first_run (\d)/;

try {
  await expect(/# Clawd OS/, 30000);
  check(true, 'firmware boots and prints its version');
  const d0 = await expect(DIAG, 20000);
  check(+d0[6] === 1, 'a fresh flash starts with the first-run conversation');
  check(+d0[1] > 60000, `free heap after boot ${d0[1]} B (> 60 KB)`);

  send({ t: 'limits', five_hour: { pct: 50, resets_at: 1 } });  // not authenticated → ignored
  send({ t: 'hello', token: 'nope' });
  await expect(/"t":"error","code":"bad_token"/);
  check(true, 'hello with a wrong token is rejected');

  send({ t: 'pair_start' });
  const code = (await expect(/# pair code (\d{6})/))[1];
  send({ t: 'pair', code: code === '000000' ? '111111' : '000000', name: 'x' });
  await expect(/"code":"bad_code"/);
  check(true, 'a wrong pairing code is rejected');
  send({ t: 'pair_start' });
  const code2 = (await expect(/# pair code (\d{6})/))[1];
  send({ t: 'pair', code: code2, name: 'qemu-test' });
  const token = JSON.parse((await expect(/\{"t":"paired".*\}/))[0]).token;
  check(token && token.length === 24, 'pairing returns a 24-char token');
  send({ t: 'hello', token, v: 1 });
  await expect(/"t":"welcome"/);
  check(true, 'hello with the token → welcome');
  send({ t: 'ping' });
  await expect(/\{"t":"pong"\}/);
  check(true, 'ping → pong');

  // burst: 30 pings at once must give 30 pongs (USB bridge sends in bursts)
  let pongs = 0;
  const counter = { re: /{"t":"pong"}/, ok: () => { pongs++; waiters.push(counter); } };
  waiters.push(counter);
  for (let i = 0; i < 30; i++) send({ t: 'ping' });
  await sleep(4000);
  waiters.splice(waiters.indexOf(counter), 1);
  check(pongs === 30, 'a burst of 30 messages gets 30 replies (got ' + pongs + ')');

  const now = 1796126400;
  send({ t: 'time', utc: now });
  send({ t: 'limits', five_hour: { pct: 42, resets_at: now + 9000 }, seven_day: { pct: 61, resets_at: now + 300000 }, at: now });
  send({ t: 'session', sid: 's1', project: 'clawd-os', state: 'working', activity: 'Пишу тести…' });
  send({ t: 'tasks', sid: 's1', items: [{ id: '1', title: 'A', status: 'in_progress' }, { id: '2', title: 'Б', status: 'pending' }] });
  send({ t: 'stats', day: '2026-12-01', tokens: 120000, sessions: 2, minutes: 40 });
  send({ t: 'event', kind: 'done', project: 'clawd-os', text: 'Готово', at: now });
  await sleep(1500);
  send({ t: 'perm_request', id: 'p1', sid: 's1', project: 'clawd-os', tool: 'Bash', summary: 'npm test', can_always: true });
  await sleep(1500);
  // the diagnostics line comes every 5 s; the request may land just after one
  let d1 = await expect(DIAG, 12000);
  // QEMU's UART model sometimes drops a long line (emulator artefact, see the
  // pacing note): resend the same request (same id — idempotent) and look again
  for (let i = 0; i < 3 && +d1[5] !== 1; i++) {
    if (VERBOSE_RESEND) console.log('  (perm_request resent)');
    send({ t: 'perm_request', id: 'p1', sid: 's1', project: 'clawd-os', tool: 'Bash', summary: 'npm test', can_always: true });
    d1 = await expect(DIAG, 12000);
  }
  check(+d1[4] === 1, 'time from the bridge makes the clock valid');
  check(+d1[5] === 1, 'a permission request is queued (overlay shown)');
  send({ t: 'perm_cancel', id: 'p1', reason: 'answered_in_terminal' });
  send({ t: 'session', sid: 's1', state: 'ended' });
  send({ t: 'update_available', fw: '9.9.9', notes: 'test' });
  await sleep(1000);
  const d2 = await expect(DIAG, 12000);
  check(+d2[5] === 0, 'perm_cancel removes the request');
  await sleep(20000);  // let it render, save state and tick for a while
  const d3 = await expect(DIAG, 12000);
  check(+d3[2] > 40000, `minimum free heap ${d3[2]} B (> 40 KB)`);
  check(Math.abs(+d3[1] - +d2[1]) < 8000, `heap is stable (${d2[1]} → ${d3[1]} B)`);

  // ---- power cycle: the state (pairing token) must survive on flash (LittleFS backup, no SD)
  console.log('== restart QEMU on the same flash');
  await stop();
  outq.length = 0;
  boot();
  await expect(/# Clawd OS/, 30000);
  await expect(/# loop: net/, 30000);
  send({ t: 'hello', token, v: 1 });
  await expect(/"t":"welcome"/);
  check(true, 'after a restart the saved token is accepted without pairing again');
} catch (e) {
  console.log('FAIL:', e.message);
  failures++;
} finally {
  clearInterval(pump);
  q.kill();
}
check(failures === 0, 'no crashes');
console.log(failures ? `${failures} problem(s)` : 'QEMU test passed');
process.exit(failures ? 1 : 0);
