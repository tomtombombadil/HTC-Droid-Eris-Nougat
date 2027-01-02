/*
 * The buttons of Bluetooth speakers and headphones (AVRCP target) for EriSonic. Most of them open this channel by themselves once the music
 * channel stands; if not, we do. Each press goes as one letter into a pipe for the player: P play, p pause, n next, b back, + and - volume.
 *
 * GPL v2 or later, as Rockbox.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "a2dp.h"

#define PSM_AVCTP 23
enum { CONTROL = 0, STATUS = 1, NOTIFY = 3, NOT_IMPLEMENTED = 8, ACCEPTED = 9, REJECTED = 10, STABLE = 12, CHANGED = 13, INTERIM = 15 };
enum { VENDOR = 0, UNIT_INFO = 0x30, SUBUNIT_INFO = 0x31, PASS_THROUGH = 0x7c };
enum { GET_CAPABILITIES = 0x10, GET_PLAY_STATUS = 0x30, REGISTER = 0x31 };

static int out = -1;
static const char *fake;
static volatile int playing;            /* what the player says */
static int conn = -1, told = -1, label; /* told: the state the other side knows; label: of its question for changes, -1 = none */

static void send_it(int tid, int type, const uint8_t *av, int n)
{
	uint8_t b[64] = { tid << 4 | 2, 0x11, 0x0e, type };
	memcpy(b + 4, av, n);
	if (send(conn, b, 4 + n, MSG_NOSIGNAL) < 0) {}
}

/* an answer in the form of the Bluetooth group: 7 bytes of head, number, 0, length, data */
static void vendor(int tid, int type, int pdu, const uint8_t *d, int n)
{
	uint8_t b[40] = { 0x48, VENDOR, 0x00, 0x19, 0x58, pdu, 0, 0, n };
	memcpy(b + 9, d, n);
	send_it(tid, type, b, 9 + n);
}

static void tell_state(void)
{
	if (label < 0 || told == playing)
		return;
	uint8_t d[2] = { 1, playing ? 1 : 2 };
	vendor(label, CHANGED, REGISTER, d, 2);
	told = playing; label = -1;     /* it asks again if it wants to hear more */
}

static void button(int op)
{
	static const struct { uint8_t op; char c; } t[] = { { 0x44, 'P' }, { 0x46, 'p' }, { 0x45, 's' }, { 0x4b, 'n' }, { 0x4c, 'b' }, { 0x41, '+' }, { 0x42, '-' } };
	for (unsigned i = 0; i < sizeof(t) / sizeof(*t); i++)
		if (t[i].op == op) {
			msg("button %c", t[i].c);
			if (write(out, &t[i].c, 1) < 0) {}
			return;
		}
	msg("button %02x: not known", op);
}

static void packet(const uint8_t *b, int n)
{
	int tid = b[0] >> 4;
	const uint8_t *av = b + 4;              /* after the type: subunit, kind, ... */
	uint8_t r[16];

	if (n < 6 || (b[0] & 0x0e))             /* answers and packets in pieces: nothing we ask for, nothing so long is for us */
		return;
	if (b[1] != 0x11 || b[2] != 0x0e) {
		uint8_t no[3] = { b[0] | 3, b[1], b[2] };
		if (send(conn, no, 3, MSG_NOSIGNAL) < 0) {}
		return;
	}
	n -= 4;
	switch (av[1]) {
	case PASS_THROUGH:
		if (n < 3)
			return;
		r[0] = av[0]; r[1] = av[1]; r[2] = av[2]; r[3] = 0;
		send_it(tid, ACCEPTED, r, 4);
		if (!(av[2] & 0x80))            /* down; the way up needs an answer only */
			button(av[2] & 0x7f);
		return;
	case UNIT_INFO: send_it(tid, STABLE, (const uint8_t[]){ 0xff, UNIT_INFO, 7, 0x48, 0x00, 0x19, 0x58 }, 7); return;
	case SUBUNIT_INFO: send_it(tid, STABLE, (const uint8_t[]){ 0xff, SUBUNIT_INFO, 7, 0x48, 0xff, 0xff, 0xff }, 7); return;
	case VENDOR: break;
	default: r[0] = av[0]; r[1] = av[1]; send_it(tid, NOT_IMPLEMENTED, r, 2); return;
	}
	if (n < 9)
		return;
	int pdu = av[5], what = n > 9 ? av[9] : 0;
	if (pdu == GET_CAPABILITIES && what == 2)
		vendor(tid, STABLE, pdu, (const uint8_t[]){ 2, 1, 0x00, 0x19, 0x58 }, 5);
	else if (pdu == GET_CAPABILITIES && what == 3)
		vendor(tid, STABLE, pdu, (const uint8_t[]){ 3, 1, 1 }, 3);
	else if (pdu == GET_PLAY_STATUS)
		vendor(tid, STABLE, pdu, (const uint8_t[]){ 255, 255, 255, 255, 255, 255, 255, 255, playing ? 1 : 2 }, 9);
	else if (pdu == REGISTER && what == 1) {
		label = tid; told = playing;
		vendor(tid, INTERIM, pdu, (const uint8_t[]){ 1, playing ? 1 : 2 }, 2);
	} else
		vendor(tid, REJECTED, pdu, (const uint8_t[]){ pdu == REGISTER || pdu == GET_CAPABILITIES ? 1 : 0 }, 1);
}

