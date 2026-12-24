/*
 * Copyright (c) 2025-2026 p4rol
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
/*
 * pfrate: average packet and bit rates for each pf rule label, over
 * windows from 1 minute to 24 hours.
 */

#include <sys/types.h>

#include <curses.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "display.h"
#include "labels.h"
#include "pfread.h"
#include "rate.h"
#include "version.h"

#define PF_DEVICE	"/dev/pf"
#define PFRATE_USER	"nobody"

struct screen {
	int	 curses;
	int	 row;		/* next row to write in full screen */
	int	 rows;
	int	 cols;
};

static volatile sig_atomic_t	 quit;

static void	usage(void) __attribute__((__noreturn__));

static void
usage(void)
{
	fprintf(stderr, "usage: pfrate [-bpV] [-l pattern] [-n count] "
	    "[-o order] [-s seconds]\n"
	    "              [-w columns]\n");
	exit(1);
}

static void
on_signal(int sig)
{
	(void)sig;
	quit = 1;
}

static double
now_mono(void)
{
	struct timespec	 ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void
screen_emit(void *arg, const char *line)
{
	struct screen	*s = arg;

	if (s->curses) {
		if (s->row < s->rows)
			mvaddnstr(s->row, 0, line, s->cols);
		s->row++;
	} else
		puts(line);
}

static void
draw(struct screen *s, const struct view *v, const struct labels *ls,
    const char *status, unsigned int interval)
{
	struct page	 p;
	struct tm	*tm;
	time_t		 now;
	char		 when[32] = "";

	p.curses = s->curses;
	p.rows = s->rows;
	p.cols = s->cols;
	p.emit = screen_emit;
	p.arg = s;
	if (s->curses) {
		erase();
		s->row = 0;
		render(v, ls, &p, status, "", interval);
		refresh();
	} else {
		/* A log needs the time of each update. */
		now = time(NULL);
		if ((tm = localtime(&now)) != NULL)
			strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", tm);
		render(v, ls, &p, status, when, interval);
		putchar('\n');
		fflush(stdout);
	}
}

/*
 * Waits until the monotonic clock reaches deadline.  Returns -1 if the
 * user asked to quit.
 */
static int
wait_until(struct screen *s, struct view *v, double deadline,
    const struct labels *ls, const char *status, unsigned int interval)
{
	struct timespec	 ts;
	double		 left;
	int		 ch;

	for (;;) {
		if (quit)
			return -1;
		left = deadline - now_mono();
		if (left <= 0.0)
			return 0;
		if (s->curses) {
			timeout((int)(left * 1000.0) + 1);
			ch = getch();
			switch (ch) {
			case 'q':
			case 'Q':
				return -1;
			case 'o':
				v->order = (v->order + 1) % ORDER_COUNT;
				break;
			case 'p':
				v->shares = !v->shares;
				break;
			case '\f':
				clearok(curscr, TRUE);
				break;
			case KEY_RESIZE:
				break;
			default:
				continue;
			}
			s->rows = LINES;
			s->cols = COLS;
			draw(s, v, ls, status, interval);
		} else {
			ts.tv_sec = (time_t)left;
			ts.tv_nsec = (long)((left - (double)ts.tv_sec) * 1e9);
			nanosleep(&ts, NULL);
		}
	}
}

static void
leave(struct screen *s)
{
	if (s->curses) {
		endwin();
		s->curses = 0;
	}
}

/*
 * pledge(2) does not allow the ioctls that read rules, so instead hide
 * the whole filesystem and stop being root.  Reading still works: pf
 * checks only that /dev/pf was opened for reading.
 */
static void
drop_privileges(struct screen *s, const struct passwd *pw)
{
#ifdef __OpenBSD__
	if (unveil("/", "") == -1 || unveil(NULL, NULL) == -1) {
		leave(s);
		err(1, "unveil");
	}
#endif
	if (setgroups(1, &pw->pw_gid) == -1 ||
	    setresgid(pw->pw_gid, pw->pw_gid, pw->pw_gid) == -1 ||
	    setresuid(pw->pw_uid, pw->pw_uid, pw->pw_uid) == -1) {
		leave(s);
		err(1, "cannot change to user %s", PFRATE_USER);
	}
}

int
main(int argc, char *argv[])
{
	struct labels		 ls;
	struct view		 v;
	struct screen		 s = { 0, 0, 0, 0 };
	struct sigaction	 sa;
	struct passwd		*pw;
	const char		*errstr;
	char			**patterns;
	char			 status[LINE_SIZE] = "", why[LINE_SIZE];
	double			 next, t;
	long long		 count = 0, limit = 0;
	unsigned int		 interval = 1;
	int			 ch, bflag = 0, dev;

	view_init(&v);
	if ((patterns = calloc((size_t)argc, sizeof(*patterns))) == NULL)
		err(1, NULL);
	v.patterns = patterns;
	while ((ch = getopt(argc, argv, "bl:n:o:ps:Vw:")) != -1) {
		switch (ch) {
		case 'b':
			bflag = 1;
			break;
		case 'l':
			patterns[v.npatterns++] = optarg;
			break;
		case 'n':
			limit = strtonum(optarg, 1, LLONG_MAX, &errstr);
			if (errstr != NULL)
				errx(1, "count is %s: %s", errstr, optarg);
			break;
		case 'o':
			if ((v.order = order_parse(optarg)) == -1)
				errx(1, "unknown order: %s (use rules, name, "
				    "or a column such as 1m)", optarg);
			break;
		case 'p':
			v.shares = 1;
			break;
		case 's':
			interval = (unsigned int)strtonum(optarg, 1, 3600,
			    &errstr);
			if (errstr != NULL)
				errx(1, "seconds is %s: %s", errstr, optarg);
			break;
		case 'V':
			printf("pfrate %s\n", PFRATE_VERSION);
			return 0;
		case 'w':
			if (view_set_windows(&v, optarg) == -1)
				errx(1, "bad columns: %s (use a list such as "
				    "1m,1h,24h, each once)", optarg);
			break;
		default:
			usage();
		}
	}
	if (argc != optind)
		usage();

	if ((dev = open(PF_DEVICE, O_RDONLY)) == -1)
		err(1, "%s", PF_DEVICE);
	if ((pw = getpwnam(PFRATE_USER)) == NULL)
		errx(1, "no user %s", PFRATE_USER);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_signal;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);

	tzset();	/* read the time zone before unveil hides it */
	s.curses = !bflag && isatty(STDOUT_FILENO);
	if (s.curses) {
		if (initscr() == NULL)
			errx(1, "cannot start the terminal display");
		cbreak();
		noecho();
		keypad(stdscr, TRUE);
		curs_set(0);
		s.rows = LINES;
		s.cols = COLS;
	}
	drop_privileges(&s, pw);

	labels_init(&ls);
	next = now_mono();
	while (!quit) {
		labels_begin(&ls);
		if (pf_read_labels(dev, &ls, why, sizeof(why)) == 0) {
			labels_end(&ls, now_mono());
			status[0] = '\0';
		} else
			snprintf(status, sizeof(status), "Could not read the "
			    "rules: %s; showing the last good sample", why);
		draw(&s, &v, &ls, status, interval);
		if (limit > 0 && ++count >= limit)
			break;
		next += interval;
		if (wait_until(&s, &v, next, &ls, status, interval) == -1)
			break;
		/* After a long stall, such as a suspend, start counting again. */
		t = now_mono();
		if (t > next + interval)
			next = t;
	}
	leave(&s);
	labels_free(&ls);
	free(patterns);
	close(dev);
	return 0;
}
