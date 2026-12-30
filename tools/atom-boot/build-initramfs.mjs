#!/usr/bin/env node
// SPDX-License-Identifier: GPL-2.0
// Repack a base cpio.gz (busybox + musl, local input) with the repository's
// init.sh and the static atom-rescue-fb binary. Other entries stay byte-identical.
//
// Usage: node build-initramfs.mjs <base.cpio.gz> <init.sh> <atom-rescue-fb> <out.cpio.gz>
import fs from 'node:fs';
import zlib from 'node:zlib';
import crypto from 'node:crypto';

const [basePath, initPath, fbPath, outPath] = process.argv.slice(2);
if (!outPath) {
  console.error('usage: build-initramfs.mjs <base.cpio.gz> <init.sh> <atom-rescue-fb> <out.cpio.gz>');
  process.exit(2);
}

function parseCpio(raw) {
  const entries = [];
  let p = 0;
  while (p + 110 <= raw.length) {
    const header = raw.toString('latin1', p, p + 110);
    if (header.slice(0, 6) !== '070701') throw new Error(`bad cpio magic at ${p}`);
    const filesize = parseInt(header.slice(54, 62), 16);
    const namesize = parseInt(header.slice(94, 102), 16);
    const nameBuf = raw.subarray(p + 110, p + 110 + namesize);
    const name = nameBuf.toString('utf8').replace(/\0$/, '');
    const dataStart = (p + 110 + namesize + 3) & ~3;
    const data = raw.subarray(dataStart, dataStart + filesize);
    entries.push({ header, nameBuf, name, data });
    p = dataStart + ((filesize + 3) & ~3);
    if (name === 'TRAILER!!!') break;
  }
  if (!entries.length || entries[entries.length - 1].name !== 'TRAILER!!!')
    throw new Error('bad cpio: TRAILER missing');
  return entries;
}

function withData(entry, data) {
  const header = entry.header.slice(0, 54) + data.length.toString(16).padStart(8, '0') + entry.header.slice(62);
  return { ...entry, header, data };
}

function newEntry(name, data, ino) {
  const nameBuf = Buffer.from(name + '\0', 'utf8');
  const h = (v, w = 8) => v.toString(16).padStart(w, '0');
  const header =
    '070701' +
    h(ino) + h(0x81ed) + h(0) + h(0) + h(1) + h(0) +
    h(data.length) + h(0) + h(0) + h(0) + h(0) +
    h(nameBuf.length) + '00000000';
  if (header.length !== 110) throw new Error('bad header length');
  return { header, nameBuf, name, data };
}

const raw = zlib.gunzipSync(fs.readFileSync(basePath));
const newInit = fs.readFileSync(initPath);
const fb = fs.readFileSync(fbPath);
if (newInit.includes(Buffer.from('\r'))) throw new Error('CRLF in init');
if (!newInit.subarray(0, 2).equals(Buffer.from('#!'))) throw new Error('init has no shebang');
if (!fb.length) throw new Error('empty atom-rescue-fb');

const entries = parseCpio(raw);
const trailer = entries.pop();
let ino = 1;
for (const e of entries) {
  const n = parseInt(e.header.slice(6, 14), 16);
  if (n >= ino) ino = n + 1;
}
let sawInit = false;
let sawFb = false;
const outEntries = entries.map((e) => {
  if (e.name === 'init') { sawInit = true; return withData(e, newInit); }
  if (e.name === 'bin/atom-rescue-fb') { sawFb = true; return withData(e, fb); }
  return e;
});
if (!sawInit) throw new Error('base cpio has no init');
if (!sawFb) outEntries.push(newEntry('bin/atom-rescue-fb', fb, ino++));
outEntries.push(trailer);

const chunks = [];
for (const e of outEntries) {
  chunks.push(Buffer.from(e.header, 'latin1'), e.nameBuf);
  const padName = (4 - ((110 + e.nameBuf.length) % 4)) % 4;
  if (padName) chunks.push(Buffer.alloc(padName));
  if (e.data.length) chunks.push(e.data);
  const padData = (4 - (e.data.length % 4)) % 4;
  if (padData) chunks.push(Buffer.alloc(padData));
}
const cpio = Buffer.concat(chunks);
const gz = zlib.gzipSync(cpio, { level: 9 });
fs.writeFileSync(outPath, gz);

// Independent re-read: only init and bin/atom-rescue-fb may differ or be added.
const check = parseCpio(zlib.gunzipSync(gz));
const baseMap = new Map(parseCpio(raw).map((e) => [e.name, e.data]));
const initEntry = check.find((e) => e.name === 'init');
const fbEntry = check.find((e) => e.name === 'bin/atom-rescue-fb');
if (!initEntry || !initEntry.data.equals(newInit)) throw new Error('init verify failed');
if (!fbEntry || !fbEntry.data.equals(fb)) throw new Error('atom-rescue-fb verify failed');
for (const e of check) {
  if (e.name === 'init' || e.name === 'bin/atom-rescue-fb') continue;
  const b = baseMap.get(e.name);
  if (!b || !b.equals(e.data)) throw new Error(`unexpected change in ${e.name}`);
}
console.log(`entries ${check.length} cpio ${cpio.length} gz ${gz.length}`);
console.log(`sha256 ${crypto.createHash('sha256').update(gz).digest('hex')}`);
console.log('verify OK: init and bin/atom-rescue-fb set, other entries byte-identical, pure LF');
