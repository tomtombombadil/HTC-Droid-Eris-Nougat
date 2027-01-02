/* Preloaded into the player on the build machine: a file as screen, a pipe as touch panel and keys, made-up battery files,
 * a sound card that swallows everything. Never goes to the phone. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <alsa/asoundlib.h>

#define DIR "/tmp/eris/"
static int fb = -1, ev = -1;

static int my_open(const char *path, int flags, int mode)
{
	static int (*real)(const char *, int, ...);
	int fd;

	if (!real)
		real = dlsym(RTLD_NEXT, "open64");
	if (!strcmp(path, "/dev/fb0"))
		return fb = real(DIR "fb.raw", O_RDWR);
	if (!strcmp(path, "/dev/input/event0"))
		return ev = real(DIR "event0", O_RDWR | O_NONBLOCK);
	if (!strncmp(path, "/dev/input/", 11))
		return -1;
	if (!strcmp(path, "/sys/power/state"))	/* sleeps no time at all, but takes notes */
		return real(DIR "slept", O_WRONLY | O_CREAT | O_APPEND, 0644);
	if (!strcmp(path, "/sys/module/hero_suspend/parameters/last"))
		return real(DIR "last", O_RDONLY);
	fd = real(path, flags, mode);
	return fd;
}
#define MODE int mode = 0; if (flags & O_CREAT) { va_list a; va_start(a, flags); mode = va_arg(a, int); va_end(a); }
int open(const char *path, int flags, ...) { MODE return my_open(path, flags, mode); }
int open64(const char *path, int flags, ...) { MODE return my_open(path, flags, mode); }

static FILE *my_fopen(const char *path, const char *m)
{
	static FILE *(*real)(const char *, const char *);
	char p[200];

	if (!real)
		real = dlsym(RTLD_NEXT, "fopen64");
	if (!strncmp(path, "/sys/class/power_supply/", 24)) {
		snprintf(p, sizeof(p), DIR "ps/%s", path + 24);
		path = p;
	}
	if (!strcmp(path, "/sys/class/graphics/fb0/blank"))
		path = DIR "blank";
	return real(path, m);
}
FILE *fopen(const char *path, const char *m) { return my_fopen(path, m); }
FILE *fopen64(const char *path, const char *m) { return my_fopen(path, m); }

/* Ubuntu's ARM compiler turns ioctl() into this one (64 bit times) */
int __ioctl_time64(int fd, unsigned long req, ...) __attribute__((alias("my_ioctl")));
int plain_ioctl(int fd, unsigned long req, ...) __asm__("ioctl") __attribute__((alias("my_ioctl")));
int my_ioctl(int fd, unsigned long req, ...)
{
	static int (*real)(int, unsigned long, ...);
	va_list a;
	void *arg;

	va_start(a, req); arg = va_arg(a, void *); va_end(a);
	if (!real)
		real = dlsym(RTLD_NEXT, "ioctl");
	if (fd >= 0 && fd == fb) {
		if (req == FBIOGET_FSCREENINFO) {
			struct fb_fix_screeninfo *f = arg;
			memset(f, 0, sizeof(*f)); f->smem_len = 320 * 480 * 2; f->line_length = 640;
		} else if (req == FBIOGET_VSCREENINFO) {
			struct fb_var_screeninfo *v = arg;
			memset(v, 0, sizeof(*v)); v->xres = v->xres_virtual = 320; v->yres = v->yres_virtual = 480; v->bits_per_pixel = 16;
		} else if (!access(DIR "stall", F_OK)) {	/* a screen that takes its time: nothing else runs in this thread, not even signals */
			sigset_t a, old;

			sigfillset(&a); pthread_sigmask(SIG_BLOCK, &a, &old);
			int ms = 0; FILE *f = fopen(DIR "stall", "r");	/* the file may say how long */
			if (f) { if (fscanf(f, "%d", &ms) != 1) ms = 600; fclose(f); }
			usleep(ms * 1000); unlink(DIR "stall");
			pthread_sigmask(SIG_SETMASK, &old, NULL);
		}
		return 0;
	}
	if (fd >= 0 && fd == ev) {
		if (_IOC_NR(req) == 0x06) { strcpy(arg, "touch and keys"); return 0; }
		if (_IOC_NR(req) == 0x20 + EV_SW) { memset(arg, 0, _IOC_SIZE(req)); *(unsigned char *)arg = 1 << SW_HEADPHONE_INSERT; return 0; }
		if (_IOC_NR(req) == 0x1b) {	/* switches: headphones are in while the file exists */
			memset(arg, 0, _IOC_SIZE(req));
			if (!access(DIR "plug", F_OK))
				*(unsigned char *)arg = 1 << SW_HEADPHONE_INSERT;
			return 0;
		}
		if (_IOC_NR(req) < 0x40 || _IOC_SIZE(req) < sizeof(struct input_absinfo)) { errno = EINVAL; return -1; }
		/* the phone's own touch range is not 320x480 either: the player must scale */
		((struct input_absinfo *)arg)->maximum = _IOC_NR(req) == 0x40 + ABS_MT_POSITION_X ? 639 : 959;
		return 0;
	}
	return real(fd, req, arg);
}

/* A sound card with a clock: takes samples as fast as a real one, raises SIGIO like one, keeps all it got in sound.raw */
static snd_pcm_state_t st = SND_PCM_STATE_OPEN;
static snd_async_callback_t cb;
static snd_pcm_t *card;
static long long t0;
static long appl, bufsz = 4096, total, xruns;
static unsigned int rate = 44100;
static int raw = -1;

