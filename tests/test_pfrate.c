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
 * Tests for the labels and the averages.  Each test that covers a bug in
 * the old pf_top.c names the bug.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "labels.h"
#include "rate.h"

enum { W1M, W5M, W15M, W1H, W3H, W6H, W12H, W24H };

static int	 checks, failures;

#define CHECK(cond) do {						\
	checks++;							\
	if (!(cond)) {							\
		failures++;						\
		fprintf(stderr, "%s:%d: failed: %s\n", __FILE__,	\
		    __LINE__, #cond);					\
	}								\
} while (0)

#define CHECK_NEAR(got, want, tol) do {					\
	double g_ = (got), w_ = (want);					\
	checks++;							\
	if (!(fabs(g_ - w_) <= (tol))) {				\
		failures++;						\
		fprintf(stderr, "%s:%d: failed: %s is %.4f, want "	\
		    "%.4f +/- %.4f\n", __FILE__, __LINE__, #got, g_,	\
		    w_, (double)(tol));					\
	}								\
} while (0)

#define CHECK_STR(got, want) do {					\
	checks++;							\
	if (strcmp((got), (want)) != 0) {				\
		failures++;						\
		fprintf(stderr, "%s:%d: failed: %s is \"%s\", want "	\
		    "\"%s\"\n", __FILE__, __LINE__, #got, (got),	\
		    (want));						\
	}								\
} while (0)

/* Takes one sample in which label "web" has the given packet total. */
static void
feed(struct labels *ls, uint64_t packets, double t)
{
	labels_begin(ls);
	CHECK(labels_add(ls, "web", packets, packets * 100) == 0);
	labels_end(ls, t);
}

/* The packets per second for window w, or -1 if there is none. */
static double
pps(const struct labels *ls, int w)
{
	double	 v;

	if (ls->n == 0 || !rate_get(&ls->v[0].pps, w, &v))
		return -1.0;
	return v;
}

/* Rules that share a label are added together. */
static void
test_shared_labels(void)
{
	struct labels	 ls;
	int		 t;

	labels_init(&ls);
	for (t = 0; t <= 10; t++) {
		labels_begin(&ls);
		CHECK(labels_add(&ls, "web", 100 * (uint64_t)t, 0) == 0);
		CHECK(labels_add(&ls, "dns", 7 * (uint64_t)t, 0) == 0);
		CHECK(labels_add(&ls, "web", 50 * (uint64_t)t, 0) == 0);
		labels_end(&ls, (double)t);
	}
	CHECK(ls.n == 2);
	CHECK_STR(ls.v[0].name, "web");
	CHECK(ls.v[0].packets == 1500);
	CHECK_NEAR(pps(&ls, W1M), 150.0, 1e-6);
	CHECK_STR(ls.v[1].name, "dns");
	labels_free(&ls);
}

/* A name of the largest size pf allows, and a longer one, are kept apart. */
static void
test_long_names(void)
{
	struct labels	 ls;
	char		 a[100], b[100];

	memset(a, 'a', sizeof(a));
	a[LABEL_LEN - 1] = '\0';		/* 63 characters */
	memcpy(b, a, sizeof(b));
	b[LABEL_LEN - 2] = '\0';		/* 62 characters */
	labels_init(&ls);
	labels_begin(&ls);
	CHECK(labels_add(&ls, a, 1, 1) == 0);
	CHECK(labels_add(&ls, b, 1, 1) == 0);
	CHECK(ls.n == 2);
	CHECK(strlen(ls.v[0].name) == LABEL_LEN - 1);
	/* Anything longer is cut to the size pf allows. */
	memset(a, 'a', sizeof(a) - 1);
	a[sizeof(a) - 1] = '\0';
	CHECK(labels_add(&ls, a, 1, 1) == 0);
	CHECK(ls.n == 2);
	CHECK(ls.v[0].packets == 2);
	labels_free(&ls);
}

/* Many labels: the array grows. */
static void
test_many_labels(void)
{
	struct labels	 ls;
	char		 name[16];
	int		 i;

	labels_init(&ls);
	labels_begin(&ls);
	for (i = 0; i < 1000; i++) {
		snprintf(name, sizeof(name), "l%d", i);
		CHECK(labels_add(&ls, name, (uint64_t)i, 0) == 0);
	}
	CHECK(ls.n == 1000);
	CHECK_STR(ls.v[999].name, "l999");
	CHECK(ls.v[999].packets == 999);
	labels_free(&ls);
}

