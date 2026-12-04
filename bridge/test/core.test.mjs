// Unit tests of the pure parts (run: npm test).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { mkdtempSync, mkdirSync, writeFileSync, appendFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { install, remove, HOOK_EVENTS } from '../dist/claude-settings.js';
import { Tracker, toolSummary, modeOf } from '../dist/tracker.js';
import { permRequest, hookOutput, alwaysRule, callKey } from '../dist/perm.js';
import { StatsScanner, localDay } from '../dist/stats.js';

const CLI = '"C:/node.exe" "C:/Users/u/.clawd-bridge/app/dist/cli.js"';

test('install adds every hook and wraps an existing statusLine', () => {
  const before = {
    model: 'opus',
    statusLine: { type: 'command', command: 'bash ~/sl.sh', padding: 1 },
    hooks: { Stop: [{ hooks: [{ type: 'command', command: 'say done' }] }] },
  };
  const { settings, statusLine } = install(before, CLI);
  assert.deepEqual(statusLine, before.statusLine);
  assert.equal(settings.statusLine.command, `${CLI} statusline`);
  assert.equal(settings.statusLine.padding, 1);
  assert.equal(settings.model, 'opus');
  for (const ev of HOOK_EVENTS) assert.ok(settings.hooks[ev].some((e) => e.hooks[0].command === `${CLI} hook ${ev}`), ev);
  assert.equal(settings.hooks.Stop.length, 2, 'user hook kept');
  assert.equal(settings.hooks.PermissionRequest[0].hooks[0].timeout, 120);
  assert.equal(settings.hooks.PermissionRequest[0].matcher, '*');
  assert.equal(before.hooks.Stop.length, 1, 'input not mutated');
});

test('setup twice does not duplicate hooks or lose the original statusLine', () => {
  const orig = { type: 'command', command: 'bash ~/sl.sh' };
  const first = install({ statusLine: orig }, CLI);
  const second = install(first.settings, CLI, first.statusLine);
  assert.deepEqual(second.statusLine, orig);
  for (const ev of HOOK_EVENTS) assert.equal(second.settings.hooks[ev].length, 1);
});

test('uninstall restores the settings exactly', () => {
  const before = {
    statusLine: { type: 'command', command: 'bash ~/sl.sh' },
    hooks: { Stop: [{ hooks: [{ type: 'command', command: 'say done' }] }] },
  };
  const { settings, statusLine } = install(before, CLI);
  const r = remove(settings, statusLine);
  assert.ok(r.changed);
  assert.deepEqual(r.settings, before);
  const empty = install({}, CLI);
  assert.deepEqual(remove(empty.settings, empty.statusLine).settings, {});
});

test('tracker: session lifecycle, activity, mode and events', () => {
  let t = 1000;
  const tr = new Tracker(() => t);
  const base = { session_id: 's1', cwd: 'D:\\work\\clawd-os', permission_mode: 'default' };
  let out = tr.onHook('SessionStart', base);
  assert.deepEqual(out.map((m) => m.t), ['mode', 'session']);
  assert.equal(out[1].project, 'clawd-os');
  assert.equal(out[1].state, 'idle');
  t = 1010;
  out = tr.onHook('PreToolUse', { ...base, tool_name: 'Bash', tool_input: { command: 'npm test' } });
  assert.deepEqual(out, [{ t: 'session', sid: 's1', project: 'clawd-os', state: 'working', activity: 'Bash: npm test' }]);
  t = 1030;
  out = tr.onHook('Stop', { ...base, permission_mode: 'plan', last_assistant_message: 'Тести зелені' });
  assert.deepEqual(out.map((m) => m.t), ['mode', 'session', 'event']);
  assert.equal(out[0].mode, 'plan');
  assert.equal(out[2].kind, 'done');
  assert.equal(out[2].text, 'Тести зелені');
  t = 1040;
  assert.deepEqual(tr.day('s1'), [
    { from: 1000, to: 1010, kind: 'pause' },
    { from: 1010, to: 1030, kind: 'work' },
    { from: 1030, to: 1040, kind: 'pause' },
  ]);
  out = tr.onHook('SessionEnd', base);
  assert.equal(out.at(-1).state, 'ended');
  assert.equal(tr.sessions.size, 0);
  assert.deepEqual(tr.onHook('Stop', {}), [], 'no session id → nothing');
});

