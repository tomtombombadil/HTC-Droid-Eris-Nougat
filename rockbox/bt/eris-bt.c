/*
 * eris-bt: Bluetooth for EriSonic, without BlueZ's daemon. Talks to the kernel's management interface itself.
 *
 *   eris-bt FOLDER KEYS     FOLDER: ctl (a pipe for commands) and state (what the player shows); KEYS: remembered devices
 *
 * Commands, one a line:  scan | stop | pair ADDRESS | connect ADDRESS | drop ADDRESS | forget ADDRESS | quit
 * FOLDER/pcm: 44.1 kHz stereo samples of 16 bits for the connected headphones
 * ERIS_BT_FAKE=SOCKET: a test, no chip; "connect" goes to that local socket
 * state, written anew at every change:  state WORD  /  note TEXT  /  dev ADDRESS paired connected sound strength NAME
 *
 * GPL v2 or later, as Rockbox.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "a2dp.h"

#define AF_BT           31
#define PROTO_HCI       1
#define NO_DEV          0xffff
#define CHANNEL_CONTROL 3

enum {  /* commands of the management interface */
	READ_INDEX_LIST = 0x03, READ_INFO = 0x04, SET_POWERED = 0x05, SET_CONNECTABLE = 0x07, SET_BONDABLE = 0x09, SET_SSP = 0x0b,
	SET_CLASS = 0x0e, SET_NAME = 0x0f, LOAD_KEYS = 0x12, DISCONNECT = 0x14, PIN_REPLY = 0x16, SET_IO = 0x18, PAIR = 0x19,
	UNPAIR = 0x1b, CONFIRM_REPLY = 0x1c, START_SCAN = 0x23, STOP_SCAN = 0x24, CONFIRM_NAME = 0x25
};
enum {  /* and its events */
	EV_COMPLETE = 0x01, EV_STATUS = 0x02, EV_ADDED = 0x04, EV_REMOVED = 0x05, EV_NEW_KEY = 0x09, EV_CONNECTED = 0x0b,
	EV_DISCONNECTED = 0x0c, EV_CONNECT_FAILED = 0x0d, EV_PIN = 0x0e, EV_CONFIRM = 0x0f, EV_AUTH_FAILED = 0x11, EV_FOUND = 0x12,
	EV_SCANNING = 0x13
};

struct dev {
	uint8_t addr[6];        /* lowest byte first, as in the air */
	uint8_t key[16], key_type, pin_len;
	int paired, connected, sound, rssi, seen;
	char name[64];
};

static struct dev devs[64];
static int n_devs, mg = -1, idx = -1, powered, scanning, tries;
static char dir[200], keyfile[200], note[100];
static const char *state = "starting";

void msg(const char *fmt, ...)
{
	struct timespec t;
	va_list ap;
	clock_gettime(CLOCK_MONOTONIC, &t);
	printf("bt %ld.%02ld ", (long)t.tv_sec, t.tv_nsec / 10000000);
	va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
	putchar('\n'); fflush(stdout);
}

static const char *text(const uint8_t *a)
{
	static char b[18];
	snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
	return b;
}

static int parse(const char *s, uint8_t *a)
{
	unsigned v[6];
	if (sscanf(s, "%x:%x:%x:%x:%x:%x", v, v + 1, v + 2, v + 3, v + 4, v + 5) != 6)
		return 0;
	for (int i = 0; i < 6; i++)
		a[i] = v[5 - i];
	return 1;
}

static struct dev *find(const uint8_t *addr, int make)
{
	for (int i = 0; i < n_devs; i++)
		if (!memcmp(devs[i].addr, addr, 6))
			return devs + i;
	if (!make)
		return NULL;
	if (n_devs == 64) {             /* full: forget one that is nothing to us */
		int i = 0;
		while (i < 64 && (devs[i].paired || devs[i].connected))
			i++;
		if (i == 64)
			return NULL;
		devs[i] = devs[--n_devs];
	}
	struct dev *d = memset(devs + n_devs++, 0, sizeof(*d));
	memcpy(d->addr, addr, 6);
	return d;
}

