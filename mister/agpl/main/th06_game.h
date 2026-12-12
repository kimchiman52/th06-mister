// th06_game.h: what MiSTer_TH06 (th06_main.cpp) does for the game, apart from Main_MiSTer so a test can run it on the
// PC (mister/agpl/tests/main_test.cpp). Taken from the MBAACC port's MiSTer_MBAACC (port/mister/agpl/main/
// mbaacc_game.h) with th06's names:
//   cfg_set / cfg_get   one setting written into th06-mister.cfg's text (the rest kept byte for byte) / read from it
//   game_end            the game's processes (the program th06 beside this main program) ended at once, before
//                       another core is loaded: SIGUSR2, on which the game ends with 75 (src/main.cpp EndNow), the
//                       status Pinedra's launcher takes as "its core went away"; SIGKILL for one still there after
//                       wait_ms
//   btncheck_render     the button check page's lines
// Licence: GNU AGPL 3.0 (mister/agpl/LICENSE).
#ifndef TH06_GAME_H
#define TH06_GAME_H
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

// a line of the cfg that sets key: "key = v" (active) or "#key = v" (a commented line for it)
static inline int cfg_line_sets(const char *line, size_t n, const char *key, int *active)
{
	size_t i = 0, k = strlen(key);
	*active = 1;
	if (i < n && line[i] == '#')
	{
		*active = 0;
		i++;
	}
	while (i < n && (line[i] == ' ' || line[i] == '\t')) i++;
	if (n - i < k || strncmp(line + i, key, k)) return 0;
	i += k;
	while (i < n && (line[i] == ' ' || line[i] == '\t')) i++;
	return i < n && line[i] == '=';
}

// text with key set to val, into out (cap bytes): every active line for key replaced by "key = val"; with none, the
// first commented line for it ("#key = ...") made that line; with neither, the line added at the end. The other
// lines are kept byte for byte. Returns the length, or -1 when out is too small.
static inline int cfg_set(const char *text, const char *key, const char *val, char *out, size_t cap)
{
	char set[128];
	int sl = snprintf(set, sizeof set, "%s = %s", key, val);
	int any_active = 0, first_commented = -1, idx = 0;
	size_t o = 0;
	for (const char *p = text; *p; idx++)
	{
		size_t n = strcspn(p, "\n");
		int active;
		if (cfg_line_sets(p, n, key, &active))
		{
			if (active) any_active = 1;
			else if (first_commented < 0) first_commented = idx;
		}
		p += n + (p[n] == '\n');
	}
	idx = 0;
	for (const char *p = text; *p; idx++)
	{
		size_t n = strcspn(p, "\n");
		int active, nl = p[n] == '\n';
		size_t cr = n && p[n - 1] == '\r';
		if (cfg_line_sets(p, n, key, &active) && (active || (!any_active && idx == first_commented)))
		{
			if (o + sl + cr + nl >= cap) return -1;
			memcpy(out + o, set, sl);
			o += sl;
			if (cr) out[o++] = '\r';
		}
		else
		{
			if (o + n + nl >= cap) return -1;
			memcpy(out + o, p, n);
			o += n;
		}
		if (nl) out[o++] = '\n';
		p += n + nl;
	}
	if (!any_active && first_commented < 0)
	{
		int need_nl = o && out[o - 1] != '\n';
		if (o + need_nl + sl + 1 >= cap) return -1;
		if (need_nl) out[o++] = '\n';
		memcpy(out + o, set, sl);
		o += sl;
		out[o++] = '\n';
	}
	out[o] = 0;
	return (int)o;
}

// the value of key's last active line ("key = value", spaces around value dropped) into val (cap bytes); 0 if none
static inline int cfg_get(const char *text, const char *key, char *val, size_t cap)
{
	int found = 0;
	for (const char *p = text; *p;)
	{
		size_t n = strcspn(p, "\n");
		int active;
		if (cfg_line_sets(p, n, key, &active) && active)
		{
			const char *v = (const char *)memchr(p, '=', n) + 1;
			const char *e = p + n;
			while (v < e && (*v == ' ' || *v == '\t')) v++;
			while (e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) e--;
			size_t l = (size_t)(e - v) < cap - 1 ? (size_t)(e - v) : cap - 1;
			memcpy(val, v, l);
			val[l] = 0;
			found = 1;
		}
		p += n + (p[n] == '\n');
	}
	return found;
}

