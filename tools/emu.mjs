// Runs KJV BIBLE in the firmware's emulator, presses keys and saves what the screen shows.
//
//   cd <a clone of MegaTheLEGEND/Open-UV5R-Mini>     (built with make, with ../pi32v2-isa; run tools/build.mjs first)
//   node <this repo>/tools/emu.mjs <this repo>/build "name:KEY KEY ..." ...     (APP="KJV NT 1" opens another app)
//
// Each argument is a step: its keys are pressed, then the screen is saved as <build>/shots/NN-name.rgb565
// (128x128, big-endian RGB565) and the state line is printed. Keys: MENU UP DOWN EXIT LAMP 0-9 * #.
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { mkdirSync, writeFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

const fw = process.cwd(), out = process.argv[2], steps = process.argv.slice(3), app = process.env.APP || 'KJV BIBLE';
const imp = p => import(pathToFileURL(`${fw}/${p}`).href);
const { LineLink } = await imp('web/lib/remote.js');
const { readConf, readSection, readOptions, putSetting } = await imp('web/lib/settings.js');
const { PYTHON, ISA } = await imp('tests/python.mjs');

const p = spawn(PYTHON, ['emu/boot_chain.py', '--isa', ISA, '--tools', process.env.PI32V2_TOOLS || '', '--serve', '--lcd', '--ext', `${out}/ext.bin`], { stdio: ['pipe', 'pipe', 'inherit'] });
const link = new LineLink();
let lcdWait = null, last = null;
createInterface({ input: p.stdout }).on('line', l => {
  if (l.startsWith('#lcd ')) { const w = l.split(' '); if (w[2] !== 'same') last = Buffer.from(w[2], 'hex'); lcdWait?.(+w[1]); lcdWait = null; }
  else if (/OUTSIDE/.test(l)) console.log('!! ' + l);
  else if (l !== '.' && l[0] !== '#') link.gotText(l + '\n');
});
link.write = async x => { p.stdin.write(new TextDecoder().decode(x).replace(/\r\n/, '\n') + '\n\n'); };
const cmd = c => link.cmd(c, 600000), state = async () => (await cmd('state'))[0];
const settle = async n => { for (let i = 0; i < n; i++) await cmd('ping'); };
const key = async k => { await cmd(`key ${k} 70`); await settle(40); };
const lcd = () => new Promise(res => { lcdWait = res; p.stdin.write('LCD\n'); });

const rows = [];
for (const s of (await readConf({ cmd })).sections) rows.push(...await readSection({ cmd }, s.id));
const row = rows.find(x => x.name === 'LAMP PRESS'), opts = await readOptions({ cmd }, row);
if (!opts.includes(app)) { console.log(app + ' is not among the apps: ' + opts.join(', ')); p.kill(); process.exit(1); }
await putSetting({ cmd }, row.id, opts.indexOf(app));
mkdirSync(`${out}/shots`, { recursive: true });
let n = 0;
for (const step of steps) {
  const [name, keys] = step.split(':');
  for (const k of (keys || '').split(' ').filter(Boolean)) await key(k);
  await settle(60);
  const ms = await lcd();
  const file = `${out}/shots/${String(++n).padStart(2, '0')}-${name}.rgb565`;
  writeFileSync(file, last);
  console.log(`${name}: ${await state()} (${ms} ms)`);
}
p.stdin.write('QUIT\n');
p.kill();
process.exit(0);
