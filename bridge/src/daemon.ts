// Background process: one link to the device, a local HTTP endpoint for hooks and statusline.
import { createServer, type IncomingMessage, type ServerResponse } from 'node:http';
import { appendFileSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { Device } from './device.js';
import { Tracker, projectOf, type Msg } from './tracker.js';
import { StatsScanner } from './stats.js';
import { permRequest, hookOutput, callKey, QUESTION_TOOLS, questionText, type Answer } from './perm.js';
import { PERMISSION_HOOK_TIMEOUT } from './claude-settings.js';
import { claudeHome, logPath, type Config } from './config.js';

/** The daemon gives up before Claude Code kills the hook, so it can clear the device. */
export const PERMISSION_WAIT_MS = (PERMISSION_HOOK_TIMEOUT - 10) * 1000;
const STATS_MS = 60_000;

interface Pending {
  id: string;
  key: string;
  input: any;
  res: ServerResponse;
  timer: NodeJS.Timeout;
}

export function log(s: string) {
  try {
    const p = logPath();
    try { if (statSync(p).size > 1_000_000) writeFileSync(p, ''); } catch {}
    appendFileSync(p, `${new Date().toISOString()} ${s}\n`);
  } catch {}
}

export interface DaemonLink {
  connected: boolean;
  send(m: Msg): boolean;
}

/** All daemon logic without sockets; the device link is injected (tests use a fake). */
export class Bridge {
  tracker = new Tracker();
  stats: StatsScanner;
  pending = new Map<string, Pending>();
  private seq = 0;
  private lastLimits: Msg | null = null;
  private lastStats = '';

  constructor(public device: DaemonLink, projectsDir = join(claudeHome(), 'projects')) {
    this.stats = new StatsScanner(projectsDir);
  }

  /** Device (re)connected: send what it should know. */
  onReady() {
    for (const m of this.tracker.snapshot()) this.device.send(m);
    if (this.lastLimits) this.device.send(this.lastLimits);
    this.lastStats = '';
    this.pushStats();
  }

  onDeviceMessage(m: Msg) {
    if (m.t === 'perm_answer') {
      const p = this.pending.get(String(m.id));
      const d = m.decision;
      if (p && (d === 'allow' || d === 'deny' || d === 'always')) {
        this.finish(p, hookOutput(d as Answer, p.input));
        log(`permission ${p.id}: ${d}`);
      }
    }
    // subscribe, set_mode and the rest are not used by 0.1 (D-76).
  }

  /** Device gone: every waiting hook returns without a decision (terminal dialog stays). */
  onDown() {
    for (const p of [...this.pending.values()]) this.finish(p, null);
  }

  hook(event: string, input: any, res: ServerResponse) {
    for (const m of this.tracker.onHook(event, input)) this.device.send(m);

    if (event === 'PostToolUse' || event === 'Stop' || event === 'SessionEnd') {
      // Answered in the terminal (the hook is never told, spike D-45): clear the device.
      const key = event === 'PostToolUse' ? callKey(input) : null;
      for (const p of [...this.pending.values()]) {
        const sameSession = p.input?.session_id === input?.session_id;
        if (key ? p.key === key : sameSession) {
          this.device.send({ t: 'perm_cancel', id: p.id, reason: 'answered_in_terminal' });
          this.finish(p, null);
        }
      }
    }
    if (event === 'SessionStart' || event === 'Stop' || event === 'SessionEnd') this.pushSessionStats(input);

    if (event !== 'PermissionRequest' || !this.device.connected) return reply(res, null);
    if (QUESTION_TOOLS.has(String(input?.tool_name ?? ''))) {
      // a question, not a yes/no: notify and leave the answer to the terminal
      this.device.send({ t: 'event', kind: 'asks', project: projectOf(input?.cwd), text: questionText(input), at: Math.floor(Date.now() / 1000) });
      return reply(res, null);
    }

    const id = 'p' + ++this.seq;
    const p: Pending = {
      id, key: callKey(input), input, res,
      timer: setTimeout(() => {
        this.device.send({ t: 'perm_cancel', id, reason: 'timeout' });
        this.finish(p, null);
      }, PERMISSION_WAIT_MS),
    };
    this.pending.set(id, p);
    res.on('close', () => {
      if (!this.pending.has(id)) return;
      // Hook process killed (Claude Code timeout or session closed).
      this.device.send({ t: 'perm_cancel', id, reason: 'timeout' });
      this.finish(p, null);
    });
    this.device.send(permRequest(id, input));
  }

  statusline(input: any) {
    const rl = input?.rate_limits;
    if (!rl || typeof rl !== 'object') return;
    const win = (w: any) =>
      w && typeof w.used_percentage === 'number'
        ? { pct: Math.round(w.used_percentage), resets_at: Math.floor(Number(w.resets_at) || 0) }
        : undefined;
    const m: Msg = { t: 'limits', five_hour: win(rl.five_hour), seven_day: win(rl.seven_day), at: Math.floor(Date.now() / 1000) };
    const same = this.lastLimits && JSON.stringify({ ...this.lastLimits, at: 0 }) === JSON.stringify({ ...m, at: 0 });
    this.lastLimits = m;
    if (!same) this.device.send(m);
  }

  pushStats() {
    let s;
    try { s = this.stats.scan(); } catch (e) { return log(`stats: ${e}`); }
    const json = JSON.stringify(s);
    if (json === this.lastStats) return;
    if (this.device.send({ t: 'stats', ...s })) this.lastStats = json;
    for (const sid of this.tracker.sessions.keys()) this.pushSessionStats({ session_id: sid });
  }

  private pushSessionStats(input: any) {
    const sid = String(input?.session_id ?? '');
    const s = this.tracker.sessions.get(sid);
    const tok = this.stats.perSession.get(sid);
    if (!s || !tok) return;
    const hours = Math.max((tok.last - tok.first) / 3_600_000, 1 / 60);
    const dayStart = new Date(new Date().toDateString()).getTime() / 1000;
    this.device.send({
      t: 'session_stats', sid, project: s.project,
      tokens_in: tok.tokens_in, tokens_out: tok.tokens_out,
      per_hour: Math.round((tok.tokens_in + tok.tokens_out) / hours),
      day: this.tracker.day(sid)
        .filter((g) => g.to > dayStart)
        .map((g) => ({ ...g, from: Math.max(g.from, dayStart) })),
    });
  }

  private finish(p: Pending, body: unknown) {
    clearTimeout(p.timer);
    this.pending.delete(p.id);
    reply(p.res, body);
  }

  status() {
    return { device: this.device.connected, sessions: this.tracker.sessions.size, pending: this.pending.size };
  }
}

function reply(res: ServerResponse, body: unknown) {
  if (res.writableEnded || res.destroyed) return;
  if (body == null) {
    res.writeHead(204).end();
  } else {
    res.writeHead(200, { 'Content-Type': 'application/json' }).end(JSON.stringify(body));
  }
}

function readBody(req: IncomingMessage): Promise<any> {
  return new Promise((resolve) => {
    let s = '';
    req.setEncoding('utf8');
    req.on('data', (c) => { s += c; if (s.length > 5_000_000) req.destroy(); });
    req.on('end', () => { try { resolve(s ? JSON.parse(s) : {}); } catch { resolve({}); } });
    req.on('error', () => resolve({}));
  });
}

export function runDaemon(cfg: Config): Promise<void> {
  let bridge: Bridge;
  const device = new Device(cfg.host, cfg.token, {
    onReady: () => bridge.onReady(),
    onMessage: (m) => bridge.onDeviceMessage(m),
    onDown: () => bridge.onDown(),
    log,
  });
  bridge = new Bridge(device);

  const server = createServer(async (req, res) => {
    const url = new URL(req.url ?? '/', 'http://x');
    if (req.method === 'GET' && url.pathname === '/status') {
      return res.writeHead(200, { 'Content-Type': 'application/json' })
        .end(JSON.stringify({ ...bridge.status(), host: cfg.host, fw: device.fw, pid: process.pid }));
    }
    if (req.method !== 'POST') return res.writeHead(404).end();
    const body = await readBody(req);
    if (url.pathname.startsWith('/hook/')) return bridge.hook(url.pathname.slice(6), body, res);
    if (url.pathname === '/statusline') { bridge.statusline(body); return res.writeHead(204).end(); }
    if (url.pathname === '/quit') {
      res.writeHead(204).end();
      log('quit requested');
      device.stop();
      server.close();
      setTimeout(() => process.exit(0), 100);
      return;
    }
    res.writeHead(404).end();
  });

  return new Promise((resolve, reject) => {
    server.once('error', (e: any) => {
      if (e.code === 'EADDRINUSE') { log('another daemon is already running'); resolve(); }
      else reject(e);
    });
    server.listen(cfg.port, '127.0.0.1', () => {
      log(`daemon ${process.pid} on 127.0.0.1:${cfg.port}, device ${cfg.host}`);
      device.start();
      setInterval(() => bridge.pushStats(), STATS_MS);
    });
  });
}
