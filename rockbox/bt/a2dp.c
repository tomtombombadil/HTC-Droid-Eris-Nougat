/*
 * A2DP source for EriSonic: sets up the connection (AVDTP), takes 44.1 kHz stereo samples from a pipe, packs them as SBC and sends
 * them at the speed they are played. No samples for a while = the headphones are told to rest.
 *
 * GPL v2 or later, as Rockbox. The encoder is BlueZ's libsbc (LGPL v2.1 or later).
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "a2dp.h"
#include "sbc/sbc.h"

enum { DISCOVER = 1, GET_CAPS = 2, SET_CONF = 3, OPEN = 6, START = 7, CLOSE = 8, SUSPEND = 9, ABORT = 10, GET_ALL_CAPS = 12 };
enum { M_CMD = 0, M_UNKNOWN = 1, M_ACCEPT = 2, M_REJECT = 3 };
#define PSM_AVDTP   25
#define RATE        44100
#define LEAD_US     180000      /* sent ahead of what is heard: the headphones keep it for bad moments */
#define REST_US     4000000     /* no music for so long: suspend */

volatile int a2dp_state;
char a2dp_note[100];
static volatile int stop;
static int pcm = -1, wake = -1, running;
static const char *fake;
unsigned char a2dp_addr[6];
#define addr a2dp_addr
static uint8_t label;
static pthread_t th;
/* what we can do: 44.1 kHz, all channel modes, 4 to 16 blocks, 4 and 8 subbands, both kinds of allocation */
static const uint8_t our_caps[] = { 1, 0, 7, 6, 0, 0, 0x2f, 0xff, 2, 53 };

static long long now_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

static void tell(int state, const char *note)
{
	a2dp_state = state;
	if (note) {
		snprintf(a2dp_note, sizeof(a2dp_note), "%s", note);
		msg("music: %s", note);
	}
	if (wake >= 0 && write(wake, "a", 1) < 0) {}
}

/* one L2CAP connection, or a local socket for the tests. *mtu: the largest packet the other side takes */
int a2dp_dial(int psm, int *mtu)
{
	int fd, err = 0;
	socklen_t len;

	if (fake) {
		struct sockaddr_un u = { .sun_family = AF_UNIX };
		snprintf(u.sun_path, sizeof(u.sun_path), "%s", fake);
		fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
		if (fd >= 0 && connect(fd, (void *)&u, sizeof(u)) < 0) {
			close(fd);
			return -1;
		}
		*mtu = 672;
		return fd;
	}
	struct { uint16_t family, psm; uint8_t addr[6]; uint16_t cid; uint8_t type; } to = { .family = 31, .psm = psm };
	struct { uint8_t level, key_size; } sec = { 2, 0 };
	struct { uint16_t omtu, imtu, flush; uint8_t mode, fcs, max_tx; uint16_t win; } opt;
	_Static_assert(sizeof(to) == 14 && sizeof(opt) == 12, "as in the kernel");

	memcpy(to.addr, addr, 6);
	fd = socket(31, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0)
		return -1;
	setsockopt(fd, 274, 4, &sec, sizeof(sec));              /* encrypted, with the key from pairing */
	if (connect(fd, (void *)&to, sizeof(to)) < 0 && errno != EINPROGRESS)
		goto bad;
	for (long long end = now_us() + 20000000; ; ) {
		struct pollfd p = { fd, POLLOUT, 0 };
		if (stop || now_us() > end) { errno = ETIMEDOUT; goto bad; }
		if (poll(&p, 1, 200) > 0)
			break;
	}
	len = sizeof(err);
	if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) < 0 || err) {
		errno = err;
		goto bad;
	}
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
	len = sizeof(opt); *mtu = 672;
	if (!getsockopt(fd, 6, 1, &opt, &len) && opt.omtu >= 48)
		*mtu = opt.omtu;
	return fd;
bad:
	err = errno; close(fd); errno = err;
	return -1;
}

static void answer(int sg, const uint8_t *q, int type, const void *data, int len)
{
	uint8_t b[64] = { (q[0] & 0xf0) | type, q[1] & 0x3f };
	memcpy(b + 2, data, len);
	if (send(sg, b, 2 + len, MSG_NOSIGNAL) < 0) {}
}

/* the headphones ask us something. Returns the signal if it ends or pauses the music */
static int asked(int sg, const uint8_t *q)
{
	static const uint8_t ends[] = { 1 << 2, 0 };            /* end point 1, audio, a source */
	static const uint8_t no = 0x19;                         /* not supported now */
	int s = q[1] & 0x3f;

	switch (s) {
	case DISCOVER: answer(sg, q, M_ACCEPT, ends, 2); return 0;
	case GET_CAPS: case GET_ALL_CAPS: answer(sg, q, M_ACCEPT, our_caps, sizeof(our_caps)); return 0;
	case START: case SUSPEND: case CLOSE: case ABORT: answer(sg, q, M_ACCEPT, NULL, 0); return s;
	default: answer(sg, q, M_REJECT, &no, 1); return 0;
	}
}

