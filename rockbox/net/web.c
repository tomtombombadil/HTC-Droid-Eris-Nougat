/* The web page of the player: shows the Music folder and takes files for it. Plain HTTP, one request for each connection.
 *   GET /                 the page (page.html)          GET /list?PATH        what is in a folder
 *   GET /get?PATH         a file                        PUT /file?PATH        a new file; its folders are made
 *   POST /mkdir?PATH      a new folder                  POST /delete?PATH     a file or a whole folder
 *   POST /login?CODE      the four digits that the phone shows; the answer is a cookie that everything but the page itself asks for
 * Everything that changes something needs the header X-EriSonic, which pages of other web sites can not send.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "net.h"

__asm__(".section .rodata\n.global page\n.global page_end\npage:\n.incbin \"" PAGE "\"\npage_end:\n.byte 0\n.previous\n");
extern const char page[], page_end[];

#define MOST 8          /* connections at a time */
#define PIECE 65536
volatile int web_files;
static const char *music, *spare;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int n_conns, number;
static char busy_name[100];
static long long busy_all, busy_got;
static char code[5], token[33];        /* the digits on the phone, and what a browser gets for them */
static int wrong;
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;

static void new_code(void)
{
	uint32_t r[5];
	do {
		if (getrandom(r, sizeof(r), 0) != sizeof(r)) abort();
	} while (r[0] >= 4294960000u);          /* every code as likely as any other */
	pthread_mutex_lock(&lock);
	snprintf(code, sizeof(code), "%04u", (unsigned)(r[0] % 10000));
	snprintf(token, sizeof(token), "%08x%08x%08x%08x", r[1], r[2], r[3], r[4]);
	pthread_mutex_unlock(&lock);
	wrong = 0;
}

void web_code(char *out)
{
	pthread_mutex_lock(&lock); memcpy(out, code, 5); pthread_mutex_unlock(&lock);
}

int web_busy(int *percent, char *name, int room)
{
	pthread_mutex_lock(&lock);
	int b = busy_name[0] != 0;
	*percent = busy_all ? busy_got * 100 / busy_all : 0;
	snprintf(name, room, "%s", busy_name);
	pthread_mutex_unlock(&lock);
	return b;
}

static void answer(int s, int code, const char *type, const char *body, int len)
{
	char h[300];
	int n = snprintf(h, sizeof(h), "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nConnection: close\r\n\r\n",
			 code, code == 200 ? "OK" : "No", type, len);
	if (send(s, h, n, MSG_MORE) == n)
		for (int at = 0; at < len && (n = send(s, body + at, len - at, 0)) > 0; at += n)
			;
}
static void say(int s, int code, const char *t) { answer(s, code, "text/plain; charset=utf-8", t, strlen(t)); }