/* The first sample only sets the starting point: no averages yet. */
static void
test_first_sample(void)
{
	struct labels	 ls;

	labels_init(&ls);
	feed(&ls, 5000, 10.0);
	CHECK(pps(&ls, W1M) < 0.0);
	feed(&ls, 5100, 11.0);
	CHECK_NEAR(pps(&ls, W1M), 100.0, 1e-9);
	labels_free(&ls);
}

/*
 * Bug: the columns were labelled 1m to 24h but averaged over about 10 s
 * to 5 h.  Each window must have its own length as its time constant:
 * after a step from 0 to 100 per second, a window of T seconds reaches
 * 100 * (1 - e^-1) = 63.2 after T seconds.
 */
static void
test_window_lengths(void)
{
	/* What the column headings promise, independent of rate.c. */
	static const unsigned int	 seconds[NWINDOWS] = {
		60, 300, 900, 3600, 10800, 21600, 43200, 86400
	};
	static const char *const	 names[NWINDOWS] = {
		"1m", "5m", "15m", "1h", "3h", "6h", "12h", "24h"
	};
	struct labels			 ls;
	uint64_t			 c = 0;
	double				 t = 0.0;
	int				 i, w;

	for (w = 0; w < NWINDOWS; w++) {
		CHECK_STR(rate_window_names[w], names[w]);
		labels_init(&ls);
		/* Long enough at 0 that every window is full. */
		for (t = 0.0; t <= 10.0 * seconds[w]; t += 10.0)
			feed(&ls, 0, t);
		t -= 10.0;
		c = 0;
		for (i = 0; i < (int)seconds[w]; i++) {
			t += 1.0;
			c += 100;
			feed(&ls, c, t);
		}
		CHECK_NEAR(pps(&ls, w), 100.0 * (1.0 - exp(-1.0)), 0.1);
		labels_free(&ls);
	}
}

/* Bug: every sample was counted as exactly one second. */
static void
test_uneven_interval(void)
{
	struct labels	 ls;
	uint64_t	 c = 0;
	double		 t = 0.0;
	int		 i;

	labels_init(&ls);
	for (i = 0; i < 200; i++) {
		feed(&ls, c, t);
		t += (i % 2) ? 1.5 : 2.5;	/* 100 per second throughout */
		c += (i % 2) ? 150 : 250;
	}
	CHECK_NEAR(pps(&ls, W1M), 100.0, 1e-6);
	CHECK_NEAR(pps(&ls, W24H), 100.0, 1e-6);
	labels_free(&ls);
}

/* Bug: a missed sample made the next one a spike. */
static void
test_missed_sample(void)
{
	struct labels	 ls;
	int		 t;

	labels_init(&ls);
	for (t = 0; t < 600; t++) {
		if (t == 300) {
			/* Reading failed: labels_end is not called. */
			labels_begin(&ls);
			CHECK(labels_add(&ls, "web", 1, 1) == 0);
			continue;
		}
		feed(&ls, 100 * (uint64_t)t, (double)t);
	}
	CHECK_NEAR(pps(&ls, W1M), 100.0, 1e-6);
	labels_free(&ls);
}

/*
 * Bug: the long windows started at zero and took about a day to climb,
 * so the 24h column showed 18% of the true rate after an hour.
 */
static void
test_start_up(void)
{
	struct labels	 ls;
	int		 t, w;

	labels_init(&ls);
	for (t = 0; t <= 3600; t++)
		feed(&ls, 100 * (uint64_t)t, (double)t);
	for (w = 0; w < NWINDOWS; w++)
		CHECK_NEAR(pps(&ls, w), 100.0, 1e-6);
	labels_free(&ls);
}

/* Bug: a ruleset reload (counters back to zero) was counted as no traffic. */
static void
test_counter_reset(void)
{
	struct labels	 ls;
	double		 lowest = 1e9, v;
	int		 t;

	labels_init(&ls);
	for (t = 0; t <= 600; t++)
		feed(&ls, 1000000 + 100 * (uint64_t)t, (double)t);
	for (t = 601; t <= 700; t++) {
		feed(&ls, 100 * (uint64_t)(t - 601) + 30, (double)t);
		if ((v = pps(&ls, W1M)) < lowest)
			lowest = v;
	}
	CHECK_NEAR(lowest, 100.0, 1e-6);
	labels_free(&ls);
}