static void show(void)
{
	static const char * const music[] = { "off", "connecting", "ready", "playing" };
	char a[220], b[220];
	snprintf(a, sizeof(a), "%s/state.new", dir); snprintf(b, sizeof(b), "%s/state", dir);
	FILE *f = fopen(a, "w");
	if (!f)
		return;
	fprintf(f, "state %s\nmusic %s %s\nnote %s\n", scanning ? "scanning" : state, music[a2dp_state], a2dp_state ? text(a2dp_addr) : "", note);
	for (int i = 0; i < n_devs; i++)
		if (devs[i].paired || devs[i].seen)
			fprintf(f, "dev %s %d %d %d %d %s\n", text(devs[i].addr), devs[i].paired, devs[i].connected, devs[i].sound, devs[i].rssi, devs[i].name);
	fclose(f);
	rename(a, b);
}

/* ---- remembered devices: address, kind of key, length of the PIN, key, name */
static void keys_read(void)
{
	char line[300], ad[20], hex[33];
	FILE *f = fopen(keyfile, "r");
	if (!f)
		return;
	while (fgets(line, sizeof(line), f)) {
		unsigned type, pin, v;
		int at = 0;
		uint8_t a[6];
		if (sscanf(line, "%19s %u %u %32s %n", ad, &type, &pin, hex, &at) < 4 || !parse(ad, a) || strlen(hex) != 32)
			continue;
		struct dev *d = find(a, 1);
		if (!d)
			break;
		d->paired = d->sound = 1; d->key_type = type; d->pin_len = pin;
		for (int i = 0; i < 16 && sscanf(hex + 2 * i, "%2x", &v) == 1; i++)
			d->key[i] = v;
		line[strcspn(line, "\r\n")] = 0;
		snprintf(d->name, sizeof(d->name), "%s", line + at);
	}
	fclose(f);
}

static void keys_write(void)
{
	char a[220];
	snprintf(a, sizeof(a), "%s.new", keyfile);
	int fd = open(a, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	FILE *f = fd < 0 ? NULL : fdopen(fd, "w");
	if (!f) {
		msg("cannot write %s: %s", a, strerror(errno));
		return;
	}
	for (int i = 0; i < n_devs; i++)
		if (devs[i].paired) {
			fprintf(f, "%s %u %u ", text(devs[i].addr), devs[i].key_type, devs[i].pin_len);
			for (int k = 0; k < 16; k++)
				fprintf(f, "%02x", devs[i].key[k]);
			fprintf(f, " %s\n", devs[i].name);
		}
	fflush(f); fsync(fd); fclose(f);
	rename(a, keyfile);
}

/* ---- the management interface */
static void cmd(int op, int ix, const void *data, int len)
{
	uint8_t b[2048] = { op, op >> 8, ix, ix >> 8, len, len >> 8 };
	if (len > (int)sizeof(b) - 6)
		return;
	if (len)
		memcpy(b + 6, data, len);
	if (write(mg, b, 6 + len) != 6 + len)
		msg("command %02x: %s", op, strerror(errno));
}
static void cmd8(int op, int v) { uint8_t b = v; cmd(op, idx, &b, 1); }
/* an address of ordinary Bluetooth is the address and a 0 */
static void cmda(int op, const uint8_t *addr, int extra)
{
	uint8_t b[8] = { 0 };
	memcpy(b, addr, 6);
	b[7] = extra;
	cmd(op, idx, b, extra < 0 ? 7 : 8);
}

static void load_keys(void)
{
	uint8_t b[3 + 64 * 25] = { 0 }, *p = b + 3;
	int n = 0;
	for (int i = 0; i < n_devs; i++)
		if (devs[i].paired) {
			memcpy(p, devs[i].addr, 6); p[7] = devs[i].key_type; memcpy(p + 8, devs[i].key, 16); p[24] = devs[i].pin_len;
			p += 25; n++;
		}
	b[1] = n; b[2] = n >> 8;
	cmd(LOAD_KEYS, idx, b, p - b);
}

static void start(int i)
{
	static const char name[] = "EriSonic";
	uint8_t nm[260] = { 0 }, cls[2] = { 0x02, 0x03 << 2 };  /* a smartphone: some headphones only take phones */
	idx = i;
	msg("chip hci%d", i);
	cmd(READ_INFO, idx, NULL, 0);
	memcpy(nm, name, sizeof(name)); memcpy(nm + 249, name, sizeof(name));
	load_keys();
	cmd8(SET_IO, 3);                /* no display, no keys: pairing asks nothing */
	cmd8(SET_SSP, getenv("ERIS_BT_SSP") ? atoi(getenv("ERIS_BT_SSP")) : 1);
	cmd8(SET_BONDABLE, 1);
	cmd(SET_CLASS, idx, cls, 2);
	cmd(SET_NAME, idx, nm, 260);
	cmd8(SET_POWERED, 1);
}

static const char *why(int s)
{
	static const char * const t[] = { "done", "unknown command", "not connected", "failed", "cannot connect", "refused", "not paired",
		"no memory", "no answer", "too many connections", "busy", "rejected", "not supported", "wrong", "disconnected", "not switched on",
		"cancelled", "no such chip", "blocked", "already connected", "already paired" };
	return s >= 0 && s < (int)(sizeof(t) / sizeof(*t)) ? t[s] : "unknown";
}

static void set_note(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt); vsnprintf(note, sizeof(note), fmt, ap); va_end(ap);
	msg("%s", note);
}

