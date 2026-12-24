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
 * Tests of the display text: every line, for the layouts the options and
 * the screen size give.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "display.h"
#include "labels.h"
#include "version.h"

#define MAXLINES	64

static int	 checks, failures;

struct capture {
	char	 lines[MAXLINES][LINE_SIZE];
	int	 n;
};

static void
capture_emit(void *arg, const char *line)
{
	struct capture	*c = arg;

	if (c->n < MAXLINES)
		snprintf(c->lines[c->n++], LINE_SIZE, "%s", line);
}

/*
 * Labels with steady rates for 100 seconds: web 100 packets and 1000
 * bytes a second, dns 300 and 250, idle nothing.
 */
static void
fixture(struct labels *ls)
{
	uint64_t	 t;

	labels_init(ls);
	for (t = 0; t <= 100; t++) {
		labels_begin(ls);
		labels_add(ls, "web", 100 * t, 1000 * t);
		labels_add(ls, "dns", 300 * t, 250 * t);
		labels_add(ls, "idle", 0, 0);
		labels_end(ls, (double)t);
	}
}

static void
run(const struct view *v, const struct labels *ls, int curses, int rows,
    int cols, const char *when, struct capture *c)
{
	struct page	 p;

	memset(c, 0, sizeof(*c));
	p.curses = curses;
	p.rows = rows;
	p.cols = cols;
	p.emit = capture_emit;
	p.arg = c;
	render(v, ls, &p, "", when, 1);
}

/* Compares the captured lines with want, a NULL-terminated list. */
static void
expect(const char *test, const struct capture *c, const char *const *want)
{
	int	 i, bad = 0;

	for (i = 0; want[i] != NULL || i < c->n; i++) {
		const char *got = i < c->n ? c->lines[i] : "(none)";
		const char *exp = want[i] != NULL ? want[i] : "(none)";

		if (strcmp(got, exp) != 0) {
			if (!bad)
				fprintf(stderr, "%s: output differs\n", test);
			fprintf(stderr, "  line %d\n    got:  \"%s\"\n"
			    "    want: \"%s\"\n", i + 1, got, exp);
			bad = 1;
		}
		if (want[i] == NULL)
			break;
	}
	checks++;
	failures += bad;
}

static char	 first_batch[LINE_SIZE], first_screen[LINE_SIZE];

static void
test_default(void)
{
	const char *const	 want[] = {
		first_batch,
		"Packets per second",
		" Label     1m     5m    15m     1h     3h     6h    12h    24h",
		" web      100    100    100    100    100    100    100    100",
		" dns      300    300    300    300    300    300    300    300",
		" idle     0.0    0.0    0.0    0.0    0.0    0.0    0.0    0.0",
		" Total    400    400    400    400    400    400    400    400",
		"",
		"Bits per second",
		" Label     1m     5m    15m     1h     3h     6h    12h    24h",
		" web     8.0k   8.0k   8.0k   8.0k   8.0k   8.0k   8.0k   8.0k",
		" dns     2.0k   2.0k   2.0k   2.0k   2.0k   2.0k   2.0k   2.0k",
		" idle     0.0    0.0    0.0    0.0    0.0    0.0    0.0    0.0",
		" Total    10k    10k    10k    10k    10k    10k    10k    10k",
		NULL
	};
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;

	fixture(&ls);
	view_init(&v);
	run(&v, &ls, 0, 0, 0, "2026-01-01 00:00:00", &c);
	expect("default", &c, want);
	labels_free(&ls);
}

/* -w: only these columns, in this order. */
static void
test_columns(void)
{
	const char *const	 want[] = {
		first_batch,
		"Packets per second",
		" Label    24h     1m",
		" web      100    100",
		" dns      300    300",
		" idle     0.0    0.0",
		" Total    400    400",
		"",
		"Bits per second",
		" Label    24h     1m",
		" web     8.0k   8.0k",
		" dns     2.0k   2.0k",
		" idle     0.0    0.0",
		" Total    10k    10k",
		NULL
	};
	static const char *const bad[] = {
		"", "2m", "1m,", ",1m", "1m,1m", "1m,1h,1m", "1M", "1m 1h"
	};
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;
	size_t			 i;

	fixture(&ls);
	view_init(&v);
	checks++;
	if (view_set_windows(&v, "24h,1m") != 0) {
		failures++;
		fprintf(stderr, "columns: 24h,1m refused\n");
	}
	run(&v, &ls, 0, 0, 0, "2026-01-01 00:00:00", &c);
	expect("columns", &c, want);

	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		checks++;
		if (view_set_windows(&v, bad[i]) != -1) {
			failures++;
			fprintf(stderr, "columns: \"%s\" accepted\n", bad[i]);
		}
	}
	/* A refused list leaves the columns as they were. */
	checks++;
	if (v.nwindows != 2 || v.windows[0] != 7 || v.windows[1] != 0) {
		failures++;
		fprintf(stderr, "columns: a refused list changed them\n");
	}
	labels_free(&ls);
}

