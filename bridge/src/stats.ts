// Daily stats from Claude Code transcripts (~/.claude/projects/**/*.jsonl).
// Internal format, best-effort (D-41 notes): every field is read defensively.
import { openSync, readSync, closeSync, statSync, readdirSync } from 'node:fs';
import { join } from 'node:path';

export interface DayStats {
  day: string;
  tokens: number;
  sessions: number;
  minutes: number;
  lines_added: number;
  lines_removed: number;
}

export interface SessionTokens { tokens_in: number; tokens_out: number; first: number; last: number }

/** Local calendar day "YYYY-MM-DD" of a time. */
export const localDay = (ms: number) => {
  const d = new Date(ms);
  return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`;
};

export class StatsScanner {
  private offsets = new Map<string, number>();
  private seen = new Set<string>();
  private sessionIds = new Set<string>();
  private minuteSet = new Set<number>();
  private agg: DayStats;
  /** Tokens per session (all time seen by this process). */
  perSession = new Map<string, SessionTokens>();

  constructor(private projectsDir: string, private nowMs: () => number = Date.now) {
    this.agg = this.empty(localDay(this.nowMs()));
  }

  private empty(day: string): DayStats {
    return { day, tokens: 0, sessions: 0, minutes: 0, lines_added: 0, lines_removed: 0 };
  }

  /** Reads what was appended to the transcripts since the last call. */
  scan(): DayStats {
    const today = localDay(this.nowMs());
    if (today !== this.agg.day) {
      this.agg = this.empty(today);
      this.seen.clear();
      this.sessionIds.clear();
      this.minuteSet.clear();
    }
    const dayStart = new Date(today + 'T00:00:00').getTime();
    for (const file of listJsonl(this.projectsDir)) {
      let st;
      try { st = statSync(file); } catch { continue; }
      if (st.mtimeMs < dayStart && !this.offsets.has(file)) continue;
      let from = this.offsets.get(file) ?? 0;
      if (st.size < from) from = 0; // file rewritten
      if (st.size === from) continue;
      const { text, end } = readFrom(file, from, st.size);
      this.offsets.set(file, end);
      for (const line of text.split('\n')) if (line) this.line(line, today);
    }
    this.agg.sessions = this.sessionIds.size;
    this.agg.minutes = this.minuteSet.size;
    return { ...this.agg };
  }

  /** One transcript line. Exported through scan(); public for tests. */
  line(raw: string, today: string) {
    let e: any;
    try { e = JSON.parse(raw); } catch { return; }
    const ms = Date.parse(e?.timestamp);
    if (!Number.isFinite(ms)) return;
    const sid = typeof e.sessionId === 'string' ? e.sessionId : '';

    if (e.type === 'assistant' && e.message?.usage) {
      const key = `${e.message.id ?? ''}|${e.requestId ?? ''}`;
      if (key !== '|' && this.seen.has(key)) return;
      if (key !== '|') this.seen.add(key);
      const u = e.message.usage;
      const tin = num(u.input_tokens) + num(u.cache_creation_input_tokens);
      const tout = num(u.output_tokens);
      if (sid) {
        const s = this.perSession.get(sid) ?? { tokens_in: 0, tokens_out: 0, first: ms, last: ms };
        s.tokens_in += tin;
        s.tokens_out += tout;
        s.first = Math.min(s.first, ms);
        s.last = Math.max(s.last, ms);
        this.perSession.set(sid, s);
      }
      if (localDay(ms) !== today) return;
      this.agg.tokens += tin + tout;
    }
    if (localDay(ms) !== today) return;
    if (e.type === 'assistant' || e.type === 'user') {
      if (sid) this.sessionIds.add(sid);
      this.minuteSet.add(Math.floor(ms / 60000));
    }
    const patch = e.toolUseResult?.structuredPatch;
    if (Array.isArray(patch)) {
      for (const hunk of patch) {
        for (const l of Array.isArray(hunk?.lines) ? hunk.lines : []) {
          if (typeof l !== 'string') continue;
          if (l.startsWith('+')) this.agg.lines_added++;
          else if (l.startsWith('-')) this.agg.lines_removed++;
        }
      }
    }
  }
}

const num = (v: unknown) => (typeof v === 'number' && Number.isFinite(v) ? v : 0);

function listJsonl(dir: string): string[] {
  const out: string[] = [];
  let projects: string[];
  try { projects = readdirSync(dir); } catch { return out; }
  for (const p of projects) {
    let files: string[];
    try { files = readdirSync(join(dir, p)); } catch { continue; }
    for (const f of files) if (f.endsWith('.jsonl')) out.push(join(dir, p, f));
  }
  return out;
}

/** Reads [from, size) and keeps an unfinished last line for the next time. */
function readFrom(file: string, from: number, size: number): { text: string; end: number } {
  const fd = openSync(file, 'r');
  try {
    const buf = Buffer.alloc(size - from);
    const n = readSync(fd, buf, 0, buf.length, from);
    const lastNl = buf.lastIndexOf(10, n - 1);
    if (lastNl < 0) return { text: '', end: from };
    return { text: buf.subarray(0, lastNl).toString('utf8'), end: from + lastNl + 1 };
  } finally {
    closeSync(fd);
  }
}