/* A label whose rules are removed falls to zero, and comes back cleanly. */
static void
test_label_removed(void)
{
	struct labels	 ls;
	double		 highest = 0.0, v;
	int		 t;

	labels_init(&ls);
	for (t = 0; t <= 600; t++)
		feed(&ls, 100 * (uint64_t)t, (double)t);
	for (t = 601; t <= 1200; t++) {
		labels_begin(&ls);
		CHECK(labels_add(&ls, "dns", 1, 1) == 0);
		labels_end(&ls, (double)t);
	}
	CHECK(pps(&ls, W1M) < 0.01);
	CHECK(pps(&ls, W15M) > 30.0 && pps(&ls, W15M) < 70.0);
	/* Back, with new rules whose counters start from zero. */
	for (t = 1201; t <= 1300; t++) {
		feed(&ls, 100 * (uint64_t)(t - 1201), (double)t);
		if ((v = pps(&ls, W1M)) > highest)
			highest = v;
	}
	CHECK(highest <= 100.0 + 1e-6);
	labels_free(&ls);
}

/* Bits are bytes times 8; bytes are averaged the same way as packets. */
static void
test_bytes(void)
{
	struct labels	 ls;
	double		 v = 0.0;
	int		 t;

	labels_init(&ls);
	for (t = 0; t <= 100; t++)
		feed(&ls, 10 * (uint64_t)t, (double)t);
	CHECK(rate_get(&ls.v[0].bps, W1M, &v));
	CHECK_NEAR(v, 1000.0, 1e-6);
	labels_free(&ls);
}

/* Builds labels b, c, a, d with steady rates and one with no average. */
static void
order_fixture(struct labels *ls)
{
	int	 t;

	labels_init(ls);
	for (t = 0; t <= 100; t++) {
		labels_begin(ls);
		labels_add(ls, "b", 10 * (uint64_t)t, 900 * (uint64_t)t);
		labels_add(ls, "c", 30 * (uint64_t)t, 100 * (uint64_t)t);
		labels_add(ls, "a", 20 * (uint64_t)t, 500 * (uint64_t)t);
		labels_add(ls, "e", 20 * (uint64_t)t, 500 * (uint64_t)t);
		if (t == 100)			/* new: no average yet */
			labels_add(ls, "d", 0, 0);
		labels_end(ls, (double)t);
	}
}

static void
check_order(const struct labels *ls, int order, int bits, const char *want)
{
	char	 got[16];
	size_t	 idx[16], i;

	labels_order(ls, order, bits, idx);
	for (i = 0; i < ls->n; i++)
		got[i] = ls->v[idx[i]].name[0];
	got[i] = '\0';
	CHECK_STR(got, want);
}

static void
test_order(void)
{
	struct labels	 ls;
	int		 o;

	order_fixture(&ls);
	check_order(&ls, ORDER_RULES, 0, "bcaed");
	check_order(&ls, ORDER_NAME, 0, "abcde");
	/* Busiest first; ties keep rule order; no average yet goes last. */
	check_order(&ls, ORDER_WINDOW + W1M, 0, "caebd");
	check_order(&ls, ORDER_WINDOW + W24H, 1, "baecd");

	CHECK(order_parse("rules") == ORDER_RULES);
	CHECK(order_parse("name") == ORDER_NAME);
	CHECK(order_parse("1m") == ORDER_WINDOW + W1M);
	CHECK(order_parse("24h") == ORDER_WINDOW + W24H);
	CHECK(order_parse("2m") == -1);
	CHECK(order_parse("") == -1);
	for (o = 0; o < ORDER_COUNT; o++)
		CHECK(order_parse(order_name(o)) == o);
	labels_free(&ls);
}

/* Bug: values of a million or more did not fit their column. */
static void
test_format(void)
{
	static const struct {
		double		 value;
		const char	*want;
	} cases[] = {
		{ 0.0, "0.0" }, { 0.04, "0.0" }, { 9.94, "9.9" },
		{ 9.96, "10" }, { 42.0, "42" }, { 999.4, "999" },
		{ 999.6, "1.0k" }, { 1634.0, "1.6k" }, { 12345.0, "12k" },
		{ 999400.0, "999k" }, { 1.5e9, "1.5G" }, { 2e20, "200E" },
		{ -1.0, "0.0" },
	};
	char	 buf[16];
	double	 v;
	size_t	 i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		rate_format(cases[i].value, buf, sizeof(buf));
		CHECK_STR(buf, cases[i].want);
	}
	for (v = 0.001; v < 1e21; v *= 1.37) {
		rate_format(v, buf, sizeof(buf));
		CHECK(strlen(buf) <= 6);
	}
	rate_format(NAN, buf, sizeof(buf));
	CHECK_STR(buf, "0.0");
}

int
main(void)
{
	test_shared_labels();
	test_long_names();
	test_many_labels();
	test_first_sample();
	test_window_lengths();
	test_uneven_interval();
	test_missed_sample();
	test_start_up();
	test_counter_reset();
	test_label_removed();
	test_bytes();
	test_order();
	test_format();

	printf("%d checks, %d failed\n", checks, failures);
	return failures != 0;
}