static long long now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000LL + t.tv_nsec / 1000; }
static void note(void)
{
	char s[100];
	int fd = my_open(DIR "sound.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);

	write(fd, s, snprintf(s, sizeof(s), "%u %ld %ld\n", rate, total, xruns));
	close(fd);
}
static long long fed, looked, stopped_at;
static long stopped;		/* gaps while the whole machine stood still: an idle thread was late as well */
static void *heart(void *x)
{
	sigset_t a;

	sigfillset(&a); pthread_sigmask(SIG_BLOCK, &a, NULL);
	for (;;) { long long t = now(); usleep(10000); if (now() - t > 110000) stopped_at = now(); }
}
static void clock_card(void)
{
	if (st == SND_PCM_STATE_RUNNING && (now() - t0) * rate / 1000000 > appl) {
		/* whose fault? late: the sound thread slept; tries without data: the player had nothing to give */
		int machine;

		usleep(20000); machine = now() - stopped_at < 250000;
		st = SND_PCM_STATE_XRUN; if (machine) stopped++; else xruns++; note();
		fprintf(stderr, "GAP%s at %lld ms: last sound %lld ms ago, last look %lld ms ago, screen hanging: %d\n", machine ? " (the whole machine stood still, not counted)" : "", now() / 1000 % 10000000,
			(now() - fed) / 1000, (now() - looked) / 1000, !access(DIR "stall", F_OK));
	}
	looked = now();
}
static void on_sigio(int s) { int e = errno; if (cb) cb((snd_async_handler_t *)&cb); errno = e; }
static void *ticker(void *x)
{
	sigset_t a;

	sigfillset(&a); pthread_sigmask(SIG_BLOCK, &a, NULL);
	for (;;) { usleep(8000); if (st == SND_PCM_STATE_RUNNING || st == SND_PCM_STATE_XRUN) kill(getpid(), SIGIO); }
}
int snd_pcm_open(snd_pcm_t **h, const char *name, snd_pcm_stream_t s, int mode)
{
	static int (*real)(snd_pcm_t **, const char *, snd_pcm_stream_t, int);
	int r;

	if (!real)
		real = dlsym(RTLD_NEXT, "snd_pcm_open");
	fprintf(stderr, "sound device %s\n", name);
	r = real(h, "null", s, mode); card = *h;
	{ static pthread_t t; if (!t) pthread_create(&t, NULL, heart, NULL); }
	raw = my_open(DIR "sound.raw", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	return r;
}
int snd_async_add_pcm_handler(snd_async_handler_t **h, snd_pcm_t *p, snd_async_callback_t c, void *d)
{
	struct sigaction sa = { .sa_handler = on_sigio, .sa_flags = SA_RESTART };
	pthread_t t;

	cb = c; *h = (snd_async_handler_t *)&cb; sigaction(SIGIO, &sa, NULL);
	return pthread_create(&t, NULL, ticker, NULL);
}
int snd_async_del_handler(snd_async_handler_t *h) { cb = NULL; return 0; }
snd_pcm_t *snd_async_handler_get_pcm(snd_async_handler_t *h) { return card; }
int snd_pcm_hw_params(snd_pcm_t *p, snd_pcm_hw_params_t *w)
{
	static int (*real)(snd_pcm_t *, snd_pcm_hw_params_t *);
	snd_pcm_uframes_t b;
	int r;

	if (!real)
		real = dlsym(RTLD_NEXT, "snd_pcm_hw_params");
	r = real(p, w);
	if (r >= 0) {
		snd_pcm_hw_params_get_rate(w, &rate, NULL); snd_pcm_hw_params_get_buffer_size(w, &b); bufsz = b;
		fprintf(stderr, "sound %u Hz, buffer %ld frames\n", rate, bufsz);
		st = SND_PCM_STATE_PREPARED; appl = 0;
		{ char s[60]; int fd = my_open(DIR "rates.txt", O_WRONLY | O_CREAT | O_APPEND, 0644); write(fd, s, snprintf(s, sizeof(s), "%ld %u\n", total, rate)); close(fd); }
	}
	return r;
}
snd_pcm_state_t snd_pcm_state(snd_pcm_t *p) { clock_card(); return st; }
int snd_pcm_prepare(snd_pcm_t *p) { st = SND_PCM_STATE_PREPARED; appl = 0; return 0; }
int snd_pcm_recover(snd_pcm_t *p, int e, int s) { return snd_pcm_prepare(p); }
int snd_pcm_start(snd_pcm_t *p) { if (st != SND_PCM_STATE_PREPARED) return -EBADFD; t0 = now(); st = SND_PCM_STATE_RUNNING; return 0; }
int snd_pcm_drop(snd_pcm_t *p) { st = SND_PCM_STATE_SETUP; return 0; }
int snd_pcm_drain(snd_pcm_t *p) { st = SND_PCM_STATE_SETUP; note(); return 0; }
snd_pcm_sframes_t snd_pcm_avail_update(snd_pcm_t *p)
{
	clock_card();
	if (st == SND_PCM_STATE_XRUN)
		return -EPIPE;
	return bufsz - appl + (st == SND_PCM_STATE_RUNNING ? (now() - t0) * rate / 1000000 : 0);
}
snd_pcm_sframes_t snd_pcm_writei(snd_pcm_t *p, const void *d, snd_pcm_uframes_t n)
{
	clock_card();
	if (st == SND_PCM_STATE_XRUN)
		return -EPIPE;
	write(raw, d, n * 4); appl += n; total += n; fed = now();
	if (st == SND_PCM_STATE_PREPARED && appl >= bufsz / 2)
		snd_pcm_start(p);
	note();
	return n;
}
