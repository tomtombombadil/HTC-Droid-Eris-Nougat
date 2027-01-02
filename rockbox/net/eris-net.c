/* eris-net: Wi-Fi of the EriSonic player. wpa_supplicant talks to the router, busybox gets the address, this tells them what to do and hosts
 * the page that takes music (web.c). It runs only while the Wi-Fi page is open on the phone.
 *
 *   eris-net FOLDER MUSIC SPARE SOCKET INTERFACE PORT
 *
 * FOLDER/ctl takes orders, one in a line: scan | join HEXNAME [PASSWORD] | forget HEXNAME | quit
 * FOLDER/state says how things are:
 *   state starting|idle|scanning|joining|on|failed      addr ADDRESS      code DIGITS      ssid NAME      note TEXT
 *   files N (received since the start)                  busy PERCENT NAME
 *   net HEXNAME KIND SAVED STRENGTH NAME                KIND: 0 open, 1 password, 2 we can not join it
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "net.h"

struct net { char hex[65]; int kind, saved, level, id; };
static struct net nets[40];
static int n_nets;
static const char *dir, *sock_name, *iface;
static int ask = -1, events = -1;       /* two connections to wpa_supplicant: questions, and what it tells by itself */
static char note[100], ssid[65], joining[65], addr[40];
static int connected, scanning, clean = 1, fresh = -1;     /* fresh: a network that has not worked yet */
static long join_until, dhcp_since, next_scan, started;
static pid_t dhcp;

static long now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec;
}

void msg(const char *fmt, ...)
{
	va_list ap;
	char b[400];
	va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
	printf("net %ld %s\n", now(), b); fflush(stdout);
}