static int nib(int c) { c |= 32; return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

/* the path of a request, inside the music folder whatever it says. What FAT can not store becomes _ ; 0 = no such path */
static int path_of(const char *q, char *out, size_t room)
{
	char d[1500], *p = d, *part, *s;
	size_t at = snprintf(out, room, "%s", music);
	for (; *q && p < d + sizeof(d) - 1; q++) {
		int c = (unsigned char)*q;
		if (c == '%') {
			if (nib(q[1]) < 0 || nib(q[2]) < 0)
				return 0;
			c = nib(q[1]) << 4 | nib(q[2]); q += 2;
		}
		*p++ = c < 32 || c == 127 || strchr("\"*:<>?|\\", c) ? '_' : c;
	}
	if (*q)
		return 0;
	*p = 0;
	for (part = strtok_r(d, "/", &s); part; part = strtok_r(NULL, "/", &s)) {
		size_t n = strlen(part);
		while (n && (part[n - 1] == '.' || part[n - 1] == ' '))
			part[--n] = 0;
		if (!n || part[0] == '.' || n > 240 || at + n + 2 > room)       /* no hidden ones, no way up */
			return 0;
		at += sprintf(out + at, "/%s", part);
	}
	return 1;
}

static int folders(char *path, int last)        /* makes them all; with last also the end of the path itself */
{
	struct stat st;
	for (char *p = path + strlen(music) + 1; p[-1] && (p = strchr(p, '/')); p++) {
		*p = 0;
		int r = mkdir(path, 0777);
		*p = '/';
		if (r < 0 && errno != EEXIST)
			return 0;
	}
	if (last && mkdir(path, 0777) < 0 && errno != EEXIST)
		return 0;
	return !last || (!stat(path, &st) && S_ISDIR(st.st_mode));
}

static void quoted(FILE *f, const char *s)
{
	fputc('"', f);
	for (; *s; s++)
		if (*s == '"' || *s == '\\') fprintf(f, "\\%c", *s);
		else if ((unsigned char)*s < 32) fprintf(f, "\\u%04x", *s);
		else fputc(*s, f);
	fputc('"', f);
}

static void list(int s, const char *path)
{
	struct statvfs v;
	struct dirent *e;
	struct stat st;
	char *b = NULL;
	size_t n = 0;
	int more = 0;
	DIR *d = opendir(path);
	FILE *f = d ? open_memstream(&b, &n) : NULL;
	if (!f) { if (d) closedir(d); say(s, 404, "That folder is gone"); return; }
	if (statvfs(path, &v)) memset(&v, 0, sizeof(v));
	fprintf(f, "{\"free\":%lld,\"items\":[", (long long)v.f_bavail * (long long)v.f_frsize);
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' || fstatat(dirfd(d), e->d_name, &st, 0))
			continue;
		fprintf(f, more++ ? ",{\"n\":" : "{\"n\":"); quoted(f, e->d_name);
		fprintf(f, S_ISDIR(st.st_mode) ? ",\"d\":1}" : ",\"s\":%lld}", (long long)st.st_size);
	}
	fprintf(f, "]}");
	closedir(d); fclose(f);
	answer(s, 200, "application/json", b, n);
	free(b);
}

static void give(int s, const char *path)
{
	struct stat st;
	char h[300];
	off_t at = 0;
	int f = open(path, O_RDONLY | O_CLOEXEC);
	if (f < 0 || fstat(f, &st) || !S_ISREG(st.st_mode)) { if (f >= 0) close(f); say(s, 404, "That file is gone"); return; }
	int n = snprintf(h, sizeof(h), "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n", (long long)st.st_size);
	if (send(s, h, n, MSG_MORE) == n)
		while (at < st.st_size && sendfile(s, f, &at, PIECE) > 0)
			;
	close(f);
}

/* the file goes to a spare place first: a connection that breaks leaves no half song */
static void take(int s, char *path, long long all, const char *first, int have)
{
	struct statvfs v;
	struct stat st;
	char tmp[300], *b = malloc(PIECE);
	const char *name = strrchr(path, '/') + 1, *bad = NULL;
	long long got = 0, flushed = 0;
	int n = 0;
	pthread_mutex_lock(&lock);
	snprintf(tmp, sizeof(tmp), "%s/upload-%d.tmp", spare, ++number);
	pthread_mutex_unlock(&lock);
	if (!b || !path[strlen(music)]) { free(b); say(s, 400, "No name"); return; }
	if (!stat(path, &st) && S_ISDIR(st.st_mode)) { free(b); say(s, 409, "There is a folder with this name"); return; }
	if (statvfs(music, &v) || (long long)v.f_bavail * (long long)v.f_frsize < all + (8 << 20)) { free(b); say(s, 507, "The card is full"); return; }
	int f = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (f < 0) { free(b); say(s, 500, strerror(errno)); return; }
	while (1) {
		if (have > all - got) have = all - got;
		if (have && write(f, first, have) != have) { bad = errno == ENOSPC ? "The card is full" : "The card does not take it"; break; }
		got += have;
		pthread_mutex_lock(&lock);
		snprintf(busy_name, sizeof(busy_name), "%s", name); busy_all = all; busy_got = got;
		pthread_mutex_unlock(&lock);
		if (got - flushed >= 1 << 20) {         /* small steps to the card: the song that plays is read from it, too */
			sync_file_range(f, flushed, got - flushed, SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER);
			posix_fadvise(f, flushed, got - flushed, POSIX_FADV_DONTNEED);
			flushed = got;
		}
		if (got == all)
			break;
		for (n = have = 0; have < PIECE && have < all - got && (n = recv(s, b + have, PIECE - have, 0)) > 0; have += n)
			;
		if (!have) { bad = "The connection broke"; break; }
		first = b;
	}
	if (!bad && fsync(f)) bad = "The card does not take it";
	close(f); free(b);
	if (!bad && (!folders(path, 0) || rename(tmp, path))) bad = strerror(errno);
	if (bad) unlink(tmp);
	pthread_mutex_lock(&lock);
	busy_name[0] = 0;
	if (!bad) web_files++;
	pthread_mutex_unlock(&lock);
	msg("file of %lld bytes: %s", all, bad ? bad : "taken");
	say(s, bad ? 500 : 200, bad ? bad : "OK");
}

