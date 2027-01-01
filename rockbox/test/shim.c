/* Preloaded into the player on the build machine: a file as screen, a pipe as touch panel and keys, made-up battery files,
 * a sound card that swallows everything. Never goes to the phone. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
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
		}
		return 0;
	}
	if (fd >= 0 && fd == ev) {
		if (_IOC_NR(req) == 0x06) { strcpy(arg, "touch and keys"); return 0; }
		/* the phone's own touch range is not 320x480 either: the player must scale */
		((struct input_absinfo *)arg)->maximum = _IOC_NR(req) == 0x40 + ABS_MT_POSITION_X ? 639 : 959;
		return 0;
	}
	return real(fd, req, arg);
}

int snd_pcm_open(snd_pcm_t **h, const char *name, snd_pcm_stream_t s, int mode)
{
	static int (*real)(snd_pcm_t **, const char *, snd_pcm_stream_t, int);
	if (!real)
		real = dlsym(RTLD_NEXT, "snd_pcm_open");
	fprintf(stderr, "sound device %s\n", name);
	return real(h, "null", s, mode);
}
int snd_async_add_pcm_handler(snd_async_handler_t **h, snd_pcm_t *p, snd_async_callback_t c, void *d) { *h = NULL; return 0; }
