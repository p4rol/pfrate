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
#ifndef PFRATE_DISPLAY_H
#define PFRATE_DISPLAY_H

#include "labels.h"

#define COL_WIDTH	6
#define LINE_SIZE	512

/* What to show: chosen by the options and keys. */
struct view {
	int		 order;			/* labels_order() order */
	int		 shares;		/* percentages, not rates */
	int		 windows[NWINDOWS];	/* columns shown, in order */
	int		 nwindows;
	char *const	*patterns;		/* -l patterns, or none */
	int		 npatterns;
};

/* Where to show it. */
struct page {
	int	 curses;	/* full screen: always a status row */
	int	 rows;		/* height, or 0 for no limit */
	int	 cols;		/* width, or 0 for no limit */
	void	(*emit)(void *, const char *);
	void	*arg;
};

void	view_init(struct view *);
int	view_set_windows(struct view *, const char *);
int	view_matches(const struct view *, const char *);
void	render(const struct view *, const struct labels *,
	    const struct page *, const char *, const char *, unsigned int);

#endif
