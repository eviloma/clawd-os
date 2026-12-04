// Generates firmware/src/ui/fonts/*.c with lv_font_conv.
// Usage: cd tools/fonts && npm install && npm run gen
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const out = join(here, '..', '..', 'firmware', 'src', 'ui', 'fonts');
const conv = join(here, 'node_modules', 'lv_font_conv', 'lv_font_conv.js');
const fs = (fam, sub, w) => join(here, 'node_modules', '@fontsource', fam, 'files', `${fam}-${sub}-${w}-normal.woff`);

const LATIN = '0x20-0x7E,0xA0,0xAB,0xB0,0xB7,0xBB,0xD7,0x2013,0x2014,0x2019,0x201C,0x201D,0x201E,0x2022,0x2026,0x2212';
const CYR = '0x404,0x406,0x407,0x410-0x44F,0x454,0x456,0x457,0x490,0x491,0x2116';
const DIGITS = '0x20,0x25,0x2B,0x2D,0x2E,0x2F,0x30-0x3A,0xB0,0x2212';
const LOWER_UA = '0x430-0x44F,0x454,0x456,0x457,0x491';

const fonts = [
  { name: 'clawd_f12', fam: 'nunito', w: 800, size: 12 },
  { name: 'clawd_f14', fam: 'nunito', w: 800, size: 14 },
  { name: 'clawd_f16', fam: 'nunito', w: 900, size: 16 },
  { name: 'clawd_f20', fam: 'nunito', w: 900, size: 20 },
  { name: 'clawd_f30', fam: 'nunito', w: 900, size: 30, latin: DIGITS, cyr: LOWER_UA },
  { name: 'clawd_f54', fam: 'nunito', w: 900, size: 54, latin: '0x20,0x2D,0x30-0x3A', cyr: null },
  { name: 'clawd_hand20', fam: 'caveat', w: 600, size: 20 },
];

for (const f of fonts) {
  const args = [conv, '--bpp', '4', '--size', String(f.size), '--format', 'lvgl', '--no-compress',
    '--lv-include', 'lvgl.h', '--lv-font-name', f.name, '-o', join(out, `${f.name}.c`),
    '--font', fs(f.fam, 'latin', f.w), '-r', f.latin ?? LATIN];
  const cyr = f.cyr === undefined ? CYR : f.cyr;
  if (cyr) args.push('--font', fs(f.fam, 'cyrillic', f.w), '-r', cyr);
  execFileSync(process.execPath, args, { stdio: 'inherit' });
  // LVGL symbols (LV_SYMBOL_*) come from the built-in Montserrat font.
  const file = join(out, `${f.name}.c`);
  const fb = f.size >= 18 ? 'lv_font_montserrat_20' : 'lv_font_montserrat_14';
  writeFileSync(file, readFileSync(file, 'utf8').replace('.fallback = NULL,', `.fallback = &${fb},`));
  console.log('ok', f.name);
}
