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
 * Reads the real rules many times through one open /dev/pf, as pfrate
 * does.  Needs root and OpenBSD: run with "doas make test-pf".
 *
 * Bug this guards against: each read opens kernel transactions that stay
 * open until DIOCXEND or close, and one open /dev/pf may hold only a few
 * hundred, so without DIOCXEND every read fails after a few minutes.
 */

#include <err.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "labels.h"
#include "pfread.h"

#define READS	2000

int
main(void)
{
	struct labels	 ls;
	char		 why[256];
	size_t		 first_n = 0;
	int		 dev, i, failed = 0;

	if ((dev = open("/dev/pf", O_RDONLY)) == -1)
		err(1, "/dev/pf");
	labels_init(&ls);
	for (i = 0; i < READS; i++) {
		labels_begin(&ls);
		if (pf_read_labels(dev, &ls, why, sizeof(why)) == -1) {
			fprintf(stderr, "read %d of %d failed: %s\n", i + 1,
			    READS, why);
			failed = 1;
			break;
		}
		labels_end(&ls, (double)i);
		if (i == 0)
			first_n = ls.n;
	}
	printf("%d reads through one /dev/pf, %zu labels%s\n", i, first_n,
	    failed ? ": FAILED" : "");
	labels_free(&ls);
	close(dev);
	return failed;
}