static int wipe(char *path, int deep)
{
	struct dirent *e;
	struct stat st;
	int r = 0;
	size_t n = strlen(path);
	if (lstat(path, &st)) return -1;
	if (!S_ISDIR(st.st_mode)) return unlink(path);
	DIR *d = deep < 20 ? opendir(path) : NULL;
	if (!d) return -1;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || n + strlen(e->d_name) + 2 > 1800)
			continue;
		sprintf(path + n, "/%s", e->d_name);
		r |= wipe(path, deep + 1);
		path[n] = 0;
	}
	closedir(d);
	return r | rmdir(path);
}

static const char *header(const char *h, const char *name)
{
	size_t n = strlen(name);
	while ((h = strstr(h, "\r\n"))) {
		h += 2;
		if (!strncasecmp(h, name, n) && h[n] == ':')
			return h + n + 1 + strspn(h + n + 1, " ");
	}
	return NULL;
}

/* one try at a time and a second for a wrong one: nobody gets through 10000 codes, and after five wrong ones there is a new one */
static void login(int s, const char *try)
{
	char h[300];
	pthread_mutex_lock(&gate);
	if (strlen(try) == 4 && !strcmp(try, code)) {
		wrong = 0;
		int n = snprintf(h, sizeof(h), "HTTP/1.1 200 OK\r\nSet-Cookie: erisonic=%s; HttpOnly; SameSite=Strict; Path=/\r\nContent-Length: 2\r\nCache-Control: no-store\r\nConnection: close\r\n\r\nOK", token);
		if (send(s, h, n, 0) < 0) {}
		msg("browser let in");
	} else {
		sleep(1);
		if (++wrong >= 5) { new_code(); say(s, 403, "Wrong too often. The phone shows a new code now"); }
		else say(s, 403, "That is not the code on the phone");
		msg("wrong code");
	}
	pthread_mutex_unlock(&gate);
}

static int let_in(const char *cookies)
{
	char want[50], all[600];
	if (!cookies) return 0;
	snprintf(want, sizeof(want), "erisonic=%s", token);
	snprintf(all, sizeof(all), "%.*s", (int)strcspn(cookies, "\r"), cookies);
	return strstr(all, want) != NULL;
}

