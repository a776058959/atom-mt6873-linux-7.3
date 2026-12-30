#!/usr/bin/env node
// SPDX-License-Identifier: GPL-2.0
// Build a flashable MTK bootimg v2 image (recovery 128 MiB or boot 64 MiB)
// from a template image. The template's AVB metadata (vbmeta block + footer)
// is preserved verbatim; only the header/kernel/ramdisk/DT payload is rebuilt.
//
// Usage: node pack-image.mjs <recovery|boot> <template.img> <Image.gz> <dtb> <initramfs.cpio.gz> <out.img> [--cmdline-extra=TEXT]
import fs from 'node:fs';
import crypto from 'node:crypto';

const [mode, templatePath, imagePath, dtbPath, initramfsPath, outPath, ...rest] =
  process.argv.slice(2);
if (!outPath || !['recovery', 'boot'].includes(mode)) {
  console.error('usage: pack-image.mjs <recovery|boot> <template.img> <Image.gz> <dtb> <initramfs.cpio.gz> <out.img> [--cmdline-extra=TEXT]');
  process.exit(2);
}
let extra = '';
for (const a of rest) {
  if (!a.startsWith('--cmdline-extra=')) throw new Error(`unknown argument: ${a}`);
  extra += ' ' + a.slice('--cmdline-extra='.length);
}
const kernel = fs.readFileSync(imagePath);
const ramdisk = fs.readFileSync(initramfsPath);
const dtb = fs.readFileSync(dtbPath);
const tpl = fs.readFileSync(templatePath);
const total = tpl.length;
const expectedTotal = mode === 'recovery' ? 134217728 : 67108864;
if (total !== expectedTotal)
  throw new Error(`${mode} template must be ${expectedTotal} bytes, got ${total}`);

if (tpl.toString('latin1', 0, 8) !== 'ANDROID!') throw new Error('template has no ANDROID! magic');
const page = tpl.readUInt32LE(36);
const headerVersion = tpl.readUInt32LE(40);
if (page !== 2048 || headerVersion !== 2)
  throw new Error(`template is not MTK bootimg v2/page 2048 (page=${page}, hdr=${headerVersion})`);
const kernelAddr = tpl.readUInt32LE(12);
const ramdiskAddr = tpl.readUInt32LE(20);
const tagsAddr = tpl.readUInt32LE(32);
const osVersion = tpl.readUInt32LE(44);
const dtbAddrBig = tpl.readBigUInt64LE(1652);
if (!kernelAddr || !ramdiskAddr || !tagsAddr || !dtbAddrBig)
  throw new Error('template has zero load address');

const footerOff = total - 64;
if (tpl.toString('latin1', footerOff, footerOff + 4) !== 'AVBf')
  throw new Error('template has no AVBf footer');
const vbmetaOff = Number(tpl.readBigUInt64BE(footerOff + 20));
const vbmetaSize = Number(tpl.readBigUInt64BE(footerOff + 28));
if (!Number.isSafeInteger(vbmetaOff) || !Number.isSafeInteger(vbmetaSize) ||
    vbmetaOff <= 0 || vbmetaSize <= 0 || vbmetaOff + vbmetaSize > footerOff)
  throw new Error('bad AVB footer offsets');
if (tpl.toString('latin1', vbmetaOff, vbmetaOff + 4) !== 'AVB0')
  throw new Error('template vbmeta has no AVB0 magic');

const cmdline = ('bootopt=64S3,32N2,64N2 buildvariant=user androidboot.selinux=permissive ' +
  'nokaslr log_buf_len=8M loglevel=7 oops=panic panic=0 crashkernel=128M rdinit=/init ' +
  'rootfstype=ext4 rootwait rw console=ttyS0,921600n8' + extra).trim();
if (Buffer.byteLength(cmdline, 'latin1') >= 512) throw new Error('cmdline too long');

