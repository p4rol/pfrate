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
 * Reads the label counters of every rule straight from pf(4), in the
 * main ruleset and in every anchor, as pfctl -sr does.
 */

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

#include <net/if.h>
#include <netinet/in.h>
#include <net/pfvar.h>

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pfread.h"

struct reader {
	int			 dev;
	struct labels		*ls;
	struct pfioc_rule	*pr;		/* large: allocated once */
	char			*why;
	size_t			 whylen;
};

/*
 * Sets the reason for a failed ioctl.  changed and changed2 are the
 * errno values with which this ioctl says the rules were reloaded or an
 * anchor removed while being read; the caller then simply tries again
 * next time.
 */
static int
fail(struct reader *r, const char *what, const char *path, int changed,
    int changed2)
{
	if (errno == changed || errno == changed2)
		snprintf(r->why, r->whylen, "the rules changed while being "
		    "read");
	else
		snprintf(r->why, r->whylen, "%s%s%s%s: %s", what,
		    path[0] ? " (anchor " : "", path,
		    path[0] ? ")" : "", strerror(errno));
	return -1;
}

/*
 * Adds the labelled rules of one ruleset.  Every DIOCGETRULES opens a
 * transaction in the kernel that only DIOCXEND or closing /dev/pf ends,
 * and each open /dev/pf may hold only a few hundred, so it is always
 * ended here.
 */
static int
read_ruleset(struct reader *r, const char *path)
{
	struct pfioc_rule	*pr = r->pr;
	u_int32_t		 ticket;
	int			 ret = 0, saved;

	memset(pr, 0, sizeof(*pr));
	strlcpy(pr->anchor, path, sizeof(pr->anchor));
	pr->rule.action = PF_PASS;
	/* EINVAL: the anchor is gone.  EBUSY here: too many transactions. */
	if (ioctl(r->dev, DIOCGETRULES, pr) == -1)
		return fail(r, "DIOCGETRULES", path, EINVAL, 0);
	ticket = pr->ticket;
	for (;;) {
		if (ioctl(r->dev, DIOCGETRULE, pr) == -1) {
			/* EBUSY: the ruleset was replaced. */
			if (errno != ENOENT)
				ret = fail(r, "DIOCGETRULE", path, EBUSY, 0);
			break;
		}
		if (pr->rule.label[0] == '\0')
			continue;
		pr->rule.label[sizeof(pr->rule.label) - 1] = '\0';
		if (labels_add(r->ls, pr->rule.label,
		    pr->rule.packets[0] + pr->rule.packets[1],
		    pr->rule.bytes[0] + pr->rule.bytes[1]) == -1) {
			errno = ENOMEM;
			ret = fail(r, "reading rules", path, 0, 0);
			break;
		}
	}
	saved = errno;
	(void)ioctl(r->dev, DIOCXEND, &ticket);
	errno = saved;
	return ret;
}

/* Reads one ruleset, then the anchors inside it. */
static int
walk(struct reader *r, const char *path, int depth)
{
	struct pfioc_ruleset	 prs;
	char			 sub[PATH_MAX];
	u_int32_t		 n, i;
	int			 len;

	if (read_ruleset(r, path) == -1)
		return -1;
	if (depth >= PF_ANCHOR_STACK_MAX)
		return 0;

	memset(&prs, 0, sizeof(prs));
	strlcpy(prs.path, path, sizeof(prs.path));
	if (ioctl(r->dev, DIOCGETRULESETS, &prs) == -1)
		return fail(r, "DIOCGETRULESETS", path, EINVAL, 0);
	n = prs.nr;
	for (i = 0; i < n; i++) {
		memset(&prs, 0, sizeof(prs));
		strlcpy(prs.path, path, sizeof(prs.path));
		prs.nr = i;
		/* EBUSY: fewer anchors than counted.  EINVAL: parent gone. */
		if (ioctl(r->dev, DIOCGETRULESET, &prs) == -1)
			return fail(r, "DIOCGETRULESET", path, EBUSY,
			    EINVAL);
		if (strcmp(prs.name, PF_RESERVED_ANCHOR) == 0)
			continue;
		len = snprintf(sub, sizeof(sub), "%s%s%s", path,
		    path[0] ? "/" : "", prs.name);
		if (len < 0 || (size_t)len >= sizeof(sub))
			continue;
		if (walk(r, sub, depth + 1) == -1)
			return -1;
	}
	return 0;
}

/*
 * Adds the counters of every labelled rule to ls, between labels_begin()
 * and labels_end().  dev is /dev/pf, open for reading.  Returns -1 with
 * the reason in why if the rules could not be read; the sample should
 * then be dropped.
 */
int
pf_read_labels(int dev, struct labels *ls, char *why, size_t whylen)
{
	static struct pfioc_rule	*pr;
	struct reader			 r;

	if (pr == NULL && (pr = malloc(sizeof(*pr))) == NULL) {
		snprintf(why, whylen, "out of memory");
		return -1;
	}
	r.dev = dev;
	r.ls = ls;
	r.pr = pr;
	r.why = why;
	r.whylen = whylen;
	return walk(&r, "", 0);
}