static void serve(int s)
{
	char b[8192], path[2100], verb[8], url[3000], *end = NULL;
	int have = 0, n;
	while (have < (int)sizeof(b) - 1 && (n = recv(s, b + have, sizeof(b) - 1 - have, 0)) > 0) {
		have += n; b[have] = 0;
		if ((end = strstr(b, "\r\n\r\n")))
			break;
	}
	if (!end || sscanf(b, "%7s %2999s", verb, url) != 2)
		return;
	end[2] = 0; end += 4; have -= end - b;
	/* the address is always typed as a number: a name means that another web site leads the browser here */
	const char *host = header(b, "Host"), *l = header(b, "Content-Length"), *ex = header(b, "Expect");
	if (!host || host[strspn(host, "0123456789.:")] != '\r') { say(s, 403, "Use the address shown on the phone"); return; }
	if (strlen(url) > 2990) { say(s, 414, "This name is too long"); return; }
	char *q = strchr(url, '?');
	if (q) *q++ = 0;
	if (!strcmp(verb, "GET") && !strcmp(url, "/")) { answer(s, 200, "text/html; charset=utf-8", page, page_end - page); return; }
	if (!strcmp(verb, "POST") && !strcmp(url, "/login")) {
		if (!header(b, "X-EriSonic")) say(s, 403, "Only from the page of the phone");
		else login(s, q ? q : "");
		return;
	}
	if (!let_in(header(b, "Cookie"))) { say(s, 401, "Type the code first"); return; }
	if (!path_of(q ? q : "", path, 1024)) { say(s, 400, "This name does not work"); return; }
	if (!strcmp(verb, "GET")) {
		if (!strcmp(url, "/list")) list(s, path);
		else if (!strcmp(url, "/get")) give(s, path);
		else say(s, 404, "Nothing here");
		return;
	}
	if (!header(b, "X-EriSonic")) { say(s, 403, "Only from the page of the phone"); return; }
	if (!strcmp(verb, "PUT") && !strcmp(url, "/file")) {
		if (l && atoll(l) < 0) l = NULL;
		if (!l) { say(s, 411, "How long is it?"); return; }
		if (ex && !strncasecmp(ex, "100-c", 5) && !have && send(s, "HTTP/1.1 100 Continue\r\n\r\n", 25, 0) < 0)
			return;
		take(s, path, atoll(l), end, have);
		return;
	}
	if (!strcmp(verb, "POST") && !strcmp(url, "/mkdir")) n = folders(path, 1);
	else if (!strcmp(verb, "POST") && !strcmp(url, "/delete") && path[strlen(music)]) { n = !wipe(path, 0); web_files++; }
	else { say(s, 404, "Nothing here"); return; }
	say(s, n ? 200 : 500, n ? "OK" : "That did not work");
}

static void *conn(void *x)
{
	int s = (long)x;
	char b[4096];
	setpriority(PRIO_PROCESS, syscall(SYS_gettid), 10);     /* after the music */
	serve(s);
	shutdown(s, SHUT_WR);
	/* read what still comes: closing before that would throw our answer away. A refused file can be long, so not for ever */
	struct timeval t = { 2, 0 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
	for (int i = 0; i < 2000 && recv(s, b, sizeof(b), 0) > 0; i++)
		;
	close(s);
	pthread_mutex_lock(&lock); n_conns--; pthread_mutex_unlock(&lock);
	return NULL;
}

static void *door(void *x)
{
	pthread_attr_t a;
	pthread_attr_init(&a); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED); pthread_attr_setstacksize(&a, 160 << 10);
	for (;;) {
		int s = accept4((long)x, NULL, NULL, SOCK_CLOEXEC), full;
		pthread_t t;
		struct timeval w = { 30, 0 };
		if (s < 0) { usleep(100000); continue; }
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &w, sizeof(w)); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &w, sizeof(w));
		pthread_mutex_lock(&lock); full = n_conns >= MOST; n_conns += !full; pthread_mutex_unlock(&lock);
		if (full) close(s);
		else if (pthread_create(&t, &a, conn, (void *)(long)s)) { close(s); pthread_mutex_lock(&lock); n_conns--; pthread_mutex_unlock(&lock); }
	}
	return NULL;
}

int web_start(const char *m, const char *sp, int port)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
	int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), on = 1;
	pthread_t t;
	music = m; spare = sp; new_code();
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
	return s >= 0 && !bind(s, (void *)&a, sizeof(a)) && !listen(s, 8) && !pthread_create(&t, NULL, door, (void *)(long)s);
}
