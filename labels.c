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
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "labels.h"

void
labels_init(struct labels *ls)
{
	memset(ls, 0, sizeof(*ls));
	ls->first = -1.0;
}

void
labels_free(struct labels *ls)
{
	free(ls->v);
	labels_init(ls);
}

/* Starts a sample: clears the totals of every label. */
void
labels_begin(struct labels *ls)
{
	size_t	 i;

	for (i = 0; i < ls->n; i++) {
		ls->v[i].seen = 0;
		ls->v[i].packets = 0;
		ls->v[i].bytes = 0;
	}
}

/*
 * Adds the counters of one rule to its label.  Rules that share a label
 * are added together.  Returns -1 if out of memory.
 */
int
labels_add(struct labels *ls, const char *name, uint64_t packets,
    uint64_t bytes)
{
	struct label	*l = NULL;
	size_t		 i, cap, len;

	len = strnlen(name, LABEL_LEN - 1);
	for (i = 0; i < ls->n; i++) {
		if (strncmp(ls->v[i].name, name, len) == 0 &&
		    ls->v[i].name[len] == '\0') {
			l = &ls->v[i];
			break;
		}
	}
	if (l == NULL) {
		if (ls->n == ls->cap) {
			cap = ls->cap ? ls->cap * 2 : 32;
			if (cap > SIZE_MAX / sizeof(*l))
				return -1;
			if ((l = realloc(ls->v, cap * sizeof(*l))) == NULL)
				return -1;
			ls->v = l;
			ls->cap = cap;
		}
		l = &ls->v[ls->n++];
		memset(l, 0, sizeof(*l));
		memcpy(l->name, name, len);
		l->name[len] = '\0';
		rate_init(&l->pps);
		rate_init(&l->bps);
	}
	l->packets += packets;
	l->bytes += bytes;
	l->seen = 1;
	return 0;
}

/*
 * Ends a sample read at time now (seconds, monotonic) and updates the
 * averages.  A label missing from the sample has no rules any more.
 */
void
labels_end(struct labels *ls, double now)
{
	struct label	*l;
	size_t		 i;

	for (i = 0; i < ls->n; i++) {
		l = &ls->v[i];
		if (l->seen) {
			rate_update(&l->pps, l->packets, now);
			rate_update(&l->bps, l->bytes, now);
		} else {
			rate_idle(&l->pps, now);
			rate_idle(&l->bps, now);
		}
	}
	if (ls->first < 0.0)
		ls->first = now;
	ls->last = now;
}

/* Negative if label a goes before label b. */
static int
compare(const struct labels *ls, size_t a, size_t b, int order, int bits)
{
	const struct rate	*ra, *rb;
	double			 va = 0.0, vb = 0.0;
	int			 ha, hb, c;

	if (order == ORDER_NAME) {
		if ((c = strcmp(ls->v[a].name, ls->v[b].name)) != 0)
			return c;
	} else if (order >= ORDER_WINDOW && order < ORDER_COUNT) {
		ra = bits ? &ls->v[a].bps : &ls->v[a].pps;
		rb = bits ? &ls->v[b].bps : &ls->v[b].pps;
		ha = rate_get(ra, order - ORDER_WINDOW, &va);
		hb = rate_get(rb, order - ORDER_WINDOW, &vb);
		if (ha != hb)
			return ha ? -1 : 1;	/* no average yet: last */
		if (va != vb)
			return va > vb ? -1 : 1;
	}
	return a < b ? -1 : (a > b);
}

/*
 * Fills idx with the label indexes in the given order, using packets or
 * bits for a window order.  Equal labels keep the order first seen.
 */
void
labels_order(const struct labels *ls, int order, int bits, size_t *idx)
{
	size_t	 i, j, t;

	for (i = 0; i < ls->n; i++) {
		t = i;
		for (j = i; j > 0 && compare(ls, t, idx[j - 1], order,
		    bits) < 0; j--)
			idx[j] = idx[j - 1];
		idx[j] = t;
	}
}

const char *
order_name(int order)
{
	if (order == ORDER_RULES)
		return "rules";
	if (order == ORDER_NAME)
		return "name";
	if (order >= ORDER_WINDOW && order < ORDER_COUNT)
		return rate_window_names[order - ORDER_WINDOW];
	return "?";
}

/* Returns the order with this name, or -1. */
int
order_parse(const char *s)
{
	int	 o;

	for (o = 0; o < ORDER_COUNT; o++)
		if (strcmp(s, order_name(o)) == 0)
			return o;
	return -1;
}
