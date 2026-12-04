// `setup` and `uninstall` (D-43, D-75).
import { createInterface } from 'node:readline/promises';
import { copyFileSync, mkdirSync, readdirSync, rmSync, existsSync } from 'node:fs';
import { hostname } from 'node:os';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { pair } from './device.js';
import { install, remove } from './claude-settings.js';
import {
  appDir, bridgeHome, claudeHome, loadConfig, saveConfig, readJson, writeJsonAtomic, DEFAULT_PORT,
} from './config.js';
import { post, spawnDaemonFrom } from './control.js';

const fwd = (p: string) => p.replace(/\\/g, '/');
const settingsPath = () => join(claudeHome(), 'settings.json');

async function reachable(host: string): Promise<boolean> {
  try {
    const r = await fetch(`http://${host}/`, { signal: AbortSignal.timeout(5000) });
    return r.ok;
  } catch {
    return false;
  }
}

export async function setup(hostArg?: string) {
  const rl = createInterface({ input: process.stdin, output: process.stdout });
  try {
    console.log('Clawd bridge — під\'єднання Claude Code до Clawd\n');
    let host = hostArg || loadConfig()?.host || 'clawd.local';
    process.stdout.write(`Шукаю Clawd на ${host}… `);
    while (!(await reachable(host))) {
      console.log('не знайдено.');
      console.log('Clawd і цей ПК мають бути в одній мережі Wi-Fi. IP-адреса є на clawd.local або в лозі пристрою.');
      host = (await rl.question('Адреса Clawd (Enter — спробувати ще раз): ')).trim() || host;
      process.stdout.write(`Шукаю Clawd на ${host}… `);
    }
    console.log('є.');

    console.log('На екрані Clawd з\'явиться 6-значний код.');
    const token = await pair(host, async () => rl.question('Код з екрана: '), hostname());
    console.log('Спарено.');

    // Stop an older daemon before replacing its files.
    const old = loadConfig();
    await post(old?.port ?? DEFAULT_PORT, '/quit', '', 1500).catch(() => null);

    // Hooks must keep working after npx clears its cache: run from our own copy.
    const here = dirname(fileURLToPath(import.meta.url));
    const dist = join(appDir(), 'dist');
    rmSync(appDir(), { recursive: true, force: true });
    mkdirSync(dist, { recursive: true });
    for (const f of readdirSync(here)) if (f.endsWith('.js')) copyFileSync(join(here, f), join(dist, f));
    copyFileSync(join(here, '..', 'package.json'), join(appDir(), 'package.json'));
    const cliPath = join(dist, 'cli.js');
    const cli = `"${fwd(process.execPath)}" "${fwd(cliPath)}"`;

    const sp = settingsPath();
    const before = readJson(sp) ?? {};
    const backup = sp + '.clawd-bridge.bak';
    if (existsSync(sp) && !existsSync(backup)) copyFileSync(sp, backup);
    const { settings, statusLine } = install(before, cli, old?.statusLine ?? null);
    writeJsonAtomic(sp, settings);
    saveConfig({ host, token, port: old?.port ?? DEFAULT_PORT, statusLine });
    console.log(`Хуки і statusLine додано в ${sp}` + (statusLine ? ' (твій statusLine працює як і раніше).' : '.'));

    spawnDaemonFrom(cliPath);
    for (let i = 0; i < 20; i++) {
      await new Promise((r) => setTimeout(r, 500));
      const s = await post(old?.port ?? DEFAULT_PORT, '/status', '', 1000, 'GET').catch(() => null);
      if (s && JSON.parse(s.body || '{}').device) {
        console.log('\nГотово! Clawd на зв\'язку. Перезапусти відкриті сесії Claude Code, щоб вони підхопили хуки.');
        return;
      }
    }
    console.log('\nНалаштовано, але пристрій ще не відповів. Перевір: npx @eviloma/clawd-bridge status');
  } finally {
    rl.close();
  }
}

export async function uninstall() {
  const cfg = loadConfig();
  const sp = settingsPath();
  const s = readJson(sp);
  if (s) {
    const r = remove(s, cfg?.statusLine ?? null);
    if (r.changed) {
      writeJsonAtomic(sp, r.settings);
      console.log(`Хуки прибрано з ${sp}` + (cfg?.statusLine ? ', statusLine повернуто.' : '.'));
    }
  }
  await post(cfg?.port ?? DEFAULT_PORT, '/quit', '', 1500).catch(() => null);
  if (cfg) {
    await fetch(`http://${cfg.host}/api/system`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json', 'X-Clawd-Token': cfg.token },
      body: JSON.stringify({ op: 'unpair' }),
      signal: AbortSignal.timeout(4000),
    }).then(() => console.log('Clawd забув цей ПК.'), () => null);
  }
  await new Promise((r) => setTimeout(r, 300));
  rmSync(bridgeHome(), { recursive: true, force: true });
  console.log('Clawd bridge видалено.');
}
