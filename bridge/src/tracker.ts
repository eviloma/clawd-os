// Turns Claude Code hook inputs into device messages (docs/protocol.md). Pure, no I/O.

export type Msg = { t: string; [k: string]: unknown };
type SessionState = 'working' | 'idle' | 'waiting' | 'ended';
type Mode = 'plan' | 'normal' | 'auto';
type TaskStatus = 'pending' | 'in_progress' | 'completed';
interface Task { id: string; title: string; status: TaskStatus }
interface Segment { from: number; to: number; kind: 'work' | 'wait' | 'pause' }
interface Session {
  project: string;
  state: SessionState;
  since: number;
  mode?: Mode;
  tasks: Task[];
  day: Segment[];
  transcript?: string;
}

const MAX_TEXT = 120;
const MAX_SEGMENTS = 48;

export const clip = (s: unknown, n = MAX_TEXT) => {
  const t = String(s ?? '').replace(/\s+/g, ' ').trim();
  return t.length > n ? t.slice(0, n - 1) + '…' : t;
};

/** Last path segment of a Windows or POSIX path (the bridge may run on another OS than the path's). */
const baseName = (p: string) => p.split(/[\\/]/).pop() ?? '';

export const projectOf = (cwd: unknown) => (typeof cwd === 'string' && cwd ? baseName(cwd.replace(/[\\/]+$/, '')) : '');

/** Short human description of a tool call: "npm test", "app.cpp", a URL… */
export function toolSummary(tool: string, input: any): string {
  if (!input || typeof input !== 'object') return '';
  if (tool === 'Bash' || tool === 'PowerShell') return clip(input.command);
  const path = input.file_path ?? input.notebook_path ?? input.path;
  if (typeof path === 'string') return clip(baseName(path));
  if (typeof input.url === 'string') return clip(input.url);
  if (typeof input.pattern === 'string') return clip(input.pattern);
  if (typeof input.description === 'string') return clip(input.description);
  if (typeof input.prompt === 'string') return clip(input.prompt);
  return '';
}

export function modeOf(permissionMode: unknown): Mode | undefined {
  switch (permissionMode) {
    case 'plan': return 'plan';
    case 'default': return 'normal';
    case 'acceptEdits':
    case 'bypassPermissions':
    case 'auto':
    case 'dontAsk': return 'auto';
    default: return undefined;
  }
}

const statusOf = (s: unknown): TaskStatus | undefined =>
  s === 'pending' || s === 'in_progress' || s === 'completed' ? s : undefined;

export class Tracker {
  sessions = new Map<string, Session>();
  constructor(private now: () => number = () => Math.floor(Date.now() / 1000)) {}

  /** Messages to send to the device for one hook call. */
  onHook(event: string, input: any): Msg[] {
    const sid = String(input?.session_id ?? '');
    if (!sid) return [];
    const out: Msg[] = [];
    let s = this.sessions.get(sid);
    if (!s) {
      s = { project: projectOf(input.cwd), state: 'idle', since: this.now(), tasks: [], day: [] };
      this.sessions.set(sid, s);
    }
    if (input.cwd) s.project = projectOf(input.cwd);
    if (typeof input.transcript_path === 'string') s.transcript = input.transcript_path;

    const mode = modeOf(input.permission_mode);
    if (mode && mode !== s.mode) {
      s.mode = mode;
      out.push({ t: 'mode', sid, mode });
    }

    const tool = String(input.tool_name ?? '');
    switch (event) {
      case 'SessionStart':
        out.push(...this.setState(sid, s, 'idle', '', true));
        break;
      case 'UserPromptSubmit':
        out.push(...this.setState(sid, s, 'working', 'Думаю…'));
        break;
      case 'PreToolUse': {
        const what = toolSummary(tool, input.tool_input);
        out.push(...this.setState(sid, s, 'working', clip(what ? `${tool}: ${what}` : tool), true));
        break;
      }
      case 'PostToolUse':
        if (this.updateTasks(s, tool, input.tool_input, input.tool_response)) {
          out.push({ t: 'tasks', sid, items: s.tasks });
        }
        if (s.state !== 'working') out.push(...this.setState(sid, s, 'working', ''));
        break;
      case 'PermissionRequest':
        out.push(...this.setState(sid, s, 'waiting', ''));
        break;
      case 'Notification':
        if (input.notification_type === 'permission_prompt') {
          out.push(...this.setState(sid, s, 'waiting', ''));
        } else if (input.notification_type === 'idle_prompt') {
          out.push(...this.setState(sid, s, 'idle', ''));
          out.push({ t: 'event', kind: 'asks', project: s.project, text: clip(input.message || 'Чекаю на тебе'), at: this.now() });
        }
        break;
      case 'Stop':
        out.push(...this.setState(sid, s, 'idle', ''));
        out.push({
          t: 'event', kind: 'done', project: s.project,
          text: clip(input.last_assistant_message || 'Готово'), at: this.now(),
        });
        break;
      case 'StopFailure':
        out.push(...this.setState(sid, s, 'idle', ''));
        out.push({
          t: 'event', kind: 'error', project: s.project,
          text: clip(input.error_message || input.error || 'Помилка'), at: this.now(),
        });
        break;
      case 'SessionEnd':
        out.push(...this.setState(sid, s, 'ended', ''));
        this.sessions.delete(sid);
        break;
    }
    return out;
  }

