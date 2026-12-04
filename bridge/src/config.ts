// Where the bridge keeps its files, and its small JSON config.
import { readFileSync, writeFileSync, mkdirSync, renameSync } from 'node:fs';
import { homedir } from 'node:os';
import { join, dirname } from 'node:path';

/** ~/.clawd-bridge (CLAWD_BRIDGE_HOME overrides it, for tests). */
export const bridgeHome = () => process.env.CLAWD_BRIDGE_HOME || join(homedir(), '.clawd-bridge');
/** ~/.claude, or CLAUDE_CONFIG_DIR like Claude Code itself. */
export const claudeHome = () => process.env.CLAUDE_CONFIG_DIR || join(homedir(), '.claude');

export const configPath = () => join(bridgeHome(), 'config.json');
export const appDir = () => join(bridgeHome(), 'app');
export const logPath = () => join(bridgeHome(), 'daemon.log');

export const DEFAULT_PORT = Number(process.env.CLAWD_BRIDGE_PORT) || 47821;

export interface StatusLineSetting {
  type?: string;
  command?: string;
  [k: string]: unknown;
}

export interface Config {
  host: string;
  token: string;
  port: number;
  /** The user's statusLine before setup wrapped it; null if there was none. */
  statusLine: StatusLineSetting | null;
}

export function loadConfig(): Config | null {
  try {
    const c = JSON.parse(readFileSync(configPath(), 'utf8'));
    return { port: DEFAULT_PORT, statusLine: null, ...c };
  } catch {
    return null;
  }
}

export function saveConfig(c: Config) {
  writeJsonAtomic(configPath(), c);
}

export function readJson(path: string): any {
  try {
    return JSON.parse(readFileSync(path, 'utf8'));
  } catch (e: any) {
    if (e.code === 'ENOENT') return undefined;
    throw new Error(`${path}: ${e.message}`);
  }
}

export function writeJsonAtomic(path: string, value: unknown) {
  mkdirSync(dirname(path), { recursive: true });
  const tmp = path + '.tmp';
  writeFileSync(tmp, JSON.stringify(value, null, 2) + '\n');
  renameSync(tmp, path);
}
