// Adding and removing the bridge in Claude Code's settings.json (pure functions).
import type { StatusLineSetting } from './config.js';

/** Hook events the bridge listens to. PermissionRequest blocks until the device answers. */
export const HOOK_EVENTS = [
  'SessionStart',
  'SessionEnd',
  'UserPromptSubmit',
  'PreToolUse',
  'PostToolUse',
  'PermissionRequest',
  'Notification',
  'Stop',
  'StopFailure',
] as const;

const WITH_MATCHER = new Set(['PreToolUse', 'PostToolUse', 'PermissionRequest']);
/** Seconds Claude Code waits for the permission hook; the daemon gives up a bit earlier. */
export const PERMISSION_HOOK_TIMEOUT = 120;

/** A command belongs to the bridge if it runs our installed copy. */
export const MARK = '.clawd-bridge';
const ours = (cmd: unknown) => typeof cmd === 'string' && cmd.includes(MARK);

/**
 * Adds the bridge hooks and wraps the statusLine. `saved` is the original statusLine
 * remembered by an earlier setup (used when setup runs again over itself).
 */
export function install(
  settings: any,
  cli: string,
  saved: StatusLineSetting | null = null,
): { settings: any; statusLine: StatusLineSetting | null } {
  const original: StatusLineSetting | null = ours(settings?.statusLine?.command) ? saved : (settings?.statusLine ?? null);
  const s = remove(settings, null).settings;
  s.hooks ??= {};
  for (const ev of HOOK_EVENTS) {
    const entry: any = {
      hooks: [
        {
          type: 'command',
          command: `${cli} hook ${ev}`,
          timeout: ev === 'PermissionRequest' ? PERMISSION_HOOK_TIMEOUT : 10,
        },
      ],
    };
    if (WITH_MATCHER.has(ev)) entry.matcher = '*';
    (s.hooks[ev] ??= []).push(entry);
  }
  s.statusLine = { ...(original ?? {}), type: 'command', command: `${cli} statusline` };
  return { settings: s, statusLine: original };
}

/** Removes every bridge hook; puts back the saved statusLine (or drops ours). */
export function remove(settings: any, savedStatusLine: StatusLineSetting | null): { settings: any; changed: boolean } {
  const s = structuredClone(settings ?? {});
  let changed = false;
  if (s.hooks && typeof s.hooks === 'object') {
    for (const ev of Object.keys(s.hooks)) {
      if (!Array.isArray(s.hooks[ev])) continue;
      const kept = [];
      for (const entry of s.hooks[ev]) {
        const hooks = Array.isArray(entry?.hooks) ? entry.hooks.filter((h: any) => !ours(h?.command)) : entry?.hooks;
        if (Array.isArray(entry?.hooks) && hooks.length !== entry.hooks.length) changed = true;
        if (Array.isArray(hooks) && hooks.length === 0) continue;
        kept.push({ ...entry, hooks });
      }
      if (kept.length) s.hooks[ev] = kept;
      else delete s.hooks[ev];
    }
    if (!Object.keys(s.hooks).length) delete s.hooks;
  }
  if (ours(s.statusLine?.command)) {
    changed = true;
    if (savedStatusLine) s.statusLine = savedStatusLine;
    else delete s.statusLine;
  }
  return { settings: s, changed };
}