static int nib(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

/* wpa_supplicant writes names with \xNN, \", \\, \e, \n, \r, \t; here they are kept in hex */
static void to_hex(const char *s, char *out)
{
	int n = 0;
	for (; *s && *s != '\n' && n < 32; n++, s++) {
		int c = (unsigned char)*s;
		if (c == '\\' && s[1]) {
			s++;
			if (*s == 'x' && nib(s[1]) >= 0 && nib(s[2]) >= 0) { c = nib(s[1]) << 4 | nib(s[2]); s += 2; }
			else c = *s == 'n' ? 10 : *s == 'r' ? 13 : *s == 't' ? 9 : *s == 'e' ? 27 : *s;
		}
		sprintf(out + 2 * n, "%02x", c);
	}
	out[2 * n] = 0;
}

static const char *name_of(const char *hex)
{
	static char b[33];
	int n = 0;
	for (; hex[0] && hex[1] && n < 32; hex += 2, n++) {
		int c = nib(hex[0]) << 4 | nib(hex[1]);
		b[n] = c < 32 ? ' ' : c;
	}
	b[n] = 0;
	return b;
}

static void show(void)
{
	static char was[6000];
	char code[5];
	web_code(code);
	char b[sizeof(was)], a[220], c[220];
	const char *st = ask < 0 ? now() - started > 15 ? "failed" : "starting" : connected && addr[0] ? "on" : joining[0] || connected ? "joining" : scanning && !n_nets ? "scanning" : "idle";
	int n = snprintf(b, sizeof(b), "state %s\naddr %s\ncode %s\nssid %s\nnote %s\nfiles %d\n", st, addr, code, name_of(connected ? ssid : joining), note, web_files), pct;
	char what[100];
	if (web_busy(&pct, what, sizeof(what)))
		n += snprintf(b + n, sizeof(b) - n, "busy %d %s\n", pct, what);
	for (int i = 0; i < n_nets && n < (int)sizeof(b) - 200; i++)
		n += snprintf(b + n, sizeof(b) - n, "net %s %d %d %d %s\n", nets[i].hex, nets[i].kind, nets[i].saved, nets[i].level, name_of(nets[i].hex));
	if (!strcmp(b, was))
		return;
	strcpy(was, b);
	snprintf(a, sizeof(a), "%s/state.new", dir); snprintf(c, sizeof(c), "%s/state", dir);
	FILE *f = fopen(a, "w");
	if (f) { fputs(b, f); fclose(f); rename(a, c); }
}

static int wpa_open(const char *own)
{
	struct sockaddr_un me = { AF_UNIX, "" }, to = { AF_UNIX, "" };
	int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	snprintf(me.sun_path, sizeof(me.sun_path), "%s/%s", dir, own); unlink(me.sun_path);
	snprintf(to.sun_path, sizeof(to.sun_path), "%s", sock_name);
	if (bind(s, (void *)&me, sizeof(me)) < 0 || connect(s, (void *)&to, sizeof(to)) < 0) { close(s); return -1; }
	return s;
}

/* one question, one answer; "" if there is none */
static const char *wpa(const char *fmt, ...)
{
	static char a[8192];
	char q[300];
	struct pollfd p = { ask, POLLIN, 0 };
	va_list ap;
	int n;
	va_start(ap, fmt); vsnprintf(q, sizeof(q), fmt, ap); va_end(ap);
	a[0] = 0;
	while (recv(ask, a, sizeof(a), MSG_DONTWAIT) > 0)
		;
	if (send(ask, q, strlen(q), 0) < 0 || poll(&p, 1, 5000) <= 0 || (n = recv(ask, a, sizeof(a) - 1, 0)) < 0)
		n = 0;
	a[n] = 0;
	return a;
}
static int ok(const char *a) { return !strncmp(a, "OK", 2); }

static struct net *find(const char *hex)
{
	for (int i = 0; i < n_nets; i++)
		if (!strcmp(nets[i].hex, hex))
			return nets + i;
	return NULL;
}

/* what is in the air, with what we know already. Strongest first after an order to search; after that every network keeps its place: somebody may be
 * about to tap it */
static void look(void)
{
	static char b[8192];
	char *l, *s, *f[5];
	if (clean) n_nets = 0;
	for (int i = 0; i < n_nets; i++) { nets[i].saved = 0; nets[i].id = -1; nets[i].level = -100; }
	snprintf(b, sizeof(b), "%s", wpa("SCAN_RESULTS"));
	for (l = strtok_r(b, "\n", &s); l; l = strtok_r(NULL, "\n", &s)) {
		int k = 0, kind;
		char hex[65];
		for (f[k++] = l; k < 5 && (l = strchr(l, '\t')); f[k++] = l)
			*l++ = 0;
		if (k < 5 || !f[4][0])
			continue;
		to_hex(f[4], hex);
		if (!strncmp(hex, "00", 2))             /* hides its name */
			continue;
		kind = strstr(f[3], "PSK") ? 1 : strstr(f[3], "WPA") || strstr(f[3], "WEP") || strstr(f[3], "RSN") || strstr(f[3], "SAE") || strstr(f[3], "OWE") ? 2 : 0;
		struct net *n = find(hex);
		if (n) { if (atoi(f[2]) > n->level) n->level = atoi(f[2]); continue; }
		if (n_nets == 40)
			break;
		n = nets + n_nets++;
		*n = (struct net){ .kind = kind, .level = atoi(f[2]), .id = -1 };
		strcpy(n->hex, hex);
	}
	for (int i = 1; clean && i < n_nets; i++)
		for (int k = i; k && nets[k].level > nets[k - 1].level; k--) { struct net t = nets[k]; nets[k] = nets[k - 1]; nets[k - 1] = t; }
	if (n_nets) clean = 0;
	snprintf(b, sizeof(b), "%s", wpa("LIST_NETWORKS"));
	for (l = strtok_r(b, "\n", &s); l; l = strtok_r(NULL, "\n", &s)) {
		char hex[65], *t = strchr(l, '\t'), *e;
		if (!t || l[0] < '0' || l[0] > '9')
			continue;
		*t++ = 0;
		if ((e = strchr(t, '\t')))
			*e = 0;
		to_hex(t, hex);
		struct net *n = find(hex);
		if (!n && n_nets < 40) { n = nets + n_nets++; *n = (struct net){ .kind = 1, .level = -100 }; strcpy(n->hex, hex); }
		if (n) { n->saved = atoi(l) != fresh; n->id = atoi(l); }
	}
}

static void dhcp_end(void)
{
	struct ifreq r = { 0 };
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (dhcp > 0) { kill(dhcp, SIGTERM); waitpid(dhcp, NULL, 0); }
	dhcp = 0; addr[0] = 0;
	snprintf(r.ifr_name, IFNAMSIZ, "%s", iface);
	r.ifr_addr.sa_family = AF_INET;
	if (!getenv("ERIS_NET_ADDR"))
		ioctl(s, SIOCSIFADDR, &r);      /* 0.0.0.0: the address of the last network goes */
	close(s);
}

static void dhcp_start(void)
{
	char script[220];
	dhcp_end();
	dhcp_since = now();
	if (getenv("ERIS_NET_ADDR"))
		return;
	snprintf(script, sizeof(script), "%s/net.sh", dir);
	if (!(dhcp = fork())) {
		execl("/bin/busybox", "udhcpc", "-f", "-i", iface, "-s", script, "-x", "hostname:EriSonic", "-t", "4", "-T", "2", "-A", "4", (char *)NULL);
		_exit(1);
	}
}

static void address(void)
{
	struct ifreq r = { 0 };
	const char *fake = getenv("ERIS_NET_ADDR");
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	snprintf(r.ifr_name, IFNAMSIZ, "%s", iface);
	addr[0] = 0;
	if (fake)
		snprintf(addr, sizeof(addr), "%s", fake);
	else if (!ioctl(s, SIOCGIFADDR, &r) && ((struct sockaddr_in *)&r.ifr_addr)->sin_addr.s_addr)
		inet_ntop(AF_INET, &((struct sockaddr_in *)&r.ifr_addr)->sin_addr, addr, sizeof(addr));
	close(s);
	if (addr[0]) { note[0] = 0; msg("address after %ld s", now() - dhcp_since); }
	else if (now() - dhcp_since > 15) snprintf(note, sizeof(note), "The router gives no address");
}

static void scan(void)
{
	scanning = ok(wpa("SCAN"));
	next_scan = now() + 15;
}

static void join(const char *hex, const char *pw)
{
	struct net *n = find(hex);
	int id = n ? n->id : -1, len = strlen(pw);
	note[0] = 0;
	if (id < 0) {
		id = atoi(wpa("ADD_NETWORK"));
		if (!ok(wpa("SET_NETWORK %d ssid %s", id, hex))) { snprintf(note, sizeof(note), "That did not work"); return; }
		fresh = id;
	}
	if (len) {
		int raw = len == 64 && strspn(pw, "0123456789abcdefABCDEF") == 64;
		if (!ok(wpa(raw ? "SET_NETWORK %d psk %s" : "SET_NETWORK %d psk \"%s\"", id, pw))) {
			snprintf(note, sizeof(note), "A password has 8 to 63 letters");
			if (id == fresh) { wpa("REMOVE_NETWORK %d", id); fresh = -1; }
			look();
			return;
		}
	} else if (id == fresh)
		wpa("SET_NETWORK %d key_mgmt NONE", id);
	dhcp_end(); connected = 0;
	snprintf(joining, sizeof(joining), "%s", hex);
	join_until = now() + 25;
	wpa("SELECT_NETWORK %d", id);
	msg("joining network %d", id);
}

static void give_up(const char *why)
{
	snprintf(note, sizeof(note), "%s", why);
	msg("not joined: %s", why);
	joining[0] = 0;
	if (fresh >= 0) { wpa("REMOVE_NETWORK %d", fresh); fresh = -1; }
	wpa("ENABLE_NETWORK all");
	look();
}

static void event(char *e)
{
	if (*e == '<' && (e = strchr(e, '>')))
		e++;
	if (!e)
		return;
	if (strncmp(e, "CTRL-EVENT-BSS", 14) && strncmp(e, "CTRL-EVENT-SCAN", 15))
		msg("%.60s", strncmp(e, "CTRL-EVENT-", 11) ? "other event" : e + 11);
	if (!strncmp(e, "CTRL-EVENT-SCAN-RESULTS", 23)) { scanning = 0; look(); }
	else if (!strncmp(e, "CTRL-EVENT-SCAN-FAILED", 22)) { scanning = 0; next_scan = now() + 3; }
	else if (!strncmp(e, "CTRL-EVENT-CONNECTED", 20)) {
		char *s = strstr(wpa("STATUS"), "\nssid="), *x;
		if (s) { s += 6; if ((x = strchr(s, '\n'))) *x = 0; to_hex(s, ssid); }
		connected = 1; joining[0] = note[0] = 0; fresh = -1;
		wpa("ENABLE_NETWORK all"); wpa("SAVE_CONFIG");
		look(); dhcp_start();
	} else if (!strncmp(e, "CTRL-EVENT-DISCONNECTED", 23)) {
		if (connected) { connected = 0; dhcp_end(); if (!joining[0]) { strcpy(joining, ssid); join_until = now() + 25; } }
	} else if (!strncmp(e, "CTRL-EVENT-SSID-TEMP-DISABLED", 29) && strstr(e, "WRONG_KEY"))
		give_up("Wrong password");
}

/* one order; 0 = end */
static int order(char *l)
{
	char *hex = strchr(l, ' '), *pw = "";
	if (!strcmp(l, "quit"))
		return 0;
	if (ask < 0)
		return 1;
	if (!strcmp(l, "scan")) { clean = 1; scan(); return 1; }
	if (!hex)
		return 1;
	*hex++ = 0;
	if (!strcmp(l, "join") && (pw = strchr(hex, ' ')))
		*pw++ = 0;
	if (!hex[0] || strlen(hex) > 64 || strlen(hex) % 2 || strspn(hex, "0123456789abcdef") != strlen(hex))
		return 1;
	if (!strcmp(l, "join"))
		join(hex, pw ? pw : "");
	else if (!strcmp(l, "forget")) {
		struct net *n = find(hex);
		if (n && n->id >= 0) { wpa("REMOVE_NETWORK %d", n->id); wpa("SAVE_CONFIG"); }
		if (!strcmp(joining, hex)) joining[0] = 0;
		look();
	}
	return 1;
}

int main(int argc, char **argv)
{
	char path[220], line[400];
	size_t have = 0;

	if (argc < 7)
		return 2;
	dir = argv[1]; sock_name = argv[4]; iface = argv[5];
	signal(SIGPIPE, SIG_IGN); umask(022);
	mkdir(dir, 0755);
	snprintf(path, sizeof(path), "%s/ctl", dir); unlink(path); mkfifo(path, 0600);
	int in = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	started = now();
	if (!web_start(argv[2], argv[3], atoi(argv[6]))) { snprintf(note, sizeof(note), "The web page does not start"); msg("%s: %s", note, strerror(errno)); }
	for (;;) {
		if (ask < 0 && (ask = wpa_open("ask")) >= 0) {
			if ((events = wpa_open("events")) < 0 || send(events, "ATTACH", 6, 0) < 0) { close(ask); ask = -1; }
			else {
				look();
				for (int i = 0; i < n_nets; i++)
					if (nets[i].id >= 0) { strcpy(joining, nets[i].hex); join_until = now() + 25; }
				if (!strncmp(wpa("STATUS"), "bssid", 5)) {      /* was quicker than we */
					char e[] = "CTRL-EVENT-CONNECTED";
					if (strstr(wpa("STATUS"), "wpa_state=COMPLETED")) event(e);
				}
				if (!connected) scan();
			}
		}
		show();
		struct pollfd p[2] = { { in, POLLIN, 0 }, { events, POLLIN, 0 } };
		poll(p, 2, 500);
		if (p[0].revents & POLLIN) {
			int n = read(in, line + have, sizeof(line) - 1 - have);
			char *e;
			if (n > 0) { have += n; line[have] = 0; }
			while ((e = strchr(line, '\n'))) {
				*e = 0;
				if (!order(line)) {
					dhcp_end(); unlink(path);
					snprintf(path, sizeof(path), "%s/state", dir); unlink(path);
					return 0;
				}
				have -= e + 1 - line; memmove(line, e + 1, have + 1);
			}
			if (have == sizeof(line) - 1)
				have = 0;
		}
		if (events >= 0 && (p[1].revents & POLLIN)) {
			char b[4096];
			int n;
			while ((n = recv(events, b, sizeof(b) - 1, MSG_DONTWAIT)) > 0) { b[n] = 0; event(b); }
		}
		if (ask < 0)
			continue;
		if (connected && !addr[0])
			address();
		if (!connected && joining[0] && now() > join_until)
			give_up("No connection");
		if (!connected && !scanning && !joining[0] && now() > next_scan)
			scan();
	}
}
