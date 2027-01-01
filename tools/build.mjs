// Builds every book app (books/<book>/) as the firmware's site does, and makes an external flash image for the
// firmware's emulator with the apps named in SHELF on the shelf (all of them do not fit: the shelf has 255 sectors).
//
//   cd <a clone of MegaTheLEGEND/Open-UV5R-Mini>          (with build/site/toolchain in it, see README)
//   SHELF="KJV JUDE,KJV JOHN" node <this repo>/tools/build.mjs <this repo> [out folder]      (default SHELF: KJV PROVERBS)
import { readFileSync, readdirSync, existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const fw = process.cwd();
const repo = process.argv[2], out = process.argv[3] || `${repo}/build`;
const { buildCode, extImage } = await import(pathToFileURL(`${fw}/tests/userbuild.mjs`).href);
const { joinFiles } = await import(pathToFileURL(`${fw}/web/lib/appfiles.js`).href);

const text = p => readFileSync(p, 'utf8').replace(/\r/g, '');
const books = `${repo}/books`, shelf = (process.env.SHELF || 'KJV PROVERBS').split(',');
const folders = readdirSync(books).filter(n => existsSync(`${books}/${n}/manifest.json`))
  .sort((a, b) => a.localeCompare(b, 'en', { numeric: true }));
const mods = [];
let sectors = 0, biggest = 0;
mkdirSync(out, { recursive: true });
for (const n of folders) {
  const man = JSON.parse(text(`${books}/${n}/manifest.json`));
  const code = text(`${books}/${n}/${n}.c`);
  const m = await buildCode(code);
  const own = Math.ceil((m.data.length + 256) / 4096) + 2;
  if (m.data.length > 0xC000 || code.length > 200000) throw new Error(`${man.name} is too big`);
  writeFileSync(`${out}/${n}.app.bin`, m.data);
  console.log(`${man.name.padEnd(12)} image ${String(m.data.length).padStart(6)} bytes, ${String(own).padStart(2)} sectors, source ${code.length} characters`);
  sectors += own; biggest = Math.max(biggest, m.data.length);
  if (shelf.includes(man.name)) mods.push(m);
}
const file = extImage(mods, `${out}/ext.bin`, null, true);
console.log(`${folders.length} apps built, biggest image ${biggest} of 49152 bytes; all together ${sectors} sectors (the shelf has 255)`);
console.log(`shelf image ${file} with ${shelf.join(', ')}`);
