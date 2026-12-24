// Rebuild the 128 MiB AVB-preserving MT6875 recovery image from a freshly
// built kernel. The AVB0/AVBf regions (provisioned verification metadata)
// are copied verbatim from the known-booting template; only the Android boot
// payload (header + kernel + miniature initramfs + DT table) is rebuilt.
//
// Usage:
//   node tools/panvk-v9/pack-recovery-avb.js \
//     <template-recovery.img> <Image.gz> <mt6875-atom-usb.dtb> \
//     <mini-initramfs.cpio.gz> <out-recovery.img>
//
// The 128 MiB template and the validated mini-initramfs are local build
// inputs and are intentionally not stored in this git repository.
'use strict';
const fs = require('fs');
const crypto = require('crypto');
const assert = require('assert');

const [templatePath, imagePath, dtbPath, initramfsPath, outPath] = process.argv.slice(2);
if (!outPath) {
  console.error('usage: node pack-recovery-avb.js <template.img> <Image.gz> <dtb> <mini-initramfs.cpio.gz> <out.img>');
  process.exit(2);
}
const kernel = fs.readFileSync(imagePath);
const ramdisk = fs.readFileSync(initramfsPath);
const dtb = fs.readFileSync(dtbPath);
const tpl = fs.readFileSync(templatePath);

const total = 134217728; // 128 MiB recovery partition
const V0 = 0x3481000;    // AVB0 header offset in the verified template
const V1 = 0x3481648;    // end of AVB0 metadata
assert.strictEqual(tpl.length, total, 'template is not exactly 128 MiB');
assert.strictEqual(tpl.subarray(V0, V0 + 4).toString('latin1'), 'AVB0');
assert.strictEqual(tpl.subarray(total - 64, total - 60).toString('latin1'), 'AVBf');
assert.strictEqual(tpl.subarray(0xfcf4f1, V0).every((x) => x === 0), true);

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

const page = 2048;
const base = 0x40000000;
const cmdline = 'bootopt=64S3,32N2,64N2 buildvariant=user androidboot.selinux=permissive nokaslr log_buf_len=8M loglevel=7 oops=panic panic=0 rdinit=/init root=UUID=d848e474-8d5b-447b-875e-b1a33d0c8fce rootfstype=ext4 rootwait rw console=ttyS0,921600n8';
const H = Buffer.alloc(1660);
H.write('ANDROID!', 0, 'latin1');
H.writeUInt32LE(kernel.length, 8);
H.writeUInt32LE(base + 0x80000, 12);
H.writeUInt32LE(ramdisk.length, 16);
H.writeUInt32LE(base + 0x7c80000, 20);
H.writeUInt32LE(0, 24);
H.writeUInt32LE(0, 28);
H.writeUInt32LE(base + 0xbc80000, 32);
H.writeUInt32LE(page, 36);
H.writeUInt32LE(2, 40);
H.writeUInt32LE(0x18000176, 44);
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
H.writeBigUInt64LE(0x4bc80000n, 1652);

const pad = (b, p) => Buffer.concat([b, Buffer.alloc((p - (b.length % p)) % p)]);
const payload = Buffer.concat([pad(H, page), pad(kernel, page), pad(ramdisk, page), pad(dttable, page)]);
assert(payload.length <= V0, `payload overlaps AVB0: ${payload.length}`);
const img = Buffer.alloc(total);
payload.copy(img, 0);
tpl.copy(img, V0, V0, V1);
tpl.copy(img, total - 64, total - 64, total);
assert(img.subarray(payload.length, V0).every((x) => x === 0));
assert(img.subarray(V1, total - 64).every((x) => x === 0));
assert.deepStrictEqual(img.subarray(V0), tpl.subarray(V0));
fs.writeFileSync(outPath, img);

const hash = (b) => crypto.createHash('sha256').update(b).digest('hex');
const lines = [
  `template_sha256 ${hash(tpl)}`,
  `header 1660 kernel ${kernel.length} ramdisk ${ramdisk.length} dt_table ${dttable.length} payload ${payload.length}`,
  `payload_end 0x${payload.length.toString(16)} AVB0 ${V0}..${V1} AVBf ${total - 64}..${total}`,
  `Image.gz ${kernel.length} ${hash(kernel)}`,
  `initramfs ${ramdisk.length} ${hash(ramdisk)}`,
  `dt_table ${dttable.length} ${hash(dttable)}`,
  `AVB metadata sha256 ${hash(img.subarray(V0))}`,
  `${outPath} ${img.length} ${hash(img)}`,
];
fs.writeFileSync(outPath + '.txt', lines.join('\n') + '\n');
console.log(lines.join('\n'));
