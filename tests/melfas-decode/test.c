/* Checks the Eris touch decode against HTC's own arithmetic (melfas_ts_report, 2.6.29), transcribed below.
 * Build with the kernel patches applied: cc -I KERNEL/drivers/input/touchscreen test.c && ./a.out */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/input-event-codes.h>
typedef uint8_t u8;
#include "desirec_melfas_decode.h"

struct vendor { int key, ignored, n, x[2], y[2], z, w; };
static struct vendor vendor_decode(u8 rev, const u8 *buffer)
{
	int buf_len = (rev == 0x45) ? 11 : 10;
	struct vendor v = { 0 };
	uint16_t key_x_axis = (buffer[0] & 0x80) << 1|buffer[4];
	uint8_t press_width = 0;

	if (buffer[buf_len - 1])
		press_width = (buffer[buf_len - 1] / 2) + (buffer[buf_len - 1] % 2);
	v.x[0] =  buffer[1] | (buffer[0] & 0x18) << 5;
	v.y[0] =  buffer[2] | (buffer[0] & 0x60) << 3;
	v.n = buffer[0] & 0x3;
	if (v.n > 1) {
		v.x[1] = buffer[7] | (buffer[6] & 0x18) << 5;
		v.y[1] = buffer[8] | (buffer[6] & 0x60) << 3;
	}
	if (rev == 0x41)
		key_x_axis = key_x_axis  * 320 / 255;
	v.z = buffer[3]; v.w = press_width; v.key = key_x_axis;
	if (key_x_axis)
		v.n = 0;
	else if (!(buffer[0] & 0x3))
		v.n = 0;
	else if ((buffer[0] & 0x03) == 3 || press_width > 10)
		v.ignored = 1;
	return v;
}

int main(void)
{
	static const struct { int x, key; } k[] = { { 1, KEY_HOMEPAGE }, { 30, KEY_HOMEPAGE }, { 59, KEY_HOMEPAGE },
		{ 62, 0 }, { 65, KEY_MENU }, { 112, KEY_MENU }, { 165, 0 }, { 215, KEY_BACK }, { 260, 0 },
		{ 295, KEY_SEARCH }, { 319, KEY_SEARCH } };
	unsigned int i, j, bad = 0;

	srand(1);
	for (i = 0; i < 4000000; i++) {
		u8 b[11], rev = i & 1 ? 0x45 : 0x41;
		struct melfas_frame f;
		struct vendor v;
		bool ok;

		for (j = 0; j < 11; j++)
			b[j] = rand() >> 7;
		if (rand() & 1) { b[4] = 0; b[0] &= 0x7f; }
		v = vendor_decode(rev, b);
		ok = melfas_decode(rev, b, &f);
		if (ok == !!v.ignored || (int)f.key_x != v.key)
			bad++;
		else if (ok && ((int)f.fingers != v.n || (v.n && ((int)f.x[0] != v.x[0] || (int)f.y[0] != v.y[0] ||
			 (int)f.pressure != v.z || (int)f.width != v.w)) ||
			 (v.n == 2 && ((int)f.x[1] != v.x[1] || (int)f.y[1] != v.y[1]))))
			bad++;
	}
	for (i = 0; i < sizeof(k) / sizeof(k[0]); i++)
		if (melfas_key_at(k[i].x) != (unsigned)k[i].key) { printf("key at x=%d: %u\n", k[i].x, melfas_key_at(k[i].x)); bad++; }
	printf("%u reports, %u mismatches\n", 4000000, bad);
	return bad != 0;
}
