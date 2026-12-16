// main_test.cpp: what MiSTer_TH06 does for the game (mister/agpl/main/th06_game.h), on the PC. mister/agpl/tests/run.sh
// builds and runs it.
//   cfg    each value the program writes (vsync on/off, lines 480i/240p, analog 15k60/15k50/31k, screen
//          right/left/normal, hitbox on/off) set with cfg_set
//          into a file, one after another, then read back by the start script's own reader (mister/th06-mister.sh's
//          cfg(), run by sh: not this program's code): it must read each value set. Every other line kept byte for
//          byte, a commented "#key = ..." line made the key's line, CR LF kept, a missing key added at the end.
//          Oracle: the values chosen here and the start script's reader.
//   end    game_end on the real game (TH06 = the host build of th06, started offscreen, the DATs and the font from TH06_DATA): it ends with status 75 (its
//          SIGUSR2 handler, src/main.cpp EndNow) within 300 ms; a copy of the game at another path is left running.
//   btn    btncheck_render's lines for stated bits and the shipped button names against lines written out here by
//          hand: only the game's buttons (a '-' name left off), no line for X, Y or Select.
// Licence: GNU AGPL 3.0 (mister/agpl/LICENSE).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "th06_game.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL  " __VA_ARGS__); printf("\n"); } } while (0)

// the start script's reader on text: the value it gives key
static void script_reads(const char *text, const char *key, char *val, size_t cap)
{
	char cmd[1024];
	FILE *f = fopen(WORK "/th06-mister.cfg", "w");
	fputs(text, f);
	fclose(f);
	snprintf(cmd, sizeof cmd,
		"cd " WORK " && eval \"$(grep '^cfg()' " SCRIPT ")\" && cfg %s", key);
	FILE *p = popen(cmd, "r");
	size_t n = p ? fread(val, 1, cap - 1, p) : 0;
	if (p) pclose(p);
	val[n] = 0;
	while (n && (val[n - 1] == '\n')) val[--n] = 0;
}

static void test_cfg()
{
	const char *start = "# th06-mister.cfg\r\n#vsync = on\r\nlines = 480i\r\nother = 1\r\n";
	const char *sets[][2] = { { "vsync", "on" }, { "lines", "240p" }, { "analog", "15k60" }, { "vsync", "off" },
	                          { "analog", "15k50" }, { "lines", "480i" }, { "analog", "31k" }, { "screen", "right" },
	                          { "screen", "left" }, { "screen", "normal" }, { "hitbox", "on" }, { "hitbox", "off" } };
	char text[4096], out[4096], got[64];
	strcpy(text, start);
	for (auto &s : sets)
	{
		int n = cfg_set(text, s[0], s[1], out, sizeof out);
		CHECK(n > 0, "cfg_set %s %s failed", s[0], s[1]);
		strcpy(text, out);
		script_reads(text, s[0], got, sizeof got);
		CHECK(!strcmp(got, s[1]), "%s = %s set, the start script reads [%s]", s[0], s[1], got);
		CHECK(cfg_get(text, s[0], got, sizeof got) && !strcmp(got, s[1]), "%s: cfg_get [%s]", s[0], got);
	}
	const char *want = "# th06-mister.cfg\r\nvsync = off\r\nlines = 480i\r\nother = 1\r\nanalog = 31k\nscreen = normal\nhitbox = off\n";
	CHECK(!strcmp(text, want), "the file after the sets:\n[%s]\nwant\n[%s]", text, want);
}

static pid_t spawn(const char *dir, const char *exe)
{
	fflush(stdout);
	pid_t pid = fork();
	if (!pid)
	{
		if (chdir(dir)) _exit(126);
		setenv("SDL_VIDEODRIVER", "offscreen", 1);
		setenv("SDL_AUDIODRIVER", "dummy", 1);
		freopen("/dev/null", "w", stdout);
		freopen("/dev/null", "w", stderr);
		execl(exe, exe, (char *)nullptr);
		_exit(127);
	}
	return pid;
}

static void test_end()
{
	char x[512], y[512], cmd[1600];
	snprintf(x, sizeof x, WORK "/x/th06");
	snprintf(y, sizeof y, WORK "/y/th06");
	const char *data = getenv("TH06_DATA");
	if (!data) { bad++; printf("FAIL  TH06_DATA (a folder with the game's .DAT files) not given\n"); return; }
	snprintf(cmd, sizeof cmd, "rm -rf " WORK "/x " WORK "/y && mkdir -p " WORK "/x " WORK "/y && cp '%s' %s && cp '%s' %s"
		" && for d in x y; do ln -s '%s'/*.DAT '%s'/*.tt? " WORK "/$d/; done", TH06, x, TH06, y, data, data);
	if (system(cmd)) { bad++; printf("FAIL  %s\n", cmd); return; }
	pid_t gx = spawn(WORK "/x", x), gy = spawn(WORK "/y", y);
	struct timespec t = { 1, 0 };
	nanosleep(&t, nullptr);                 // both have set their handler (the first thing main does)
	int ms = -1, n = game_end(x, 1000, &ms);
	int st = 0;
	pid_t w = 0;
	// the leader shows as ended (game_alive) while its other threads still close; the wait status comes once they have
	for (int i = 0; i < 150 && !w; i++, ms += 2)
	{
		w = waitpid(gx, &st, WNOHANG);
		if (!w) { struct timespec s = { 0, 2000000 }; nanosleep(&s, nullptr); }
	}
	CHECK(n == 1 && w == gx && WIFEXITED(st) && WEXITSTATUS(st) == 75 && ms < 300,
		"the game: %d found, ended %s with %d after %d ms", n, w == gx ? "yes" : "no",
		WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st), ms);
	CHECK(waitpid(gy, &st, WNOHANG) == 0, "a game at another path was ended");
	kill(gy, SIGKILL);
	waitpid(gy, &st, 0);
	if (w != gx) { kill(gx, SIGKILL); waitpid(gx, &st, 0); }
}

#define I "\x0c"
// the shipped names (th06_main.cpp kButtons, copied here): A shot, B bomb, L focus, R skip, Start pause, the rest "-"
static void test_btn()
{
	char line[BTNCHECK_LINES][64] = {};
	// up, shot (A, bit 0x10) and pause (Start, bit 0x800) held; X (0x40) and Select (0x400) held too: not on the page
	int n = btncheck_render(0x08 | 0x10 | 0x800 | 0x40 | 0x400, "Shot,Bomb,-,-,Focus,Skip,-,Pause,-,-,-,-", line);
	const char *want[BTNCHECK_LINES] = {
		" ",
		"    " I "Up" I "         " I "Shot" I "   Bomb",
		" Left Right",
		"   Down        Focus  Skip",
		" ",
		"               " I "Pause" I,
		" ",
		" ",
		" ",
		" Press Menu to close",
	};
	CHECK(n == BTNCHECK_LINES, "btncheck: %d lines", n);
	for (int i = 0; i < BTNCHECK_LINES; i++)
		CHECK(!strcmp(line[i], want[i]), "btncheck line %d: [%s] want [%s]", i, line[i], want[i]);
}

int main()
{
	test_cfg();
	test_btn();
	test_end();
	if (bad) printf("FAIL  %d checks\n", bad);
	else printf("PASS: settings written are read back by the start script; the button page; the game ended at another core\n");
	return bad != 0;
}