/* name and kind, from what a device tells about itself */
static void about(struct dev *d, const uint8_t *e, int len)
{
	while (len > 1 && e[0] && e[0] < len) {
		int n = e[0] - 1;
		if (e[1] == 0x09 || (e[1] == 0x08 && !d->name[0])) {
			n = n > 63 ? 63 : n;
			memcpy(d->name, e + 2, n); d->name[n] = 0;
			for (char *c = d->name; *c; c++)
				if ((unsigned char)*c < 32)
					*c = ' ';
		} else if (e[1] == 0x0d && n >= 3)
			d->sound = (e[3] & 0x1f) == 4 || (e[4] & 0x20);         /* audio device, or one that plays or records sound */
		len -= e[0] + 1; e += e[0] + 1;
	}
}

static void done(int op, int st, const uint8_t *d, int len)
{
	if (st)
		msg("command %02x: %s (%d)", op, why(st), st);
	switch (op) {
	case READ_INDEX_LIST:
		if (!st && len >= 4 && (d[0] | d[1] << 8))
			start(d[2] | d[3] << 8);
		break;
	case READ_INFO:
		if (!st && len >= 20)
			msg("address %s, Bluetooth version %d, maker %d, supported %02x%02x, now %02x%02x", text(d), d[6], d[7] | d[8] << 8, d[10], d[9], d[14], d[13]);
		break;
	case SET_POWERED:
		powered = !st; state = st ? "failed" : "on";
		set_note(st ? "Bluetooth does not start: %s" : "", why(st));
		break;
	case START_SCAN:
		if (st)
			set_note("Cannot search: %s", why(st));
		break;
	case PAIR: {
		struct dev *x = len >= 6 ? find(d, 0) : NULL;
		if (x && !st) {
			set_note("Paired with %s", x->name);
			a2dp_connect(x->addr);          /* what else would one pair it for */
		}
		else
			set_note("Not paired: %s", why(st));
		state = "on";
		break;
	}
	}
	show();
}