/* -p: each label's share of the total; the total stays a rate. */
static void
test_shares(void)
{
	const char *const	 want[] = {
		first_batch,
		"Packets per second, share of the total",
		" Label     1m    24h",
		" web      25%    25%",
		" dns      75%    75%",
		" idle    0.0%   0.0%",
		" Total    400    400",
		"",
		"Bits per second, share of the total",
		" Label     1m    24h",
		" web      80%    80%",
		" dns      20%    20%",
		" idle    0.0%   0.0%",
		" Total    10k    10k",
		NULL
	};
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;

	fixture(&ls);
	view_init(&v);
	view_set_windows(&v, "1m,24h");
	v.shares = 1;
	run(&v, &ls, 0, 0, 0, "2026-01-01 00:00:00", &c);
	expect("shares", &c, want);
	labels_free(&ls);
}

/* -l: a plain word matches anywhere, ignoring case; * ? [ as in the shell. */
static void
test_filter(void)
{
	static char *const	 pats[] = { "DN", "w*" };
	static char *const	 none[] = { "zzz" };
	static char *const	 whole[] = { "dn*" , "*e" };
	char			 first[LINE_SIZE];
	const char *const	 want[] = {
		first,
		"Packets per second",
		" Label     1m",
		" web      100",
		" dns      300",
		" Total    400",
		"",
		"Bits per second",
		" Label     1m",
		" web     8.0k",
		" dns     2.0k",
		" Total    10k",
		NULL
	};
	char			 first_none[LINE_SIZE];
	const char *const	 want_none[] = {
		first_none, "No label matches.", NULL
	};
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;

	fixture(&ls);
	view_init(&v);
	view_set_windows(&v, "1m");
	v.patterns = pats;
	v.npatterns = 2;
	snprintf(first, sizeof(first), "pfrate %s  2026-01-01 00:00:00  "
	    "every 1s, sampled for 1m40s, in rule order, only DN or w*",
	    PFRATE_VERSION);
	run(&v, &ls, 0, 0, 0, "2026-01-01 00:00:00", &c);
	expect("filter", &c, want);

	v.patterns = none;
	v.npatterns = 1;
	snprintf(first_none, sizeof(first_none), "pfrate %s  2026-01-01 "
	    "00:00:00  every 1s, sampled for 1m40s, in rule order, only zzz",
	    PFRATE_VERSION);
	run(&v, &ls, 0, 0, 0, "2026-01-01 00:00:00", &c);
	expect("filter, no match", &c, want_none);

	/* With a wildcard the whole label must match: "dn*" is not "idle". */
	v.patterns = whole;
	v.npatterns = 2;
	checks += 4;
	failures += !view_matches(&v, "dns") + !view_matches(&v, "IDLE") +
	    view_matches(&v, "web") + view_matches(&v, "xdns");
	labels_free(&ls);
}

/* Busiest first: the total row stays last. */
static void
test_order(void)
{
	char			 first[LINE_SIZE];
	const char *const	 want[] = {
		first,
		"Packets per second",
		" Label     1m",
		" dns      300",
		" web      100",
		" idle     0.0",
		" Total    400",
		"",
		"Bits per second",
		" Label     1m",
		" web     8.0k",
		" dns     2.0k",
		" idle     0.0",
		" Total    10k",
		NULL
	};
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;

	fixture(&ls);
	view_init(&v);
	view_set_windows(&v, "1m");
	v.order = ORDER_WINDOW;		/* 1m */
	snprintf(first, sizeof(first), "pfrate %s  2026-01-01 00:00:00  "
	    "every 1s, sampled for 1m40s, busiest 1m first", PFRATE_VERSION);
	run(&v, &ls, 0, 0, 0, "2026-01-01 00:00:00", &c);
	expect("order", &c, want);
	labels_free(&ls);
}