test('tracker: task plan from TodoWrite and TaskCreate/TaskUpdate', () => {
  const tr = new Tracker(() => 1);
  const base = { session_id: 's1', cwd: '/p' };
  let out = tr.onHook('PostToolUse', {
    ...base, tool_name: 'TodoWrite',
    tool_input: { todos: [{ content: 'Read', status: 'completed' }, { content: 'Write', status: 'in_progress' }] },
  });
  const tasks = out.find((m) => m.t === 'tasks');
  assert.deepEqual(tasks.items, [
    { id: '1', title: 'Read', status: 'completed' },
    { id: '2', title: 'Write', status: 'in_progress' },
  ]);
  const tr2 = new Tracker(() => 1);
  tr2.onHook('PostToolUse', { ...base, tool_name: 'TaskCreate', tool_input: { subject: 'A' }, tool_response: { task: { id: '7' } } });
  out = tr2.onHook('PostToolUse', { ...base, tool_name: 'TaskUpdate', tool_input: { taskId: '7', status: 'completed' } });
  assert.deepEqual(out.find((m) => m.t === 'tasks').items, [{ id: '7', title: 'A', status: 'completed' }]);
  out = tr2.onHook('PostToolUse', { ...base, tool_name: 'TaskUpdate', tool_input: { taskId: 'nope', status: 'completed' } });
  assert.equal(out.find((m) => m.t === 'tasks'), undefined);
});

test('tool summaries and modes', () => {
  assert.equal(toolSummary('Edit', { file_path: 'D:\\os\\src\\app.cpp' }), 'app.cpp');
  assert.equal(toolSummary('WebFetch', { url: 'https://x.dev/a' }), 'https://x.dev/a');
  assert.equal(toolSummary('Bash', { command: 'x'.repeat(300) }).length, 120);
  assert.equal(modeOf('acceptEdits'), 'auto');
  assert.equal(modeOf('weird'), undefined);
});

test('permission: request, answers and the "always" rule', () => {
  const input = { session_id: 's', cwd: '/p/proj', tool_name: 'Bash', tool_input: { command: 'npm run migrate' } };
  assert.deepEqual(permRequest('p1', input), {
    t: 'perm_request', id: 'p1', sid: 's', project: 'proj', tool: 'Bash', summary: 'npm run migrate', can_always: true,
  });
  assert.deepEqual(hookOutput('allow', input), { hookSpecificOutput: { hookEventName: 'PermissionRequest', decision: { behavior: 'allow' } } });
  assert.equal(hookOutput('deny', input).hookSpecificOutput.decision.behavior, 'deny');
  assert.deepEqual(hookOutput('always', input).hookSpecificOutput.decision.updatedPermissions, [
    { type: 'addRules', rules: [{ toolName: 'Bash', ruleContent: 'npm run migrate' }], behavior: 'allow', destination: 'localSettings' },
  ]);
  assert.deepEqual(alwaysRule('WebFetch', { url: 'https://docs.x.dev/a' }), { toolName: 'WebFetch', ruleContent: 'domain:docs.x.dev' });
  assert.equal(alwaysRule('Edit', { file_path: 'a' }), null);
  assert.equal(permRequest('p2', { tool_name: 'Edit', tool_input: { file_path: 'a.ts' } }).can_always, false);
  assert.equal(callKey(input), callKey(structuredClone(input)));
});

test('stats: tokens, sessions, minutes and lines; dedupe and incremental reads', () => {
  const dir = mkdtempSync(join(tmpdir(), 'clawd-stats-'));
  mkdirSync(join(dir, 'proj'));
  const f = join(dir, 'proj', 's1.jsonl');
  const now = Date.now();
  const ts = (min) => new Date(now - min * 60000).toISOString();
  const day = localDay(now);
  const asst = (id, min, inp, out) => JSON.stringify({
    type: 'assistant', sessionId: 's1', requestId: 'r' + id, timestamp: ts(min),
    message: { id, usage: { input_tokens: inp, cache_creation_input_tokens: 10, cache_read_input_tokens: 99999, output_tokens: out } },
  });
  writeFileSync(f, [
    JSON.stringify({ type: 'user', sessionId: 's1', timestamp: ts(0) }),
    asst('m1', 0, 100, 50),
    asst('m1', 0, 100, 50), // same message logged twice
    JSON.stringify({ type: 'user', sessionId: 's1', timestamp: ts(0), toolUseResult: { structuredPatch: [{ lines: ['+a', '+b', '-c', ' d'] }] } }),
    'not json',
    '',
  ].join('\n'));
  const sc = new StatsScanner(dir);
  let s = sc.scan();
  assert.equal(s.day, day);
  assert.equal(s.tokens, 160);
  assert.equal(s.sessions, 1);
  assert.equal(s.lines_added, 2);
  assert.equal(s.lines_removed, 1);
  // half-written line waits for its end
  appendFileSync(f, asst('m2', 0, 1, 1).slice(0, 30));
  assert.equal(sc.scan().tokens, 160);
  appendFileSync(f, asst('m2', 0, 1, 1).slice(30) + '\n');
  s = sc.scan();
  assert.equal(s.tokens, 172);
  assert.deepEqual(
    { in: sc.perSession.get('s1').tokens_in, out: sc.perSession.get('s1').tokens_out },
    { in: 121, out: 51 },
  );
});