static void event(const uint8_t *b, int n)
{
	if (n < 6)
		return;
	int ev = b[0] | b[1] << 8, ix = b[2] | b[3] << 8;
	const uint8_t *p = b + 6;
	struct dev *d;
	n -= 6;
	if (ev != EV_ADDED && ix != NO_DEV && ix != idx)
		return;
	switch (ev) {
	case EV_COMPLETE: if (n >= 3) done(p[0] | p[1] << 8, p[2], p + 3, n - 3); break;
	case EV_STATUS: if (n >= 3) done(p[0] | p[1] << 8, p[2], p + 3, 0); break;
	case EV_ADDED: if (idx < 0) start(ix); break;
	case EV_REMOVED: idx = -1; powered = scanning = 0; state = "starting"; msg("chip gone"); break;
	case EV_NEW_KEY:
		if (n < 26 || !(d = find(p + 1, 1)))
			break;
		d->key_type = p[8]; memcpy(d->key, p + 9, 16); d->pin_len = p[25];
		msg("key of %s, kind %d, keep %d", text(d->addr), d->key_type, p[0]);
		if (p[0]) { d->paired = 1; keys_write(); }
		break;
	case EV_CONNECTED:
		if (n < 13 || !(d = find(p, 1)))
			break;
		d->connected = 1; about(d, p + 13, n - 13);
		msg("connected %s %s", text(d->addr), d->name);
		break;
	case EV_DISCONNECTED:
		if (n >= 8 && (d = find(p, 0))) { d->connected = 0; msg("disconnected %s, reason %d", text(p), p[7]); }
		break;
	case EV_CONNECT_FAILED: if (n >= 8) msg("no connection to %s: %s", text(p), why(p[7])); break;
	case EV_AUTH_FAILED: if (n >= 8) msg("%s: key refused: %s", text(p), why(p[7])); break;
	case EV_PIN: {                          /* headphones from before 2007 */
		uint8_t r[24] = { 0 };
		if (n < 7)
			break;
		memcpy(r, p, 6); r[7] = 4; memcpy(r + 8, "0000", 4);
		msg("%s asks for a PIN: 0000", text(p));
		cmd(PIN_REPLY, idx, r, 24);
		break;
	}
	case EV_CONFIRM: if (n >= 7) { msg("%s: confirmed", text(p)); cmda(CONFIRM_REPLY, p, -1); } break;
	case EV_FOUND: {
		if (n < 14 || !(d = find(p, 1)))
			break;
		unsigned flags = p[8];
		int had = d->seen && d->name[0];
		d->seen = 1; d->rssi = (int8_t)p[7];
		about(d, p + 14, n - 14);
		if (flags & 1) {                /* shall the kernel ask for the name? */
			uint8_t r[8] = { 0 };
			memcpy(r, p, 6); r[7] = d->name[0] != 0;
			cmd(CONFIRM_NAME, idx, r, 8);
		}
		if (!had)
			msg("found %s, strength %d, sound %d, %s", text(d->addr), d->rssi, d->sound, d->name);
		break;
	}
	case EV_SCANNING: if (n >= 2) { scanning = p[1]; msg("search %s", scanning ? "on" : "over"); } break;
	}
	show();
}

static int order(char *l)
{
	if (!strcmp(l, "playing") || !strcmp(l, "paused")) {     /* what the player does: some speakers want to know */
		avrcp_playing(l[1] == 'l');
		return 1;
	}
	uint8_t a[6];
	char *arg = strchr(l, ' ');
	struct dev *d = NULL;
	if (arg) {
		*arg++ = 0;
		if (!parse(arg, a) || !(d = find(a, 1)))
			return 1;
	}
	msg("order: %s%s%s", l, d ? " " : "", d ? text(d->addr) : "");
	if (!strcmp(l, "quit"))
		return 0;
	if (!powered) {
		msg("not on yet");
		return 1;
	}
	if (!strcmp(l, "scan")) {
		for (int i = 0; i < n_devs; i++)
			devs[i].seen = 0;
		note[0] = 0;
		cmd8(START_SCAN, 1);
	} else if (!strcmp(l, "stop"))
		cmd8(STOP_SCAN, 1);
	else if (d && !strcmp(l, "pair")) {
		if (scanning)
			cmd8(STOP_SCAN, 1);
		state = "pairing"; set_note("Pairing with %s", d->name);
		cmda(PAIR, a, 3);
	} else if (d && !strcmp(l, "connect")) {
		if (scanning)
			cmd8(STOP_SCAN, 1);
		note[0] = 0;
		a2dp_connect(a);
	} else if (d && !strcmp(l, "drop")) {
		a2dp_close();
		cmda(DISCONNECT, a, -1);
	}
	else if (d && !strcmp(l, "forget")) {
		if (d->connected)
			a2dp_close();
		cmda(UNPAIR, a, 1);
		d->paired = 0; keys_write();
	}
	show();
	return 1;
}

