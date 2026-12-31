// Builds KJV BIBLE and its data packs as the firmware's site does, and makes an external flash image with all of them
// on the shelf, for the firmware's emulator.
//
//   cd <a clone of MegaTheLEGEND/Open-UV5R-Mini>          (with build/site/toolchain in it, see README)
//   node <this repo>/tools/build.mjs <this repo> [out folder]
import { readFileSync, readdirSync, existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const fw = process.cwd();
const repo = process.argv[2], out = process.argv[3] || `${repo}/build`;
const { buildCode, extImage } = await import(pathToFileURL(`${fw}/tests/userbuild.mjs`).href);
const { joinFiles } = await import(pathToFileURL(`${fw}/web/lib/appfiles.js`).href);

const text = p => readFileSync(p, 'utf8').replace(/\r/g, '');
const folders = readdirSync(repo).filter(n => existsSync(`${repo}/${n}/manifest.json`))
  .sort((a, b) => a.localeCompare(b, 'en', { numeric: true }));
const mods = [];
mkdirSync(out, { recursive: true });
for (const n of folders) {
  const man = JSON.parse(text(`${repo}/${n}/manifest.json`));
  const names = man.sources || [man.source];
  const code = names.length > 1 ? joinFiles(names.map(f => ({ name: f, text: text(`${repo}/${n}/${f}`) }))) : text(`${repo}/${n}/${names[0]}`);
  const t = Date.now();
  const m = await buildCode(code);
  writeFileSync(`${out}/${n}.bin`, m.data);
  console.log(`${man.name.padEnd(10)} image ${String(m.data.length).padStart(6)} bytes, ${Math.ceil((m.data.length + 256) / 4096) + 2} sectors with its two data sectors, ${Date.now() - t} ms`);
  mods.push(m);
}
const file = extImage(mods, `${out}/ext.bin`, null, true);
console.log(`${mods.length} apps, ${mods.reduce((a, m) => a + Math.ceil((m.data.length + 256) / 4096) + 2, 0)} of 255 sectors; shelf image ${file}`);
