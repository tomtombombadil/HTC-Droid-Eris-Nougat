// SPDX-License-Identifier: GPL-2.0-or-later
/* What the music player shows while it starts: the dwarf planet Eris with a record for a ring, its moon Dysnomia, the name
 * (name.h) and a sound wave. No libraries, no pictures: everything is computed when it starts. Runs from the ramdisk about
 * 1.5 s after the kernel. /tmp/splash-end asks for the end: it fades out once it has been there for SHOW ms. /tmp/splash-now ends
 * it at once. /tmp/splash exists as long as it draws.
 *
 * Phone: arm-linux-gnueabi-gcc -Os -marm -march=armv6 -nostdlib -static -ffreestanding splash.c -lgcc -o splash
 * PC:    cc -DPREVIEW splash.c -o preview; preview MILLISECONDS... > raw RGB565 pictures, 320x480 */
#include "name.h"
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
enum { W = 320, H = 480, CX = 160, CY = 186, TOP = CY - 78, BOT = CY + 78, NAME_Y = 322, WAVE_Y = 404, WAVE_H = 20, SHOW = 5000 };
#define R 57.0f			/* the planet; the record reaches from R1 to R2, the moon runs at RM */
#define R1 76.0f
#define R2 138.0f
#define RM 150.0f

static u8 bg[H][W][3];
static u16 fb[H][W];
static struct ring { u16 at; u8 ang, rad, cover, light, front; } ring[24000];
static struct ball { u16 at; u8 u, v, light, rim, cover; } ball[12000];
static int nring, nball;
static u8 tex[64][256];
static short sine[256];		/* -256 to 256 */
static u8 hue[256][3];

static float root(float x) { union { float f; u32 i; } v = { x }; if (x <= 0) return 0; v.i = (v.i >> 1) + 0x1fbd1df5; v.f = .5f * (v.f + x / v.f); v.f = .5f * (v.f + x / v.f); return v.f; }
static float mag(float x) { return x < 0 ? -x : x; }
static float clampf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
/* the angle as 0 to 256 */
static float turn(float y, float x)
{
	float a = mag(x), b = mag(y), q, t;
	if (a + b == 0) return 0;
	q = a > b ? b / a : a / b;
	t = q * (0.1963f * 256 - 0.1963f * 256 + 40.5f + q * (3.2f - 11.7f * q));	/* atan, good to half a unit */
	if (b > a) t = 64 - t;
	if (x < 0) t = 128 - t;
	return y < 0 ? 256 - t : t;
}
static u32 seed = 2003;		/* the year Eris was photographed first */
static u32 rnd(void) { seed = seed * 1664525 + 1013904223; return seed >> 8; }

static u16 pack(int x, int y, int r, int g, int b)
{
	static const u8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	int d = bayer[y & 3][x & 3];
	r += d >> 1; g += d >> 2; b += d >> 1;
	if (r > 255) r = 255;
	if (g > 255) g = 255;
	if (b > 255) b = 255;
	return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}

static void noise(void)
{
	static u8 n[33][64];
	static short sum[64][256];
	for (int oct = 0, cell = 32, amp = 128; oct < 4; oct++, cell /= 2, amp /= 2) {
		int nu = 256 / cell, nv = 64 / cell;
		for (int v = 0; v <= nv; v++) for (int u = 0; u < nu; u++) n[v][u] = rnd();
		for (int v = 0; v < 64; v++) for (int u = 0; u < 256; u++) {
			int a = u / cell, b = v / cell, c = (a + 1) % nu, fu = u % cell, fv = v % cell;
			int top = n[b][a] * (cell - fu) + n[b][c] * fu, low = n[b + 1][a] * (cell - fu) + n[b + 1][c] * fu;
			sum[v][u] += ((top * (cell - fv) + low * fv) / (cell * cell)) * amp >> 8;
		}
	}
	for (int v = 0; v < 64; v++) for (int u = 0; u < 256; u++) {
		int k = (sum[v][u] - 60) * 2, pole = v < 32 ? v : 63 - v;
		if (pole < 14) k = (k * pole + 120 * (14 - pole)) / 14;	/* no star of stripes at the poles */
		tex[v][u] = k < 0 ? 0 : k > 255 ? 255 : k;
	}
}