/* sends a command and waits for the answer: its length without the header, -1 if refused or none comes */
static int ask(int sg, int s, const void *data, int len, uint8_t *r, int room)
{
	uint8_t b[64] = { (label = (label + 1) & 15) << 4, s }, in[700];
	long long end = now_us() + 6000000;

	memcpy(b + 2, data, len);
	if (send(sg, b, 2 + len, MSG_NOSIGNAL) < 0)
		return -1;
	while (!stop && now_us() < end) {
		struct pollfd p = { sg, POLLIN, 0 };
		if (poll(&p, 1, 200) <= 0)
			continue;
		int n = recv(sg, in, sizeof(in), 0);
		if (n < 2)
			return -1;
		if ((in[0] & 3) == M_CMD) {
			asked(sg, in);
			continue;
		}
		if (in[0] >> 4 != label)
			continue;
		if ((in[0] & 3) != M_ACCEPT) {
			msg("avdtp: %d refused, %02x %02x", s, n > 2 ? in[2] : 0, n > 3 ? in[3] : 0);
			return -1;
		}
		n = n - 2 > room ? room : n - 2;
		if (r)
			memcpy(r, in + 2, n);
		return n;
	}
	msg("avdtp: no answer to %d", s);
	return -1;
}

/* the SBC settings both can do, best first */
static int choose(const uint8_t *c, uint8_t *o)
{
	if (!(c[0] & 0x20))
		return 0;
	o[0] = 0x20 | (c[0] & 1 ? 1 : c[0] & 2 ? 2 : c[0] & 4 ? 4 : 0);
	o[1] = (c[1] & 0x10 ? 0x10 : c[1] & 0x20 ? 0x20 : c[1] & 0x40 ? 0x40 : 0x80) | (c[1] & 4 ? 4 : 8) | (c[1] & 1 ? 1 : 2);
	o[2] = c[2] < 2 ? 2 : c[2];
	o[3] = c[3] > 53 ? 53 : c[3];
	if (o[0] & 4 && o[3] > 31)
		o[3] = 31;                      /* two separate channels need twice as much */
	return (o[0] & 15) && o[3] >= o[2];
}

static int negotiate(int sg, uint8_t *conf, int *sep)
{
	uint8_t r[128], c[128];
	int n = ask(sg, DISCOVER, NULL, 0, r, sizeof(r));

	for (int i = 0; i + 1 < n; i += 2) {
		uint8_t id = r[i] & 0xfc;
		if ((r[i] & 2) || r[i + 1] >> 4 || !(r[i + 1] & 8))
			continue;                                       /* in use, not audio, or not a player */
		int k = ask(sg, GET_CAPS, &id, 1, c, sizeof(c));
		for (int p = 0; p + 1 < k && p + 2 + c[p + 1] <= k; p += 2 + c[p + 1])
			if (c[p] == 7 && c[p + 1] >= 6 && !(c[p + 2] >> 4) && !c[p + 3] && choose(c + p + 4, conf)) {
				uint8_t set[12] = { id, 1 << 2, 1, 0, 7, 6, 0, 0, conf[0], conf[1], conf[2], conf[3] };
				msg("sbc: they can %02x %02x %d-%d, we take %02x %02x %d", c[p + 4], c[p + 5], c[p + 6], c[p + 7], conf[0], conf[1], conf[3]);
				if (ask(sg, SET_CONF, set, 12, NULL, 0) < 0 || ask(sg, OPEN, &id, 1, NULL, 0) < 0)
					return 0;
				*sep = id;
				return 1;
			}
	}
	return 0;
}