static int door(void)
{
	int s;
	if (fake) {
		struct sockaddr_un u = { .sun_family = AF_UNIX };
		snprintf(u.sun_path, sizeof(u.sun_path), "%s.buttons", fake); unlink(u.sun_path);
		s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
		if (bind(s, (void *)&u, sizeof(u)) < 0 || listen(s, 1) < 0) { close(s); return -1; }
		return s;
	}
	struct { uint16_t family, psm; uint8_t addr[6]; uint16_t cid; uint8_t type; } at = { .family = 31, .psm = PSM_AVCTP };
	struct { uint8_t level, key_size; } sec = { 2, 0 };
	s = socket(31, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
	if (s < 0)
		return -1;
	setsockopt(s, 274, 4, &sec, sizeof(sec));
	if (bind(s, (void *)&at, sizeof(at)) < 0 || listen(s, 1) < 0) { close(s); return -1; }
	return s;
}

static void *work(void *x)
{
	int lis = -1, before = A2DP_OFF, tried = 0;
	time_t since = 0;
	struct timespec t;

	(void)x;
	for (;;) {
		if (lis < 0 && (lis = door()) < 0) { sleep(1); continue; }
		struct pollfd p[2] = { { lis, POLLIN, 0 }, { conn, POLLIN, 0 } };
		poll(p, 2, 200);
		clock_gettime(CLOCK_MONOTONIC, &t);
		int st = a2dp_state;
		if (st >= A2DP_READY && before < A2DP_READY) { since = t.tv_sec; tried = 0; }
		before = st;
		if (p[0].revents) {
			int c = accept4(lis, NULL, NULL, SOCK_CLOEXEC);
			if (c >= 0) {
				if (conn >= 0) close(conn);
				conn = c; label = told = -1; p[1].revents = 0;
				msg("buttons: connected");
			} else { close(lis); lis = -1; }
		}
		if (conn >= 0 && p[1].revents) {
			uint8_t b[700];
			int n = recv(conn, b, sizeof(b), MSG_DONTWAIT);
			if (n > 0) packet(b, n);
			else if (n == 0 || (errno != EAGAIN && errno != EINTR)) { close(conn); conn = label = -1; msg("buttons: gone"); }
		}
		if (conn >= 0)
			tell_state();
		else if (!fake && st >= A2DP_READY && !tried && t.tv_sec - since >= 3) {       /* it waits for us */
			int mtu;
			tried = 1;
			conn = a2dp_dial(PSM_AVCTP, &mtu);
			label = told = -1;
			msg("buttons: %s", conn < 0 ? strerror(errno) : "connected by us");
		}
	}
	return NULL;
}

void avrcp_playing(int on) { playing = on; }

void avrcp_init(const char *pipe, const char *f)
{
	pthread_t th;
	fake = f;
	out = open(pipe, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	pthread_create(&th, NULL, work, NULL);
}