static void prepare(void)
{
	/* the record's plane: normal n, directions e (along the long side) and f; the light comes from L */
	static const float e[3] = { .951f, -.309f, 0 }, f[3] = { .0959f, .2952f, .9506f }, n[3] = { -.2937f, -.9040f, .3104f };
	static const float L[3] = { -.55f, -.58f, .60f };

	for (int i = 0; i < 65; i++) {		/* a quarter of a sine, mirrored */
		float x = i * 0.0245437f, s = x * (1 - x * x * (1 / 6.f - x * x * (1 / 120.f - x * x / 5040.f)));
		sine[i] = s * 256 + .5f; sine[128 - i] = sine[i]; sine[(128 + i) & 255] = -sine[i]; sine[(256 - i) & 255] = -sine[i];
	}
	for (int i = 0; i < 256; i++) {		/* ice blue, violet, rose, gold: light on the grooves */
		hue[i][0] = 150 + (sine[(i + 150) & 255] * 90 >> 8); hue[i][1] = 140 + (sine[(i + 20) & 255] * 55 >> 8); hue[i][2] = 190 + (sine[(i + 250) & 255] * 60 >> 8);
	}
	noise();
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
		int dx = x - CX, dy = y - CY, glow = 46 - (dx * dx + 2 * dy * dy) / 1100;
		if (glow < 0) glow = 0;
		bg[y][x][0] = 3 + glow * 5 / 12; bg[y][x][1] = 4 + glow * 3 / 12; bg[y][x][2] = 12 + glow * 13 / 12 + (H - y) / 60;
	}
	for (int i = 0; i < 170; i++) {
		int x = rnd() % (W - 2) + 1, y = rnd() % (H - 2) + 1, b = 40 + (rnd() % 150) * (rnd() % 256) / 256, big = rnd() % 14 == 0;
		for (int c = 0; c < 3; c++) {
			int w = b - (c == (int)(rnd() % 3) ? b / 5 : 0);
#define ADD(yy, xx, k) { int q = bg[yy][xx][c] + w * (k) / 8; bg[yy][xx][c] = q > 255 ? 255 : q; }
			ADD(y, x, big ? 11 : 8)
			if (big) { ADD(y, x - 1, 3) ADD(y, x + 1, 3) ADD(y - 1, x, 3) ADD(y + 1, x, 3) }
		}
	}
	for (int y = TOP; y < BOT; y++) for (int x = 0; x < W; x++) {
		float px = x - CX + .5f, py = y - CY + .5f, d2 = px * px + py * py, d = root(d2), zs = d < R ? root(R * R - d2) : 0;
		float z = -(n[0] * px + n[1] * py) / n[2];
		float a = px * e[0] + py * e[1], b = px * f[0] + py * f[1] + z * f[2], r = root(a * a + b * b);
		if (r > R1 - 6 && r < R2 + 6 && nring < 24000) {
			/* how fast the radius changes from pixel to pixel: for smooth edges */
			float gx = (a * e[0] + b * (f[0] - n[0] / n[2] * f[2])) / r, gy = (a * e[1] + b * (f[1] - n[1] / n[2] * f[2])) / r;
			float g = root(gx * gx + gy * gy), c = clampf((R2 - r) / g + .5f) * clampf((r - R1) / g + .5f);
			float pl = px * L[0] + py * L[1] + z * L[2], qx = px - pl * L[0], qy = py - pl * L[1], qz = z - pl * L[2];
			float shade = pl < 0 ? clampf((root(qx * qx + qy * qy + qz * qz) - R) / 5 + .5f) : 1;
			if (c > .01f && (z > 0 || d > R - 1)) {
				struct ring *o = &ring[nring++];
				o->at = (y - TOP) * W + x; o->ang = (int)turn(b, a); o->rad = (r - R1) * 255 / (R2 - R1) < 0 ? 0 : (r - R1) * 255 / (R2 - R1) > 255 ? 255 : (int)((r - R1) * 255 / (R2 - R1));
				o->cover = c * 255; o->light = (.16f + .84f * shade) * 255 * (g > 2.2f ? .85f : 1); o->front = z > 0;
			}
		}
		if (d < R + 1 && nball < 12000) {
			float nx = px / R, ny = py / R, nz = zs / R, l = nx * L[0] + ny * L[1] + nz * L[2], lat = -(nx * n[0] + ny * n[1] + nz * n[2]);
			float u = nx * e[0] + ny * e[1], v = nx * f[0] + ny * f[1] + nz * f[2], k = 1 - nz;
			struct ball *o = &ball[nball++];
			o->at = (y - TOP) * W + x; o->u = (int)turn(v, u); o->v = (int)((lat + 1) * 31.9f) & 63;
			o->light = (.05f + .95f * clampf(l * 1.1f + .08f)) * 255; o->rim = k * k * k * 255 * clampf(l + .55f); o->cover = clampf(R - d + .5f) * 255;
		}
	}
}

