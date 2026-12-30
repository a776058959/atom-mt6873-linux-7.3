// SPDX-License-Identifier: GPL-2.0
/*
 * atom-rescue-fb: draw a static ASCII rescue message on /dev/fb0.
 * Called from the initramfs when no rootfs is found; writes only to the
 * framebuffer and never touches the DRM/KMS state.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "font8x16.h"

static uint32_t pack_color(const struct fb_var_screeninfo *v, uint8_t r,
			   uint8_t g, uint8_t b)
{
	uint32_t c = 0;

	if (v->red.length)
		c |= (uint32_t)(r >> (8 - v->red.length)) << v->red.offset;
	if (v->green.length)
		c |= (uint32_t)(g >> (8 - v->green.length)) << v->green.offset;
	if (v->blue.length)
		c |= (uint32_t)(b >> (8 - v->blue.length)) << v->blue.offset;
	if (v->transp.length)
		c |= (uint32_t)(0xff >> (8 - v->transp.length)) << v->transp.offset;
	return c;
}

static void put_pixel(uint8_t *fb, const struct fb_var_screeninfo *v,
		      const struct fb_fix_screeninfo *f, unsigned x, unsigned y,
		      uint32_t c)
{
	unsigned long off;
	uint8_t *p;

	if (x >= v->xres || y >= v->yres)
		return;
	off = (unsigned long)(y + v->yoffset) * f->line_length +
	      (unsigned long)(x + v->xoffset) * (v->bits_per_pixel / 8);
	p = fb + off;
	if (v->bits_per_pixel == 32) {
		uint32_t t = c;

		memcpy(p, &t, sizeof(t));
	} else if (v->bits_per_pixel == 16) {
		uint16_t t = (uint16_t)c;

		memcpy(p, &t, sizeof(t));
	} else if (v->bits_per_pixel == 24) {
		p[0] = c & 0xff;
		p[1] = (c >> 8) & 0xff;
		p[2] = (c >> 16) & 0xff;
	}
}

static void draw_char(uint8_t *fb, const struct fb_var_screeninfo *v,
		      const struct fb_fix_screeninfo *f, int x, int y,
		      char ch, int scale, uint32_t fg)
{
	int gx, gy, sx, sy, row, bit;

	if (ch < 0x20 || ch > 0x7e)
		ch = '?';
	for (row = 0; row < 16; row++) {
		unsigned char bits = font8x16[(int)ch - 0x20][row];

		if (!bits)
			continue;
		for (bit = 7; bit >= 0; bit--) {
			if (!(bits & (1 << bit)))
				continue;
			gx = x + (7 - bit) * scale;
			gy = y + row * scale;
			for (sy = 0; sy < scale; sy++)
				for (sx = 0; sx < scale; sx++)
					put_pixel(fb, v, f, gx + sx, gy + sy, fg);
		}
	}
}

int main(int argc, char **argv)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	uint8_t *fb;
	size_t maplen;
	int fd = -1;
	int tries;
	int nlines = argc > 1 ? argc - 1 : 4;
	const char *deflt[] = {
		"ATOM RESCUE MODE",
		"rootfs not found",
		"serial shell: ttyS0 921600",
		"reboot to try again",
	};
	int i, maxlen = 0, scale, sw, total_h, y, x;
	uint32_t fg, bg;

	for (tries = 0; tries < 100 && fd < 0; tries++) {
		fd = open("/dev/fb0", O_RDWR);
		if (fd < 0)
			usleep(100000);
	}
	if (fd < 0) {
		fprintf(stderr, "atom-rescue-fb: open /dev/fb0: %s\n",
			strerror(errno));
		return 1;
	}
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) ||
	    ioctl(fd, FBIOGET_FSCREENINFO, &f)) {
		fprintf(stderr, "atom-rescue-fb: FBIOGET_*SCREENINFO: %s\n",
			strerror(errno));
		close(fd);
		return 1;
	}
	if (v.bits_per_pixel != 16 && v.bits_per_pixel != 24 &&
	    v.bits_per_pixel != 32) {
		fprintf(stderr, "atom-rescue-fb: unsupported bpp %u\n",
			v.bits_per_pixel);
		close(fd);
		return 1;
	}
	maplen = f.smem_len ? f.smem_len :
		 (size_t)f.line_length * v.yres_virtual;
	fb = mmap(NULL, maplen, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (fb == MAP_FAILED) {
		fprintf(stderr, "atom-rescue-fb: mmap: %s\n", strerror(errno));
		close(fd);
		return 1;
	}
	for (i = 0; i < nlines; i++) {
		const char *s = argc > 1 ? argv[i + 1] : deflt[i];
		int len = (int)strlen(s);

		if (len > maxlen)
			maxlen = len;
	}
	if (maxlen == 0)
		maxlen = 1;
	scale = (int)((v.xres * 9 / 10) / (8 * maxlen));
	{
		int sy = (int)((v.yres * 3 / 4) / (20 * nlines + 1));

		if (sy < scale)
			scale = sy;
	}
	if (scale < 1)
		scale = 1;
	if (scale > 8)
		scale = 8;
	fg = pack_color(&v, 255, 255, 255);
	bg = pack_color(&v, 16, 32, 64);
	for (y = 0; y < (int)v.yres; y++)
		for (x = 0; x < (int)v.xres; x++)
			put_pixel(fb, &v, &f, x, y, bg);

	sw = 8 * scale;
	total_h = nlines * 20 * scale;
	y = ((int)v.yres - total_h) / 2;
	if (y < 0)
		y = 0;
	for (i = 0; i < nlines; i++) {
		const char *s = argc > 1 ? argv[i + 1] : deflt[i];
		int len = (int)strlen(s);
		int j;

		x = ((int)v.xres - len * sw) / 2;
		if (x < 0)
			x = 0;
		for (j = 0; j < len; j++)
			draw_char(fb, &v, &f, x + j * sw, y, s[j],
				  scale, fg);
		y += 20 * scale;
	}
	msync(fb, maplen, MS_SYNC);
	munmap(fb, maplen);
	close(fd);
	return 0;
}
