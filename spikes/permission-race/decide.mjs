#!/usr/bin/env node
// Spike: play the role of the device. Usage: node decide.mjs allow|deny|always
import { writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const arg = process.argv[2];
if (!['allow', 'deny', 'always'].includes(arg)) {
  console.error('Usage: node decide.mjs allow|deny|always');
  process.exit(1);
}
const here = dirname(fileURLToPath(import.meta.url));
const decision = arg === 'always' ? { behavior: 'allow', always: true } : { behavior: arg };
writeFileSync(join(here, 'decision.json'), JSON.stringify(decision));
console.log('decision written:', decision);