static void ring_dots(u16 *out, int front, int ms)
{
	int rot = ms * 256 / 1800, beat = ms * 256 / 620;
	for (int i = 0; i < nring; i++) {
		const struct ring *o = &ring[i];
		if (o->front != front) continue;
		int y = o->at / W, x = o->at % W, a = o->ang;
		/* grooves; two broad reflections that stand still, glints that turn with the record, and rings of light running outwards */
		int groove = 150 + ((o->rad * 7 & 255) < 90 ? 50 : 0) + ((o->rad * 29 & 255) >> 2), still = sine[(a * 2 + 40) & 255], turning = sine[(a * 3 - rot) & 255], pulse = sine[(o->rad - beat) & 255];
		int l = 52 + (still > 0 ? still * still >> 9 : 0) + (turning > 150 ? (turning - 150) : 0) + (pulse > 120 ? (pulse - 120) / 2 : 0);
		l = l * groove >> 8; l = l * o->light >> 8;
		if (o->rad < 10 || o->rad > 246) l += 40 * o->light >> 8;	/* the rims */
		const u8 *h = hue[(a * 2 + o->rad / 2) & 255], *b = bg[y + TOP][x];
		int c = o->cover, back = 255 - c * 230 / 255;
		out[o->at] = pack(x, y, (b[0] * back + (h[0] * l >> 7) * c) >> 8, (b[1] * back + (h[1] * l >> 7) * c) >> 8, (b[2] * back + (h[2] * l >> 7) * c) >> 8);
	}
}

static void ball_dots(u16 *out, int ms)
{
	int rot = ms * 256 / 9000;
	for (int i = 0; i < nball; i++) {
		const struct ball *o = &ball[i];
		int y = o->at / W, x = o->at % W, t = tex[o->v][(o->u - rot) & 255], l = o->light, c = o->cover;
		int r = ((70 + (t * 175 >> 8)) * l >> 8) + (o->rim * 90 >> 8), g = ((84 + (t * 160 >> 8)) * l >> 8) + (o->rim * 150 >> 8), b = ((150 + (t * 100 >> 8)) * l >> 8) + (o->rim * 255 >> 8);
		if (c < 255) {		/* the edge: over whatever is there */
			u16 p = out[o->at];
			r = (r * c + (p >> 11 << 3) * (255 - c)) >> 8; g = (g * c + (p >> 5 & 63) * 4 * (255 - c)) >> 8; b = (b * c + (p & 31) * 8 * (255 - c)) >> 8;
		}
		out[o->at] = pack(x, y, r, g, b);
	}
}

/* the moon: a small ball on a circle in the record's plane */
static int moon(u16 *out, int ms, int front)
{
	int a = (ms * 256 / 3400 + 150) & 255, c = sine[(a + 64) & 255], s = sine[a];
	int mx = CX * 16 + (int)(RM * 16) * (c * 243 + s * 25) / 65536, my = (CY - TOP) * 16 + (int)(RM * 16) * (s * 76 - c * 79) / 65536;
	if ((s > 0) != front) return 0;
	for (int y = my / 16 - 7; y <= my / 16 + 7; y++) for (int x = mx / 16 - 7; x <= mx / 16 + 7; x++) {
		int dx = x * 16 + 8 - mx, dy = y * 16 + 8 - my, d = dx * dx + dy * dy, r = front ? 84 : 70, c2;
		if (x < 0 || x >= W || y < 0 || y >= BOT - TOP || d >= (r + 8) * (r + 8)) continue;
		c2 = d <= (r - 8) * (r - 8) ? 255 : ((r + 8) * (r + 8) - d) * 255 / (32 * r);
		int l = 150 - (dx * 7 + dy * 7) / 8; l = l < 25 ? 25 : l > 250 ? 250 : l;
		u16 p = out[y * W + x];
		out[y * W + x] = pack(x, y, (l * c2 + (p >> 11 << 3) * (255 - c2)) >> 8, (l * c2 * 15 / 16 + (p >> 5 & 63) * 4 * (255 - c2)) >> 8, (l * c2 + (p & 31) * 8 * (255 - c2)) >> 8);
	}
	return 1;
}