const dtTotal = 64 + dtb.length;
const dh = Buffer.alloc(64);
dh.writeUInt32BE(0xd7b7ab1e, 0);
dh.writeUInt32BE(dtTotal, 4);
dh.writeUInt32BE(32, 8);
dh.writeUInt32BE(32, 12);
dh.writeUInt32BE(1, 16);
dh.writeUInt32BE(32, 20);
dh.writeUInt32BE(2048, 24);
dh.writeUInt32BE(0, 28);
dh.writeUInt32BE(dtb.length, 32);
dh.writeUInt32BE(64, 36);
const dttable = Buffer.concat([dh, dtb]);

const H = Buffer.alloc(1660);
H.write('ANDROID!', 0, 'latin1');
H.writeUInt32LE(kernel.length, 8);
H.writeUInt32LE(kernelAddr, 12);
H.writeUInt32LE(ramdisk.length, 16);
H.writeUInt32LE(ramdiskAddr, 20);
H.writeUInt32LE(0, 24);
H.writeUInt32LE(0, 28);
H.writeUInt32LE(tagsAddr, 32);
H.writeUInt32LE(page, 36);
H.writeUInt32LE(2, 40);
H.writeUInt32LE(osVersion, 44);
H.write(cmdline, 64, 'latin1');
const sha1 = crypto.createHash('sha1');
const klen = Buffer.alloc(4);
const rlen = Buffer.alloc(4);
sha1.update(kernel);
klen.writeUInt32LE(kernel.length);
sha1.update(klen);
sha1.update(ramdisk);
rlen.writeUInt32LE(ramdisk.length);
sha1.update(rlen);
sha1.digest().copy(H, 576);
H.writeUInt32LE(1660, 1644);
H.writeUInt32LE(dttable.length, 1648);
H.writeBigUInt64LE(dtbAddrBig, 1652);

const pad = (b, p) => Buffer.concat([b, Buffer.alloc((p - (b.length % p)) % p)]);
const payload = Buffer.concat([pad(H, page), pad(kernel, page), pad(ramdisk, page), pad(dttable, page)]);
if (payload.length > vbmetaOff)
  throw new Error(`payload ${payload.length} overlaps AVB0 at ${vbmetaOff}`);
const img = Buffer.alloc(total);
payload.copy(img, 0);
tpl.copy(img, vbmetaOff, vbmetaOff, vbmetaOff + vbmetaSize);
tpl.copy(img, footerOff, footerOff, total);
if (!img.subarray(payload.length, vbmetaOff).every((x) => x === 0))
  throw new Error('nonzero bytes between payload and AVB0');
if (!img.subarray(vbmetaOff + vbmetaSize, footerOff).every((x) => x === 0))
  throw new Error('nonzero bytes between AVB0 and footer');
if (!img.subarray(vbmetaOff, vbmetaOff + vbmetaSize).equals(tpl.subarray(vbmetaOff, vbmetaOff + vbmetaSize)))
  throw new Error('vbmeta changed');
if (!img.subarray(footerOff).equals(tpl.subarray(footerOff)))
  throw new Error('AVB footer changed');
fs.writeFileSync(outPath, img);

const hash = (b) => crypto.createHash('sha256').update(b).digest('hex');
const lines = [
  `mode ${mode}`,
  `template_sha256 ${hash(tpl)}`,
  `header 1660 kernel ${kernel.length} ramdisk ${ramdisk.length} dt_table ${dttable.length} payload ${payload.length} limit ${vbmetaOff}`,
  `kernel_addr 0x${kernelAddr.toString(16)} ramdisk_addr 0x${ramdiskAddr.toString(16)} tags_addr 0x${tagsAddr.toString(16)} dtb_addr 0x${dtbAddrBig.toString(16)} os_version 0x${osVersion.toString(16)}`,
  `cmdline ${cmdline}`,
  `vbmeta ${vbmetaOff}..${vbmetaOff + vbmetaSize} (${vbmetaSize} bytes, verbatim) footer ${footerOff}..${total} (verbatim)`,
  `Image.gz ${kernel.length} ${hash(kernel)}`,
  `initramfs ${ramdisk.length} ${hash(ramdisk)}`,
  `dt_table ${dttable.length} ${hash(dttable)}`,
  `${outPath} ${img.length} ${hash(img)}`,
];
fs.writeFileSync(outPath + '.txt', lines.join('\n') + '\n');
console.log(lines.join('\n'));
