#!/usr/bin/env node
// clawd-bridge: Claude Code ↔ Clawd (docs/architecture.md §4).
import { readFileSync } from 'node:fs';
import { loadConfig, DEFAULT_PORT } from './config.js';

const [cmd, arg, ...rest] = process.argv.slice(2);
const version = () => JSON.parse(readFileSync(new URL('../package.json', import.meta.url), 'utf8')).version;
const flag = (name: string) => {
  const all = [arg, ...rest];
  const i = all.indexOf(name);
  return i >= 0 ? all[i + 1] : undefined;
};

const HELP = `clawd-bridge — міст між Claude Code і Clawd

  npx @eviloma/clawd-bridge setup [--host <адреса>]   під'єднати (типово clawd.local)
  npx @eviloma/clawd-bridge status                    чи Clawd на зв'язку
  npx @eviloma/clawd-bridge uninstall                 прибрати все

Службові (їх викликає Claude Code): daemon, hook <подія>, statusline`;

async function main() {
  switch (cmd) {
    case 'setup': {
      const { setup } = await import('./setup.js');
      return setup(flag('--host'));
    }
    case 'uninstall': {
      const { uninstall } = await import('./setup.js');
      return uninstall();
    }
    case 'daemon': {
      const cfg = loadConfig();
      if (!cfg) { console.error('Спершу: npx @eviloma/clawd-bridge setup'); process.exit(1); }
      const { runDaemon } = await import('./daemon.js');
      return runDaemon(cfg);
    }
    case 'hook': {
      const { runHook } = await import('./client.js');
      return runHook(arg ?? '');
    }
    case 'statusline': {
      const { runStatusline } = await import('./client.js');
      return runStatusline();
    }
    case 'status': {
      const cfg = loadConfig();
      if (!cfg) return console.log('Не налаштовано. Запусти: npx @eviloma/clawd-bridge setup');
      const { post } = await import('./control.js');
      const r = await post(cfg.port ?? DEFAULT_PORT, '/status', '', 1500, 'GET').catch(() => null);
      if (!r) return console.log(`Clawd: ${cfg.host}. Фоновий процес не запущено — він стартує з наступною дією Claude Code.`);
      const s = JSON.parse(r.body);
      console.log(`Clawd: ${cfg.host} — ${s.device ? `на зв'язку (прошивка ${s.fw})` : 'немає зв\'язку'}`);
      console.log(`Сесій Claude Code: ${s.sessions}, запитів дозволу в очікуванні: ${s.pending}`);
      return;
    }
    case '--version':
    case '-v':
      return console.log(version());
    default:
      console.log(HELP);
      if (cmd && cmd !== 'help' && cmd !== '--help' && cmd !== '-h') process.exitCode = 1;
  }
}

main().catch((e) => {
  console.error(e?.message ?? e);
  process.exit(1);
});
