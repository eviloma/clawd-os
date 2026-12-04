// End to end: setup against a fake device, hooks and statusline as real processes, uninstall.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { mkdtempSync, mkdirSync, writeFileSync, readFileSync, existsSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { fakeDevice } from './fake-device.mjs';

const CLI = fileURLToPath(new URL('../dist/cli.js', import.meta.url));
const root = mkdtempSync(join(tmpdir(), 'clawd-e2e-'));
const env = {
  ...process.env,
  CLAWD_BRIDGE_HOME: join(root, '.clawd-bridge'),
  CLAUDE_CONFIG_DIR: join(root, 'claude'),
  CLAWD_BRIDGE_PORT: String(47900 + Math.floor(Math.random() * 90)),
};

function run(cli, args, { input = '', onOut } = {}) {
  return new Promise((resolve) => {
    const p = spawn(process.execPath, [cli, ...args], { env });
    let out = '', err = '';
    p.stdout.on('data', (d) => { out += d; onOut?.(out, p); });
    p.stderr.on('data', (d) => (err += d));
    p.on('close', (code) => resolve({ code, out, err }));
    if (input !== null) p.stdin.end(input);
  });
}

const status = async () => {
  try {
    const r = await fetch(`http://127.0.0.1:${env.CLAWD_BRIDGE_PORT}/status`);
    return r.json();
  } catch { return null; }
};

test('setup → hooks → permission → statusline → reconnect → uninstall', async (t) => {
  const dev = fakeDevice();
  const host = await dev.listen();
  const settingsPath = join(env.CLAUDE_CONFIG_DIR, 'settings.json');
  mkdirSync(env.CLAUDE_CONFIG_DIR, { recursive: true });
  const original = {
    theme: 'dark',
    statusLine: { type: 'command', command: 'node -e "process.stdout.write(String(1+1))"' },
  };
  writeFileSync(settingsPath, JSON.stringify(original));
  t.after(async () => {
    await fetch(`http://127.0.0.1:${env.CLAWD_BRIDGE_PORT}/quit`, { method: 'POST' }).catch(() => {});
    await dev.close();
  });

  // setup: type the code only when asked
  let typed = false;
  const setup = await run(CLI, ['setup', '--host', host], {
    input: null,
    onOut: (out, p) => { if (!typed && out.includes('Код з екрана')) { typed = true; p.stdin.end('123 456\n'); } },
  });
  assert.equal(setup.code, 0, setup.out + setup.err);
  assert.match(setup.out, /Готово/);
  const settings = JSON.parse(readFileSync(settingsPath, 'utf8'));
  const cmd = settings.hooks.PermissionRequest[0].hooks[0].command;
  assert.match(cmd, /\.clawd-bridge\/app\/dist\/cli\.js" hook PermissionRequest$/);
  const installed = join(env.CLAWD_BRIDGE_HOME, 'app', 'dist', 'cli.js');
  assert.ok(existsSync(installed));
  assert.ok((await status()).device);

  const hook = (ev, obj) => run(installed, ['hook', ev], { input: JSON.stringify(obj) });
  const base = { session_id: 's1', cwd: join(root, 'my-proj'), permission_mode: 'default', transcript_path: '' };

  // a normal hook reaches the device as a session update
  let from = dev.received.length;
  assert.equal((await hook('UserPromptSubmit', base)).code, 0);
  const sess = await dev.waitFor((m) => m.t === 'session' && m.state === 'working', 3000, from);
  assert.equal(sess.project, 'my-proj');

  // permission answered on the device
  from = dev.received.length;
  const call = { ...base, tool_name: 'Bash', tool_input: { command: 'npm run migrate' } };
  const pending = hook('PermissionRequest', call);
  const req = await dev.waitFor((m) => m.t === 'perm_request', 5000, from);
  assert.equal(req.summary, 'npm run migrate');
  dev.sendAll({ t: 'perm_answer', id: req.id, decision: 'always' });
  const answered = await pending;
  const dec = JSON.parse(answered.out).hookSpecificOutput.decision;
  assert.equal(dec.behavior, 'allow');
  assert.equal(dec.updatedPermissions[0].rules[0].ruleContent, 'npm run migrate');

  // permission answered in the terminal: PostToolUse clears the device and releases the hook silently
  from = dev.received.length;
  const pending2 = hook('PermissionRequest', call);
  const req2 = await dev.waitFor((m) => m.t === 'perm_request', 5000, from);
  await hook('PostToolUse', { ...call, tool_response: {} });
  const cancel = await dev.waitFor((m) => m.t === 'perm_cancel', 3000, from);
  assert.deepEqual(cancel, { t: 'perm_cancel', id: req2.id, reason: 'answered_in_terminal' });
  assert.equal((await pending2).out, '');

  // a question (AskUserQuestion) is not a yes/no: an "asks" notification, the hook returns at once
  from = dev.received.length;
  const ask = { ...base, tool_name: 'AskUserQuestion', tool_input: { questions: [{ question: 'Форматувати картку?', options: [] }] } };
  const asked = await hook('PermissionRequest', ask);
  assert.equal(asked.out, '');
  const note = await dev.waitFor((m) => m.t === 'event' && m.kind === 'asks', 3000, from);
  assert.equal(note.text, 'Форматувати картку?');
  assert.ok(!dev.received.slice(from).some((m) => m.t === 'perm_request'));

  // statusline: limits to the device, the original statusLine output unchanged
  from = dev.received.length;
  const sl = await run(installed, ['statusline'], {
    input: JSON.stringify({ rate_limits: { five_hour: { used_percentage: 41.6, resets_at: 1800000000 } } }),
  });
  assert.equal(sl.out, '2');
  const lim = await dev.waitFor((m) => m.t === 'limits', 3000, from);
  assert.deepEqual(lim.five_hour, { pct: 42, resets_at: 1800000000 });

  // device reboots: the daemon reconnects and resends what it knows
  from = dev.received.length;
  dev.dropAll();
  await dev.waitFor((m) => m.t === 'session' && m.sid === 's1', 8000, from);
  await dev.waitFor((m) => m.t === 'limits', 3000, from);

  // no device: a permission hook returns at once without a decision
  await fetch(`http://127.0.0.1:${env.CLAWD_BRIDGE_PORT}/quit`, { method: 'POST' });
  await new Promise((r) => setTimeout(r, 300));
  const t0 = Date.now();
  const offline = await hook('PermissionRequest', call);
  assert.equal(offline.out, '');
  assert.ok(Date.now() - t0 < 5000);

  // uninstall puts settings back and forgets the device
  const un = await run(CLI, ['uninstall']);
  assert.equal(un.code, 0, un.err);
  assert.deepEqual(JSON.parse(readFileSync(settingsPath, 'utf8')), original);
  assert.ok(dev.unpaired);
  assert.ok(!existsSync(env.CLAWD_BRIDGE_HOME));
});
