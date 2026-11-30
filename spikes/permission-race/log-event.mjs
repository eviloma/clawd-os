#!/usr/bin/env node
// Spike: non-blocking logger for PostToolUse, PermissionDenied and Notification.
// Shows whether these events fire after the user answered in the terminal.
import { readFileSync, appendFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
let input = '';
try { input = readFileSync(0, 'utf8'); } catch {}
let ev = {};
try { ev = JSON.parse(input); } catch {}
const pick = {
  event: ev.hook_event_name,
  tool_name: ev.tool_name,
  notification_type: ev.notification_type,
  message: ev.message,
  tool_input: ev.tool_input,
};
appendFileSync(join(here, 'spike.log'), `${new Date().toISOString()} [event] ${JSON.stringify(pick)}\n`);
