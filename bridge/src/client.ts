// Short-lived processes Claude Code starts: `hook <event>` and `statusline`.
import { spawnSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadConfig, type Config } from './config.js';
import { PERMISSION_WAIT_MS } from './daemon.js';
import { post, spawnDaemonFrom } from './control.js';

export function readStdin(): string {
  try { return readFileSync(0, 'utf8'); } catch { return ''; }
}

const spawnDaemon = () => spawnDaemonFrom(fileURLToPath(new URL('./cli.js', import.meta.url)));

/** Sends to the daemon; if it is not running, starts it and tries once more. */
async function deliver(cfg: Config, path: string, body: string, timeoutMs: number, retry: boolean) {
  try {
    return await post(cfg.port, path, body, timeoutMs);
  } catch (e: any) {
    if (e?.code !== 'ECONNREFUSED') return null;
    spawnDaemon();
    if (!retry) return null;
    await new Promise((r) => setTimeout(r, 700));
    try { return await post(cfg.port, path, body, timeoutMs); } catch { return null; }
  }
}

export async function runHook(event: string) {
  const input = readStdin();
  const cfg = loadConfig();
  if (!cfg) return; // not set up: stay silent, never break Claude Code
  const isPerm = event === 'PermissionRequest';
  // A freshly started daemon has no device link yet, so a permission request is not retried.
  const r = await deliver(cfg, `/hook/${encodeURIComponent(event)}`, input, isPerm ? PERMISSION_WAIT_MS + 5000 : 3000, !isPerm);
  if (isPerm && r?.status === 200 && r.body) process.stdout.write(r.body);
}

export async function runStatusline() {
  const input = readStdin();
  const cfg = loadConfig();
  if (cfg) await deliver(cfg, '/statusline', input, 1000, false).catch(() => null);
  const original = cfg?.statusLine?.command;
  if (typeof original === 'string' && original.trim()) process.stdout.write(runShell(original, input));
}

/** Runs the user's original statusLine command with the same stdin; returns its stdout unchanged. */
export function runShell(command: string, input: string): string {
  const bash = process.platform === 'win32' ? findGitBash() : null;
  const r = bash
    ? spawnSync(bash, ['-c', command], { input, encoding: 'utf8', windowsHide: true, timeout: 10_000 })
    : spawnSync(command, { input, encoding: 'utf8', shell: true, windowsHide: true, timeout: 10_000 });
  return r.stdout ?? '';
}

/** Claude Code on Windows runs commands in Git Bash; use the same one. */
function findGitBash(): string | null {
  const env = process.env.CLAUDE_CODE_GIT_BASH_PATH;
  if (env && existsSync(env)) return env;
  for (const base of [process.env.ProgramFiles, process.env['ProgramFiles(x86)'], process.env.LOCALAPPDATA && join(process.env.LOCALAPPDATA, 'Programs')]) {
    if (!base) continue;
    const p = join(base, 'Git', 'bin', 'bash.exe');
    if (existsSync(p)) return p;
  }
  return null;
}