// the processes whose program is exe (a full path), up to max of them into pids; how many
static inline int game_find(const char *exe, pid_t *pids, int max)
{
	DIR *d = opendir("/proc");
	int n = 0;
	if (!d) return 0;
	while (struct dirent *e = readdir(d))
	{
		char link[64], path[4096];
		char *end;
		long pid = strtol(e->d_name, &end, 10);
		if (*end || pid <= 0 || pid == getpid()) continue;
		snprintf(link, sizeof link, "/proc/%ld/exe", pid);
		ssize_t k = readlink(link, path, sizeof path - 1);
		if (k <= 0) continue;
		path[k] = 0;
		if (!strcmp(path, exe) && n < max) pids[n++] = (pid_t)pid;
	}
	closedir(d);
	return n;
}

static inline int game_alive(pid_t pid)
{
	char stat[64], buf[256];
	snprintf(stat, sizeof stat, "/proc/%d/stat", (int)pid);
	FILE *f = fopen(stat, "r");
	if (!f) return 0;
	size_t n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = 0;
	const char *s = strrchr(buf, ')');
	return s && s[1] == ' ' && s[2] != 'Z' && s[2] != 'X';   // a zombie has ended (its parent has not looked yet)
}

// ends the game's processes (program exe); how many there were. *ms_taken: until the last was gone
static inline int game_end(const char *exe, int wait_ms, int *ms_taken)
{
	pid_t pids[16];
	int n = game_find(exe, pids, 16), waited = 0;
	for (int i = 0; i < n; i++) kill(pids[i], SIGUSR2);
	for (;;)
	{
		int left = 0;
		for (int i = 0; i < n; i++) left += game_alive(pids[i]);
		if (!left) break;
		if (waited >= wait_ms)
		{
			for (int i = 0; i < n; i++)
				if (game_alive(pids[i])) kill(pids[i], SIGKILL);
			break;
		}
		struct timespec t = { 0, 2000000 };
		nanosleep(&t, NULL);
		waited += 2;
	}
	if (ms_taken) *ms_taken = waited;
	return n;
}

// The button check page (OSD only; the game gets no input while it is open): the OSD's lines for the bits the first
// pad holds, as input.cpp's mask gives them (bits 0..3 right left down up, then the core's buttons from bit 4 in the
// Pinedra core's order, A B X Y L R Select Start L2 R2 L3 R3). names is the core's buttons named as for
// set_ovr_buttons ("Shot,Bomb,-,..."): a "-" button (one the game does not use) is left off the page; the others take
// the places on the right in their order, two to a line with an empty line between. The directions are a cross on the
// left. A held label is drawn inverted, between two 0x0c bytes (osd.cpp OsdWriteOffset turns inverted text on and off
// at a 0x0c and gives it no room), so nothing moves. Lines of up to 63 bytes; the OSD shows 29 characters. Returns the
// line count.
#define BTNCHECK_LINES 10
static inline int btncheck_render(uint32_t p1, const char *names, char (*line)[64])
{
	struct Cell { char name[16]; int col; uint32_t bit; };
	Cell cells[BTNCHECK_LINES][4] = {};
	int count[BTNCHECK_LINES] = {};
	auto put = [&](int r, const char *name, size_t len, int col, uint32_t bit) {
		Cell &c = cells[r][count[r]++];
		snprintf(c.name, sizeof c.name, "%.*s", (int)len, name);
		c.col = col;
		c.bit = bit;
	};
	put(1, "Up", 2, 3, 0x08);
	put(2, "Left", 4, 0, 0x02);
	put(2, "Right", 5, 5, 0x01);
	put(3, "Down", 4, 2, 0x04);
	int used = 0;
	const char *p = names;
	for (int b = 0; b < 12 && p && *p; b++)
	{
		size_t len = strcspn(p, ",");
		if (!(len == 1 && *p == '-') && len && used < 6)
		{
			put(1 + 2 * (used / 2), p, len, used % 2 ? 21 : 14, 0x10u << b);
			used++;
		}
		p += len + (p[len] == ',');
	}
	for (int r = 0; r < BTNCHECK_LINES; r++)
	{
		char *w = line[r];
		int col = 0;                                 // the screen column w is at (0x0c takes none)
		if (r == 9)
		{
			snprintf(w, 64, " Press Menu to close");
			continue;
		}
		*w++ = ' ';
		col++;
		for (int c = 0; c < count[r]; c++)
		{
			const Cell &k = cells[r][c];
			for (; col < 1 + k.col; col++) *w++ = ' ';
			const int lit = (p1 & k.bit) != 0;
			if (lit) *w++ = '\x0c';
			for (const char *s = k.name; *s; s++, col++) *w++ = *s;
			if (lit) *w++ = '\x0c';
		}
		*w = 0;
	}
	return BTNCHECK_LINES;
}

#endif