static void background(int y0, int y1)
{
	for (int y = y0; y < y1; y++) for (int x = 0; x < W; x++) fb[y][x] = pack(x, y, bg[y][x][0], bg[y][x][1], bg[y][x][2]);
}

static u16 sky[BOT - TOP][W];	/* the background behind the planet, ready to copy */

static void name(int ms)
{
	int x0 = (W - NAME_W) / 2;
	for (int y = 0; y < NAME_H; y++) for (int x = 0; x < NAME_W; x++) {
		int a = name_dots[y * NAME_W + x], show = (ms - 250 - x * 2) / 2, glint = ms % 2400 / 3 - 400 - x - y;
		if (!a) continue;
		show = show < 0 ? 0 : show > 255 ? 255 : show; a = a * show >> 8;
		glint = glint < 0 ? -glint : glint; glint = glint < 24 ? (24 - glint) * 2 : 0;
		const u8 *b = bg[y + NAME_Y][x + x0];
		int r = 205 + glint, g = 212 + glint, c = 240 + glint;
		if (x >= ACCENT_0 && x < ACCENT_1) {		/* one letter in the record's colours */
			const u8 *h = hue[(y * 4 + 150 - ms / 24) & 255];
			r = h[0] + 20 + glint; g = h[1] + 40 + glint; c = h[2] + 40 + glint;
		}
		r = r > 255 ? 255 : r; g = g > 255 ? 255 : g;
		fb[y + NAME_Y][x + x0] = pack(x + x0, y + NAME_Y, (b[0] * (255 - a) + r * a) >> 8, (b[1] * (255 - a) + g * a) >> 8, (b[2] * (255 - a) + (c > 255 ? 255 : c) * a) >> 8);
	}
}

static void wave(int ms)
{
	enum { HALF = 96 };
	int grow = ms < 300 ? 0 : ms > 1500 ? 256 : (ms - 300) * 256 / 1200, old = 0;
	background(WAVE_Y - WAVE_H, WAVE_Y + WAVE_H);
	for (int i = -HALF - 1; i <= HALF; i++) {
		int win = 256 - i * i * 256 / (HALF * HALF), m = (sine[(i * 5 - ms / 3) & 255] * 5 + sine[(i * 9 + ms / 5) & 255] * 4 + sine[(i * 16 - ms / 2) & 255] * 3);
		if (win < 0) win = 0;
		int y = (m * (win * win >> 8) >> 8) * grow >> 8;		/* in 1/256 pixel, up to 12 * 256 */
		if (i >= -HALF) {
			int lo = y < old ? y : old, hi = y < old ? old : y, fade = win > 64 ? 256 : win * 4;
			const u8 *h = hue[(i + 200) & 255];
			for (int k = -WAVE_H; k < WAVE_H; k++) {
				int d = k * 256 < lo ? lo - k * 256 : k * 256 > hi ? k * 256 - hi : 0, a = d < 200 ? 255 : d < 456 ? 455 - d : 0, soft = d < 1400 ? (1400 - d) / 22 : 0;
				if (a < soft) a = soft;
				if (!a) continue;
				a = (a * fade >> 8) * grow >> 8;
				const u8 *b = bg[WAVE_Y + k][CX + i];
				fb[WAVE_Y + k][CX + i] = pack(CX + i, WAVE_Y + k, (b[0] * (255 - a) + h[0] * a) >> 8, (b[1] * (255 - a) + (h[1] + 30) * a) >> 8, (b[2] * (255 - a) + 250 * a) >> 8);
			}
		}
		old = y;
	}
}

static void begin(void)
{
	prepare();
	background(0, H);
	for (int i = 0; i < (BOT - TOP) * W; i++) sky[0][i] = fb[TOP][i];
}

static void picture(int ms)
{
	u16 *out = fb[TOP];
	for (int i = 0; i < (BOT - TOP) * W / 2; i++) ((u32 *)out)[i] = ((u32 *)sky)[i];
	moon(out, ms, 0);
	ring_dots(out, 0, ms);
	ball_dots(out, ms);
	ring_dots(out, 1, ms);
	moon(out, ms, 1);
	name(ms);
	wave(ms);
}