  /** Work / wait / pause segments of a session today (D-64 day strip). */
  day(sid: string): Segment[] {
    const s = this.sessions.get(sid);
    if (!s) return [];
    return [...s.day, { from: s.since, to: this.now(), kind: kindOf(s.state) }].filter((g) => g.to > g.from);
  }

  /** Everything the device should know after (re)connecting. */
  snapshot(): Msg[] {
    const out: Msg[] = [];
    for (const [sid, s] of this.sessions) {
      out.push({ t: 'session', sid, project: s.project, state: s.state, activity: '' });
      if (s.mode) out.push({ t: 'mode', sid, mode: s.mode });
      if (s.tasks.length) out.push({ t: 'tasks', sid, items: s.tasks });
    }
    return out;
  }

  private setState(sid: string, s: Session, state: SessionState, activity: string, force = false): Msg[] {
    if (s.state === state && !force) return [];
    if (s.state !== state) {
      const t = this.now();
      if (t > s.since) s.day.push({ from: s.since, to: t, kind: kindOf(s.state) });
      if (s.day.length > MAX_SEGMENTS) s.day.splice(0, s.day.length - MAX_SEGMENTS);
      s.since = t;
      s.state = state;
    }
    return [{ t: 'session', sid, project: s.project, state, activity }];
  }

  /** Task plan from TodoWrite / TaskCreate / TaskUpdate (fields read defensively). */
  private updateTasks(s: Session, tool: string, input: any, response: any): boolean {
    if (!input || typeof input !== 'object') return false;
    if (tool === 'TodoWrite' && Array.isArray(input.todos)) {
      s.tasks = input.todos.map((t: any, i: number) => ({
        id: String(t.id ?? i + 1),
        title: clip(t.content ?? t.subject ?? t.title, 80),
        status: statusOf(t.status) ?? 'pending',
      }));
      return true;
    }
    if (tool === 'TaskCreate') {
      const r = typeof response === 'object' && response ? response : {};
      const id = String(r.task?.id ?? r.id ?? r.taskId ?? input.id ?? s.tasks.length + 1);
      const title = clip(input.subject ?? input.title ?? input.description ?? r.task?.subject, 80);
      const existing = s.tasks.find((t) => t.id === id);
      if (existing) existing.title = title;
      else s.tasks.push({ id, title, status: statusOf(input.status) ?? 'pending' });
      return true;
    }
    if (tool === 'TaskUpdate') {
      const id = String(input.taskId ?? input.id ?? '');
      const t = s.tasks.find((x) => x.id === id);
      if (!t) return false;
      if (input.status === 'deleted') s.tasks = s.tasks.filter((x) => x !== t);
      else t.status = statusOf(input.status) ?? t.status;
      if (input.subject) t.title = clip(input.subject, 80);
      return true;
    }
    return false;
  }
}

const kindOf = (state: SessionState): Segment['kind'] =>
  state === 'working' ? 'work' : state === 'waiting' ? 'wait' : 'pause';
