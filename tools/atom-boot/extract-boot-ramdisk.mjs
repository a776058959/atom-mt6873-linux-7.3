#!/usr/bin/env node
// SPDX-License-Identifier: GPL-2.0
// Extract the gzip ramdisk from an MTK bootimg v2 boot image (e.g. a
// previously released atom-boot-UNTESTED.img). The extracted cpio.gz can
// serve as the base initramfs for build-initramfs.mjs.
//
// Usage: node extract-boot-ramdisk.mjs <boot.img> <out-initramfs.cpio.gz>
import fs from 'node:fs';
import crypto from 'node:crypto';

const [imagePath, outPath] = process.argv.slice(2);
if (!outPath) {
  console.error('usage: node extract-boot-ramdisk.mjs <boot.img> <out-initramfs.cpio.gz>');
  process.exit(2);
}

const img = fs.readFileSync(imagePath);
if (img.length < 2048 || img.toString('latin1', 0, 8) !== 'ANDROID!')
  throw new Error('not an ANDROID! boot image');
const kernelSize = img.readUInt32LE(8);
const ramdiskSize = img.readUInt32LE(16);
const pageSize = img.readUInt32LE(36);
const headerVersion = img.readUInt32LE(40);
if (headerVersion !== 2) throw new Error(`unsupported header_version ${headerVersion}`);
if (![2048, 4096, 16384].includes(pageSize))
  throw new Error(`unsupported page size ${pageSize}`);

const roundUp = (n) => Math.ceil(n / pageSize) * pageSize;
const ramdiskOff = pageSize + roundUp(kernelSize);
if (!ramdiskSize || ramdiskOff + ramdiskSize > img.length)
  throw new Error(`bad ramdisk bounds: off=${ramdiskOff} size=${ramdiskSize}`);
const ramdisk = img.subarray(ramdiskOff, ramdiskOff + ramdiskSize);
if (ramdisk[0] !== 0x1f || ramdisk[1] !== 0x8b)
  throw new Error('ramdisk is not gzip-compressed');
fs.writeFileSync(outPath, ramdisk);
const sha = crypto.createHash('sha256').update(ramdisk).digest('hex');
console.log(`ramdisk off=${ramdiskOff} size=${ramdiskSize} sha256=${sha}`);