/* Full screen: a status row, and a "more" row when the labels do not fit. */
static void
test_screen_rows(void)
{
	const char *const	 want[] = {
		first_screen,
		"",
		"Packets per second",
		" Label     1m",
		" web      100",
		" (2 more)",
		" Total    400",
		"",
		"Bits per second",
		" Label     1m",
		" web     8.0k",
		" (2 more)",
		" Total    10k",
		NULL
	};
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;

	fixture(&ls);
	view_init(&v);
	view_set_windows(&v, "1m");
	run(&v, &ls, 1, 14, 80, "", &c);
	expect("screen rows", &c, want);
	checks++;
	if (c.n > 14) {
		failures++;
		fprintf(stderr, "screen rows: %d lines on 14 rows\n", c.n);
	}
	labels_free(&ls);
}

/*
 * Bug: on a narrow screen with a long label the last columns were cut
 * off.  With fewer columns (-w) the whole label fits; with all of them
 * the label is shortened and marked.
 */
static void
test_narrow(void)
{
	static const char	 long_name[] =
	    "a-very-long-label-for-testing-1234";	/* 34 characters */
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;
	uint64_t		 t;
	int			 i, found = 0;

	labels_init(&ls);
	for (t = 0; t <= 10; t++) {
		labels_begin(&ls);
		labels_add(&ls, long_name, t, t);
		labels_add(&ls, "bad\tname", t, t);
		labels_end(&ls, (double)t);
	}
	view_init(&v);
	view_set_windows(&v, "1m,1h,24h");
	run(&v, &ls, 1, 30, 60, "", &c);
	for (i = 2; i < c.n; i++) {		/* the table lines */
		checks++;
		if (strlen(c.lines[i]) > 60) {
			failures++;
			fprintf(stderr, "narrow: line %d is %zu wide: \"%s\"\n",
			    i + 1, strlen(c.lines[i]), c.lines[i]);
		}
		if (strncmp(c.lines[i] + 1, long_name, strlen(long_name)) == 0)
			found = 1;
	}
	checks++;
	if (!found) {
		failures++;
		fprintf(stderr, "narrow: the long label is not shown whole\n");
	}

	view_init(&v);			/* all eight columns */
	run(&v, &ls, 1, 30, 60, "", &c);
	checks += 2;
	if (strcmp(c.lines[4], " a-very-~    1.0    1.0    1.0    1.0    "
	    "1.0    1.0    1.0    1.0") != 0) {
		failures++;
		fprintf(stderr, "narrow: shortened label row is \"%s\"\n",
		    c.lines[4]);
	}
	if (strncmp(c.lines[5], " bad?name ", 10) != 0) {
		failures++;
		fprintf(stderr, "narrow: control character row is \"%s\"\n",
		    c.lines[5]);
	}
	labels_free(&ls);
}

/* Before the second sample there are no averages: dashes, total too. */
static void
test_no_averages(void)
{
	const char *const	 want[] = {
		first_screen,
		"",
		"Packets per second, share of the total",
		" Label     1m",
		" web        -",
		" Total      -",
		"",
		"Bits per second, share of the total",
		" Label     1m",
		" web        -",
		" Total      -",
		NULL
	};
	struct labels		 ls;
	struct view		 v;
	struct capture		 c;

	labels_init(&ls);
	labels_begin(&ls);
	labels_add(&ls, "web", 5, 5);
	labels_end(&ls, 0.0);
	ls.last = 100.0;	/* as if sampled for 1m40s */
	ls.first = 0.0;
	view_init(&v);
	view_set_windows(&v, "1m");
	v.shares = 1;
	run(&v, &ls, 1, 30, 80, "", &c);
	expect("no averages", &c, want);
	labels_free(&ls);
}

int
main(void)
{
	snprintf(first_batch, sizeof(first_batch), "pfrate %s  2026-01-01 "
	    "00:00:00  every 1s, sampled for 1m40s, in rule order",
	    PFRATE_VERSION);
	snprintf(first_screen, sizeof(first_screen), "pfrate %s  every 1s, "
	    "sampled for 1m40s, in rule order", PFRATE_VERSION);

	test_default();
	test_columns();
	test_shares();
	test_filter();
	test_order();
	test_screen_rows();
	test_narrow();
	test_no_averages();

	printf("%d display checks, %d failed\n", checks, failures);
	return failures != 0;
}
