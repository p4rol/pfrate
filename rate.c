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
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rate.h"

const unsigned int rate_windows[NWINDOWS] = {
	60, 5 * 60, 15 * 60, 3600, 3 * 3600, 6 * 3600, 12 * 3600, 24 * 3600
};

const char *const rate_window_names[NWINDOWS] = {
	"1m", "5m", "15m", "1h", "3h", "6h", "12h", "24h"
};

void
rate_init(struct rate *r)
{
	memset(r, 0, sizeof(*r));
}

/* Adds an interval of dt seconds during which the counter grew at rate. */
static void
add_interval(struct rate *r, double rate, double dt)
{
	double	 keep;
	int	 w;

	for (w = 0; w < NWINDOWS; w++) {
		keep = exp(-dt / (double)rate_windows[w]);
		r->avg[w] = r->avg[w] * keep + rate * (1.0 - keep);
		r->cover[w] = r->cover[w] * keep + (1.0 - keep);
	}
}

/*
 * Takes a new reading of the counter at time now (seconds, monotonic).
 * The first reading only sets the starting point.  A counter that went
 * down was reset, as pfctl -f does to every rule: the reading becomes the
 * new starting point and the interval is left out rather than counted as
 * no traffic.
 */
void
rate_update(struct rate *r, uint64_t counter, double now)
{
	double	 dt;

	if (r->have_last) {
		dt = now - r->last_time;
		if (dt <= 0.0)
			return;
		if (counter >= r->last)
			add_interval(r, (double)(counter - r->last) / dt, dt);
	}
	r->last = counter;
	r->last_time = now;
	r->have_last = 1;
	r->started = 1;
}

/*
 * The counter was missing from a good sample: its rules are gone, so no
 * traffic matched them.  The averages fall towards zero, and the next
 * reading starts afresh.
 */
void
rate_idle(struct rate *r, double now)
{
	double	 dt;

	if (r->started) {
		dt = now - r->last_time;
		if (dt > 0.0) {
			add_interval(r, 0.0, dt);
			r->last_time = now;
		}
	}
	r->have_last = 0;
}

/* Sets *value to the average for window w; returns 0 if there is no data. */
int
rate_get(const struct rate *r, int w, double *value)
{
	if (w < 0 || w >= NWINDOWS || r->cover[w] < 1e-12)
		return 0;
	*value = r->avg[w] / r->cover[w];
	return 1;
}

/* Writes value in at most 4 characters and a unit: 0.5, 42, 1.6k, 12M. */
void
rate_format(double value, char *buf, size_t size)
{
	static const char	 units[] = "kMGTPE";
	int			 u = -1;

	if (!(value >= 0.0))
		value = 0.0;
	while (value >= 999.5 && u < (int)sizeof(units) - 2) {
		value /= 1000.0;
		u++;
	}
	if (u < 0) {
		if (value < 9.95)
			snprintf(buf, size, "%.1f", value);
		else
			snprintf(buf, size, "%.0f", value);
	} else {
		if (value < 9.95)
			snprintf(buf, size, "%.1f%c", value, units[u]);
		else
			snprintf(buf, size, "%.0f%c", value, units[u]);
	}
}
