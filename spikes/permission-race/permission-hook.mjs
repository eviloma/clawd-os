#!/usr/bin/env node
// Spike: blocking PermissionRequest hook.
// Logs everything it receives and every signal, then waits for a decision file
// (written by decide.mjs) for up to SPIKE_TIMEOUT seconds. On timeout it exits
// with no output, which hands the decision back to Claude Code's normal dialog.
import { readFileSync, appendFileSync, existsSync, rmSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const LOG = join(here, 'spike.log');
const DECISION = join(here, 'decision.json');
const TIMEOUT_S = Number(process.env.SPIKE_TIMEOUT || 60);
const started = Date.now();

const log = (msg, extra) =>
  appendFileSync(LOG, `${new Date().toISOString()} [hook pid=${process.pid}] ${msg}${extra ? ' ' + JSON.stringify(extra) : ''}\n`);

for (const sig of ['SIGTERM', 'SIGINT', 'SIGHUP', 'SIGBREAK']) {
  try {
    process.on(sig, () => { log(`received ${sig} after ${Date.now() - started} ms`); process.exit(0); });
  } catch { /* signal not supported on this OS */ }
}
process.on('exit', (code) => log(`exit code=${code} after ${Date.now() - started} ms`));

let input = '';
try { input = readFileSync(0, 'utf8'); } catch (e) { log('stdin read failed', { e: String(e) }); }
let req = {};
try { req = JSON.parse(input); } catch { log('stdin is not JSON', { input }); }
log('PermissionRequest received', { tool_name: req.tool_name, tool_input: req.tool_input, permission_suggestions: req.permission_suggestions, session_id: req.session_id });

if (existsSync(DECISION)) rmSync(DECISION); // stale decision from a previous run

const timer = setInterval(() => {
  if (existsSync(DECISION)) {
    clearInterval(timer);
    const d = JSON.parse(readFileSync(DECISION, 'utf8'));
    rmSync(DECISION);
    const decision = { behavior: d.behavior };
    if (d.behavior === 'deny') decision.message = 'Відхилено з пристрою Clawd (spike)';
    if (Array.isArray(d.updatedPermissions)) {
      decision.updatedPermissions = d.updatedPermissions;
    } else if (d.always && Array.isArray(req.permission_suggestions) && req.permission_suggestions.length) {
      decision.updatedPermissions = [req.permission_suggestions[0]];
    }
    const out = { hookSpecificOutput: { hookEventName: 'PermissionRequest', decision } };
    log('decision from "device"', out);
    process.stdout.write(JSON.stringify(out));
    process.exit(0);
  }
  if (Date.now() - started > TIMEOUT_S * 1000) {
    clearInterval(timer);
    log(`timeout after ${TIMEOUT_S}s — no decision, falling back to terminal dialog`);
    process.exit(0);
  }
}, 250);
log(`waiting for decision.json up to ${TIMEOUT_S}s (run: node decide.mjs allow|deny|always)`);
