#!/usr/bin/env node
// Spike: play the role of the device. Usage: node decide.mjs allow|deny|always
import { writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

// always       — reuse Claude Code's first permission_suggestion (may be session-only)
// always-local — persist an explicit Bash rule to .claude/settings.local.json
//                (rule content = 2nd arg, default "echo spike > test.txt")
const arg = process.argv[2];
if (!['allow', 'deny', 'always', 'always-local'].includes(arg)) {
  console.error('Usage: node decide.mjs allow|deny|always|always-local ["rule content"]');
  process.exit(1);
}
const here = dirname(fileURLToPath(import.meta.url));
const decision =
  arg === 'always' ? { behavior: 'allow', always: true }
  : arg === 'always-local' ? {
      behavior: 'allow',
      updatedPermissions: [{
        type: 'addRules',
        rules: [{ toolName: 'Bash', ruleContent: process.argv[3] || 'echo spike > test.txt' }],
        behavior: 'allow',
        destination: 'localSettings',
      }],
    }
  : { behavior: arg };
writeFileSync(join(here, 'decision.json'), JSON.stringify(decision));
console.log('decision written:', decision);