int main(int argc, char **argv)
{
	char ctl[220], line[220];
	const char *fake = getenv("ERIS_BT_FAKE");
	size_t have = 0;
	struct { uint16_t family, dev, channel; } at = { AF_BT, NO_DEV, CHANNEL_CONTROL };

	if (argc < 3)
		return 2;
	snprintf(dir, sizeof(dir), "%s", argv[1]); snprintf(keyfile, sizeof(keyfile), "%s", argv[2]);
	signal(SIGPIPE, SIG_IGN); umask(022);
	mkdir(dir, 0755);
	snprintf(ctl, sizeof(ctl), "%s/ctl", dir); unlink(ctl); mkfifo(ctl, 0600);
	int in = open(ctl, O_RDWR | O_NONBLOCK | O_CLOEXEC), wk[2];
	if (pipe(wk) < 0)
		return 1;
	fcntl(wk[0], F_SETFL, O_NONBLOCK);
	snprintf(line, sizeof(line), "%s/pcm", dir); unlink(line); mkfifo(line, 0600);
	a2dp_init(line, wk[1], fake);
	snprintf(line, sizeof(line), "%s/buttons", dir); unlink(line); mkfifo(line, 0600);
	avrcp_init(line, fake);
	keys_read(); show();
	if (fake) {
		powered = 1; idx = 0; state = "on"; mg = open("/dev/null", O_WRONLY); show();
	} else
		mg = socket(AF_BT, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, PROTO_HCI);
	if (!fake && (mg < 0 || bind(mg, (void *)&at, sizeof(at)) < 0)) {
		state = "failed"; set_note("no Bluetooth in this kernel: %s", strerror(errno)); show();
		return 1;
	}
	if (!fake)
		cmd(READ_INDEX_LIST, NO_DEV, NULL, 0);
	for (;;) {
		struct pollfd p[3] = { { fake ? -1 : mg, POLLIN, 0 }, { in, POLLIN, 0 }, { wk[0], POLLIN, 0 } };
		if (poll(p, 3, idx < 0 ? 1000 : -1) == 0 && ++tries == 20) {
			state = "failed"; set_note("The chip does not answer"); show();
		}
		if (p[2].revents) {
			char x[16];
			while (read(wk[0], x, sizeof(x)) > 0)
				;
			if (a2dp_state != A2DP_CONNECTING && a2dp_note[0]) {
				snprintf(note, sizeof(note), "%s", a2dp_note); a2dp_note[0] = 0;
			}
			show();
		}
		if (p[0].revents) {
			uint8_t b[2048];
			int n;
			while ((n = read(mg, b, sizeof(b))) > 0)
				event(b, n);
		}
		if (p[1].revents & POLLIN) {
			int n = read(in, line + have, sizeof(line) - 1 - have);
			if (n > 0) {
				char *e;
				have += n; line[have] = 0;
				while ((e = strchr(line, '\n'))) {
					*e = 0;
					if (!order(line)) {
						a2dp_close();
						if (idx >= 0)
							cmd8(SET_POWERED, 0);
						unlink(ctl); state = "off"; show();
						return 0;
					}
					have -= e + 1 - line; memmove(line, e + 1, have + 1);
				}
				if (have == sizeof(line) - 1)
					have = 0;
			}
		}
	}
}
