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
#ifndef PFRATE_RATE_H
#define PFRATE_RATE_H

#include <stddef.h>
#include <stdint.h>

#define NWINDOWS	8

/* Length of each averaging window in seconds, and its column heading. */
extern const unsigned int	 rate_windows[NWINDOWS];
extern const char *const	 rate_window_names[NWINDOWS];

/*
 * Averages of how fast one counter grows.  Each window is an exponential
 * moving average, like the load average, with the window length as its
 * time constant.  "cover" is the same average taken over a constant 1, so
 * it says how much of the window has data; dividing by it gives a true
 * average while the window is still filling up.
 */
struct rate {
	double		avg[NWINDOWS];
	double		cover[NWINDOWS];
	uint64_t	last;		/* counter at the last sample */
	double		last_time;	/* time of the last sample, seconds */
	int		have_last;	/* last is a valid starting point */
	int		started;	/* last_time is valid */
};

void	rate_init(struct rate *);
void	rate_update(struct rate *, uint64_t, double);
void	rate_idle(struct rate *, double);
int	rate_get(const struct rate *, int, double *);
void	rate_format(double, char *, size_t);

#endif