/* the first moments: everything rises out of the dark */
static void dim(int k)
{
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
		u16 p = fb[y][x];
		fb[y][x] = pack(x, y, (p >> 11) * k >> 5, (p >> 5 & 63) * k >> 6, (p & 31) * k >> 5);
	}
}

#ifdef PREVIEW
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(int n, char **v)
{
#ifdef _WIN32
	_setmode(1, _O_BINARY);
#endif
	begin();
	fprintf(stderr, "%d ring, %d ball\n", nring, nball);
	for (int i = 1; i < n; i++) {
		int ms = atoi(v[i]);
		background(0, H);
		picture(ms);
		if (ms < 500) dim(ms * 256 / 500);
		fwrite(fb, sizeof(fb), 1, stdout);
	}
}
#else
static long sys(long nr, long a, long b, long c)
{
	register long r7 __asm__("r7") = nr, r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c;
	__asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory", "cc");
	return r0;
}
enum { EXIT = 1, WRITE = 4, OPEN = 5, UNLINK = 10, LSEEK = 19, ACCESS = 33, NICE = 34, NANOSLEEP = 162, CLOCK = 263 };
void *memset(void *d, int c, unsigned n) { u8 *p = d; while (n--) { *p++ = c; __asm__ volatile("" ::: "memory"); } return d; }
void *memcpy(void *d, const void *s, unsigned n) { u8 *p = d; const u8 *q = s; while (n--) { *p++ = *q++; __asm__ volatile("" ::: "memory"); } return d; }
int raise(int s) { (void)s; return 0; }
static int now(void) { long t[2]; sys(CLOCK, 1, (long)t, 0); return (t[0] & 0xfffff) * 1000 + t[1] / 1000000; }
/* one line in the kernel's log: how long the preparation took and how many pictures it drew */
static void note(int prep, int frames, int ms)
{
	char s[] = "splash: ready after 00000 ms, 00000 pictures in 00000 ms\n";
	int v[3] = { prep, frames, ms }, at[3] = { 24, 34, 52 }, fd = sys(OPEN, (long)"/dev/kmsg", 1, 0);
	for (int i = 0; i < 3; i++) for (int k = 0; k < 5; k++, v[i] /= 10) s[at[i] - k] = '0' + v[i] % 10;
	sys(WRITE, fd, (long)s, sizeof(s) - 1);
}
static void rows(int fd, int y0, int y1) { sys(LSEEK, fd, y0 * W * 2, 0); sys(WRITE, fd, (long)fb[y0], (y1 - y0) * W * 2); }

__attribute__((used)) static void run(void)
{
	int fd = sys(OPEN, (long)"/dev/fb0", 1, 0), t0 = now(), ms, frames = 0, prep, whole = 0, end = 0;
	long wait[2] = { 0, 0 };

	if (fd < 0) sys(EXIT, 1, 0, 0);
	sys(OPEN, (long)"/tmp/splash", 0101, 0644);
	begin();
	prep = now() - t0; t0 += prep;
	do {
		ms = now() - t0;
		if (!end && ((ms >= SHOW && !sys(ACCESS, (long)"/tmp/splash-end", 0, 0)) || ms > 40000)) end = ms;
		if (end && ms - end >= 300) break;
		if (ms < 500) { background(0, H); picture(ms); dim(ms * 256 / 500); rows(fd, 0, H); }
		else if (end) { background(0, H); picture(ms); dim(256 - (ms - end) * 256 / 300); rows(fd, 0, H); }
		else if (!whole) { background(0, H); picture(ms); rows(fd, 0, H); whole = 1; }
		else { picture(ms); rows(fd, TOP, BOT); rows(fd, NAME_Y, NAME_Y + NAME_H); rows(fd, WAVE_Y - WAVE_H, WAVE_Y + WAVE_H); }
		frames++;
		int used = now() - t0 - ms;
		wait[1] = (used < 30 ? 40 - used : 10) * 1000000;		/* 25 pictures a second, and always some time for the others */
		sys(NANOSLEEP, (long)wait, 0, 0);
	} while (sys(ACCESS, (long)"/tmp/splash-now", 0, 0));
	note(prep, frames, ms);
	sys(UNLINK, (long)"/tmp/splash", 0, 0);
	sys(EXIT, 0, 0, 0);
}
__attribute__((naked, used)) void _start(void) { __asm__("bic sp, sp, #7\n b run"); }
#endif