static void play(int sg, int tr, int mtu, const uint8_t *conf, uint8_t sep)
{
	sbc_t sbc;
	uint8_t in[8 * 1024], out[1024];
	unsigned seq = 0, stamp = 0, packets = 0, late = 0;
	int have = 0, started = 0;
	long long t0 = 0, sent = 0, last = now_us(), cpu = 0;

	if (sbc_init_a2dp(&sbc, 0, conf, 4) < 0) {
		tell(A2DP_READY, "the encoder refused the settings");
		return;
	}
	sbc.endian = SBC_LE;
	sbc.bitpool = conf[3];          /* the library leaves it at 32 */
	int code = sbc_get_codesize(&sbc), frame = sbc_get_frame_length(&sbc);
	if (mtu > (int)sizeof(out))
		mtu = sizeof(out);
	int fit = (mtu - 13) / frame;
	fit = fit > 15 ? 15 : fit < 1 ? 1 : fit;
	int want = fit * code;
	msg("sbc: %d bytes a frame, %d frames a packet, %d kbit/s", frame, fit, (int)(8LL * frame * RATE / (code / 4) / 1000));
	while (read(pcm, in, sizeof(in)) > 0)           /* left over from the last connection */
		;
	tell(A2DP_READY, "");

	while (!stop) {
		long long now = now_us(), due = started ? t0 + sent * 1000000 / RATE - LEAD_US : now;
		int ms = due > now ? (due - now + 999) / 1000 : 0;
		struct pollfd p[3] = { { sg, POLLIN, 0 }, { ms ? -1 : pcm, POLLIN, 0 }, { tr, 0, 0 } };

		if (poll(p, 3, ms ? ms : 200) < 0 && errno != EINTR)
			break;
		if (p[2].revents & (POLLERR | POLLHUP))
			break;
		if (p[0].revents) {
			uint8_t q[700];
			int n = recv(sg, q, sizeof(q), 0);
			if (n < 2)
				break;
			if (!(q[0] & 3)) {
				int s = asked(sg, q);
				if (s == CLOSE || s == ABORT)
					break;
				if (s == SUSPEND && started) {
					started = 0;
					tell(A2DP_READY, NULL);
				}
			}
		}
		now = now_us();
		if (!(p[1].revents & POLLIN)) {
			if (started && !ms && now - last > REST_US) {
				if (ask(sg, SUSPEND, &sep, 1, NULL, 0) < 0)
					break;
				started = have = 0;
				msg("music: rest after %u packets, %u late", packets, late);
				tell(A2DP_READY, NULL);
			}
			continue;
		}
		int n = read(pcm, in + have, want - have);
		if (n <= 0)
			continue;
		last = now; have += n;
		if (have < want)
			continue;
		have = 0;
		if (!started) {
			if (ask(sg, START, &sep, 1, NULL, 0) < 0)
				break;
			started = 1; sent = 0; t0 = now_us();
			tell(A2DP_PLAYING, NULL);
		} else if (now > t0 + sent * 1000000 / RATE + 20000) {
			late++;                 /* the music came too slowly: start the clock again */
			sent = 0; t0 = now;
		}
		struct timespec a, b;
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
		int at = 13;
		for (int i = 0; i < fit; i++) {
			ssize_t w = 0;
			if (sbc_encode(&sbc, in + i * code, code, out + at, sizeof(out) - at, &w) != code)
				break;
			at += w;
		}
		clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
		cpu += (b.tv_sec - a.tv_sec) * 1000000LL + (b.tv_nsec - a.tv_nsec) / 1000;
		uint8_t h[13] = { 0x80, 96, seq >> 8, seq, stamp >> 24, stamp >> 16, stamp >> 8, stamp, 0, 0, 0, 1, fit };
		memcpy(out, h, 13);
		if (send(tr, out, at, MSG_NOSIGNAL) < 0) {
			msg("send: %s", strerror(errno));
			break;
		}
		seq++; stamp += want / 4; sent += want / 4;
		if (++packets % 2000 == 0)
			msg("music: %u packets, %u late, encoder %lld %% of the processor", packets, late, cpu * RATE / (2000LL * (want / 4)) / 10000), cpu = 0;
	}
	msg("music: over after %u packets, %u late", packets, late);
	sbc_finish(&sbc);
}

static void *work(void *x)
{
	int sg, tr = -1, mtu = 672, m2, sep = 0;
	uint8_t conf[4];
	char why[100] = "";

	(void)x;
	pthread_setschedparam(pthread_self(), SCHED_FIFO, &(struct sched_param){ .sched_priority = 45 });       /* right after the player's own sound thread */
	tell(A2DP_CONNECTING, NULL);
	sg = a2dp_dial(PSM_AVDTP, &m2);
	if (sg < 0)
		snprintf(why, sizeof(why), "No connection: %s", strerror(errno));
	else if (!negotiate(sg, conf, &sep))
		snprintf(why, sizeof(why), "The device does not take music");
	else if ((tr = a2dp_dial(PSM_AVDTP, &mtu)) < 0)
		snprintf(why, sizeof(why), "No music channel: %s", strerror(errno));
	else {
		play(sg, tr, mtu, conf, sep);
		if (!stop)
			snprintf(why, sizeof(why), "Disconnected");
	}
	if (tr >= 0)
		close(tr);
	if (sg >= 0)
		close(sg);
	tell(A2DP_OFF, why);
	return NULL;
}

void a2dp_init(const char *pipe, int wake_fd, const char *f)
{
	wake = wake_fd; fake = f;
	pcm = open(pipe, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (pcm < 0)
		msg("%s: %s", pipe, strerror(errno));
	else
		fcntl(pcm, F_SETPIPE_SZ, 16384);        /* 0.09 s: what is in here is still heard after a pause */
}

void a2dp_close(void)
{
	if (!running)
		return;
	stop = 1; pthread_join(th, NULL);
	stop = running = 0;
}

void a2dp_connect(const uint8_t *a)
{
	a2dp_close();
	memcpy(addr, a, 6);
	running = !pthread_create(&th, NULL, work, NULL);
}
