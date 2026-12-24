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
 * The text of the display, for the full screen and for batch mode alike:
 * a first line, a status line, then a table of packets and one of bits.
 */

#include <fnmatch.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "display.h"
#include "version.h"

/* Rows that are not label rows: first line, status, a blank, and per
 * table its title, column header and total. */
#define FIXED_ROWS	9

void
view_init(struct view *v)
{
	int	 w;

	memset(v, 0, sizeof(*v));
	v->order = ORDER_RULES;
	for (w = 0; w < NWINDOWS; w++)
		v->windows[w] = w;
	v->nwindows = NWINDOWS;
}

/*
 * Sets the columns from a list such as "1m,1h,24h", shown in that order.
 * Returns -1, changing nothing, for an unknown or repeated column.
 */
int
view_set_windows(struct view *v, const char *list)
{
	int		 windows[NWINDOWS], n = 0, w, i;
	const char	*p = list, *end;
	size_t		 len;

	for (;;) {
		end = strchr(p, ',');
		len = end != NULL ? (size_t)(end - p) : strlen(p);
		for (w = 0; w < NWINDOWS; w++)
			if (strlen(rate_window_names[w]) == len &&
			    strncmp(rate_window_names[w], p, len) == 0)
				break;
		if (w == NWINDOWS)
			return -1;
		for (i = 0; i < n; i++)
			if (windows[i] == w)
				return -1;
		windows[n++] = w;
		if (end == NULL)
			break;
		p = end + 1;
	}
	memcpy(v->windows, windows, sizeof(windows));
	v->nwindows = n;
	return 0;
}

/*
 * Whether a label is shown.  A pattern with * ? or [ matches the whole
 * label, as in the shell; any other pattern matches anywhere in it.
 * Case does not matter.
 */
int
view_matches(const struct view *v, const char *name)
{
	char	 glob[LABEL_LEN + 3];
	int	 i, n;

	if (v->npatterns == 0)
		return 1;
	for (i = 0; i < v->npatterns; i++) {
		if (strpbrk(v->patterns[i], "*?[") != NULL) {
			if (fnmatch(v->patterns[i], name, FNM_CASEFOLD) == 0)
				return 1;
			continue;
		}
		n = snprintf(glob, sizeof(glob), "*%s*", v->patterns[i]);
		if (n < 0 || (size_t)n >= sizeof(glob))
			continue;	/* longer than any label */
		if (fnmatch(glob, name, FNM_CASEFOLD | FNM_NOESCAPE) == 0)
			return 1;
	}
	return 0;
}

static void	appendf(char *, size_t, size_t *, const char *, ...)
		    __attribute__((__format__(__printf__, 4, 5)));

/* Appends to buf, which holds *len characters, without overflowing it. */
static void
appendf(char *buf, size_t size, size_t *len, const char *fmt, ...)
{
	va_list	 ap;
	int	 n;

	if (*len >= size)
		return;
	va_start(ap, fmt);
	n = vsnprintf(buf + *len, size - *len, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	*len += (size_t)n;
	if (*len >= size)
		*len = size - 1;
}

static void
emit(const struct page *p, const char *line)
{
	p->emit(p->arg, line);
}

static void
format_duration(double seconds, char *buf, size_t size)
{
	long	 t = seconds > 0.0 ? (long)seconds : 0;

	if (t < 3600)
		snprintf(buf, size, "%ldm%02lds", t / 60, t % 60);
	else if (t < 86400)
		snprintf(buf, size, "%ldh%02ldm", t / 3600, t / 60 % 60);
	else
		snprintf(buf, size, "%ldd%02ldh", t / 86400, t / 3600 % 24);
}

/* A percentage in at most 5 characters: 0.4%, 42%, 100%. */
static void
format_share(double pct, char *buf, size_t size)
{
	if (pct < 9.95)
		snprintf(buf, size, "%.1f%%", pct);
	else
		snprintf(buf, size, "%.0f%%", pct);
}

/* The label, with control characters shown as '?'. */
static void
clean_name(const char *in, char *out)
{
	size_t	 j;

	for (j = 0; in[j] != '\0' && j < LABEL_LEN - 1; j++) {
		unsigned char c = (unsigned char)in[j];
		out[j] = (c < 0x20 || c == 0x7f) ? '?' : (char)c;
	}
	out[j] = '\0';
}

/*
 * One table: a title, a column header, a row for each shown label and a
 * total row.  idx holds the m matching labels, already in order.
 */
static void
table(const struct view *v, const struct labels *ls, const struct page *p,
    const char *title, int bits, int lw, size_t maxrows, const size_t *idx,
    size_t m)
{
	const struct rate	*r;
	char			 line[LINE_SIZE], name[LABEL_LEN], cell[16];
	double			 total[NWINDOWS], val, mult = bits ? 8.0 : 1.0;
	int			 has[NWINDOWS], k;
	size_t			 len, shown, i;

	for (k = 0; k < v->nwindows; k++) {
		total[k] = 0.0;
		has[k] = 0;
		for (i = 0; i < m; i++) {
			r = bits ? &ls->v[idx[i]].bps : &ls->v[idx[i]].pps;
			if (rate_get(r, v->windows[k], &val)) {
				total[k] += val;
				has[k] = 1;
			}
		}
	}

	if (v->shares)
		snprintf(line, sizeof(line), "%s, share of the total", title);
	else
		snprintf(line, sizeof(line), "%s", title);
	emit(p, line);
	len = 0;
	appendf(line, sizeof(line), &len, " %-*s", lw, "Label");
	for (k = 0; k < v->nwindows; k++)
		appendf(line, sizeof(line), &len, " %*s", COL_WIDTH,
		    rate_window_names[v->windows[k]]);
	emit(p, line);

	shown = m;
	if (maxrows > 0 && shown > maxrows)
		shown = maxrows - 1;	/* keep a row to say how many more */
	for (i = 0; i < shown; i++) {
		r = bits ? &ls->v[idx[i]].bps : &ls->v[idx[i]].pps;
		clean_name(ls->v[idx[i]].name, name);
		len = 0;
		if ((int)strlen(name) > lw)	/* shortened: mark it */
			appendf(line, sizeof(line), &len, " %.*s~", lw - 1,
			    name);
		else
			appendf(line, sizeof(line), &len, " %-*s", lw, name);
		for (k = 0; k < v->nwindows; k++) {
			if (!rate_get(r, v->windows[k], &val))
				snprintf(cell, sizeof(cell), "-");
			else if (!v->shares)
				rate_format(val * mult, cell, sizeof(cell));
			else if (total[k] > 0.0)
				format_share(100.0 * val / total[k], cell,
				    sizeof(cell));
			else
				snprintf(cell, sizeof(cell), "-");
			appendf(line, sizeof(line), &len, " %*s", COL_WIDTH,
			    cell);
		}
		emit(p, line);
	}
	if (shown < m) {
		snprintf(line, sizeof(line), " (%zu more)", m - shown);
		emit(p, line);
	}

	/* The total is always a rate, so the shares have a scale. */
	len = 0;
	appendf(line, sizeof(line), &len, " %-*s", lw, "Total");
	for (k = 0; k < v->nwindows; k++) {
		if (has[k])
			rate_format(total[k] * mult, cell, sizeof(cell));
		else
			snprintf(cell, sizeof(cell), "-");
		appendf(line, sizeof(line), &len, " %*s", COL_WIDTH, cell);
	}
	emit(p, line);
}

/* Fills idx with the matching labels in the view's order; returns how many. */
static size_t
matching(const struct view *v, const struct labels *ls, int bits,
    size_t *idx)
{
	size_t	 i, m = 0;

	labels_order(ls, v->order, bits, idx);
	for (i = 0; i < ls->n; i++)
		if (view_matches(v, ls->v[idx[i]].name))
			idx[m++] = idx[i];
	return m;
}

/*
 * The whole display.  status is empty or says why the rules could not be
 * read; when is empty or the date and time, for batch mode.
 */
void
render(const struct view *v, const struct labels *ls, const struct page *p,
    const char *status, const char *when, unsigned int interval)
{
	char		 line[LINE_SIZE], took[32], name[LABEL_LEN];
	size_t		 i, maxrows = 0, m, len, *idx;
	int		 lw, avail, k;

	format_duration(ls->first < 0.0 ? 0.0 : ls->last - ls->first, took,
	    sizeof(took));
	len = 0;
	appendf(line, sizeof(line), &len, "pfrate %s%s%s  every %us, "
	    "sampled for %s, ", PFRATE_VERSION, when[0] != '\0' ? "  " : "",
	    when, interval, took);
	if (v->order == ORDER_RULES)
		appendf(line, sizeof(line), &len, "in rule order");
	else if (v->order == ORDER_NAME)
		appendf(line, sizeof(line), &len, "by name");
	else
		appendf(line, sizeof(line), &len, "busiest %s first",
		    order_name(v->order));
	for (k = 0; k < v->npatterns; k++)
		appendf(line, sizeof(line), &len, "%s%s",
		    k == 0 ? ", only " : " or ", v->patterns[k]);
	emit(p, line);
	if (p->curses || status[0] != '\0')
		emit(p, status);

	if (ls->n == 0) {
		emit(p, "No pf rule has a label.  Add label \"name\" to rules "
		    "in pf.conf to see them here.");
		return;
	}
	/* Without memory to sort and filter, say so rather than guess. */
	if ((idx = calloc(ls->n, sizeof(*idx))) == NULL) {
		emit(p, "Out of memory.");
		return;
	}
	if ((m = matching(v, ls, 0, idx)) == 0) {
		emit(p, "No label matches.");
		free(idx);
		return;
	}

	lw = (int)strlen("Label");
	for (i = 0; i < m; i++) {
		clean_name(ls->v[idx[i]].name, name);
		if ((int)strlen(name) > lw)
			lw = (int)strlen(name);
	}
	if (p->cols > 0) {
		avail = p->cols - 1 - v->nwindows * (COL_WIDTH + 1);
		if (avail < 8)
			avail = 8;
		if (lw > avail)
			lw = avail;
	}
	if (p->rows > 0)
		maxrows = p->rows > FIXED_ROWS + 1 ?
		    (size_t)(p->rows - FIXED_ROWS) / 2 : 1;

	table(v, ls, p, "Packets per second", 0, lw, maxrows, idx, m);
	emit(p, "");
	m = matching(v, ls, 1, idx);
	table(v, ls, p, "Bits per second", 1, lw, maxrows, idx, m);
	free(idx);
}
