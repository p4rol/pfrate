# Copyright (c) 2025-2026 p4rol
#
# Permission to use, copy, modify, and distribute this software for any
# purpose with or without fee is hereby granted, provided that the above
# copyright notice and this permission notice appear in all copies.
#
# THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
# WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
# MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
# ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
# WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
# ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
# OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

PROG=	pfrate
SRCS=	pfrate.c display.c labels.c pfread.c rate.c
MAN=	pfrate.8

CFLAGS+=	-Wall -Wextra -Wshadow -Wpointer-arith -Wformat=2 \
		-Wmissing-prototypes -Wstrict-prototypes
LDADD+=		-lcurses -lm
DPADD+=		${LIBCURSES} ${LIBM}

BINDIR?=	/usr/local/sbin
MANDIR?=	/usr/local/man/man
# Where fish finds the completions of the programs it does not come with.
FISHDIR?=	/usr/local/share/fish/vendor_completions.d

# Package signing (README, "Build and install"): a signify(1) secret
# key of your own and its public half.  Empty means an unsigned package.
PKG_KEY?=
PKG_PUB?=

TESTPROG=	test_pfrate
RENDERPROG=	test_render
PFTESTPROG=	test_pf
CLEANFILES+=	${TESTPROG} ${TESTPROG}.d ${RENDERPROG} ${RENDERPROG}.d \
		${PFTESTPROG} ${PFTESTPROG}.d pfrate-*.tgz

# Tests of the labels, the averages, the display and the command line;
# no root needed.
test: ${TESTPROG} ${RENDERPROG} ${PROG}
	./${TESTPROG}
	./${RENDERPROG}
	sh tests/test_cli.sh ./${PROG}
	sh tests/test_fish.sh ./${PROG}
	sh tests/test_licence.sh ${.CURDIR}

# Reads the real rules through /dev/pf; needs root.
test-pf: ${PFTESTPROG} ${PROG}
	./${PFTESTPROG}
	sh tests/test_display.sh ./${PROG}

${TESTPROG}: tests/test_pfrate.c labels.c rate.c labels.h rate.h
	${CC} ${CFLAGS} -I${.CURDIR} -o ${.TARGET} ${.ALLSRC:M*.c} -lm

${RENDERPROG}: tests/test_render.c display.c labels.c rate.c display.h \
    labels.h rate.h version.h
	${CC} ${CFLAGS} -I${.CURDIR} -o ${.TARGET} ${.ALLSRC:M*.c} -lm

${PFTESTPROG}: tests/test_pf.c labels.c pfread.c rate.c labels.h pfread.h \
    rate.h
	${CC} ${CFLAGS} -I${.CURDIR} -o ${.TARGET} ${.ALLSRC:M*.c} -lm

# pfrate-VERSION.tgz, signed when PKG_KEY names a key that exists.
package: ${PROG}
	@sh pkg/build.sh ./${PROG} "${PKG_KEY}"

package-check: package
	@pub=; [ -n "${PKG_PUB}" ] && [ -f "${PKG_PUB}" ] && \
	    [ -n "${PKG_KEY}" ] && [ -f "${PKG_KEY}" ] && pub="${PKG_PUB}"; \
	    sh tests/test_package.sh pfrate-$$(./${PROG} -V | \
	    awk '{print $$2}').tgz ./${PROG} $$pub

# make install also puts in the fish completions, as the package does.
afterinstall:
	${INSTALL} -d ${DESTDIR}${FISHDIR}
	${INSTALL} ${INSTALL_COPY} -m 444 ${.CURDIR}/pfrate.fish \
	    ${DESTDIR}${FISHDIR}/pfrate.fish

.PHONY: test test-pf package package-check afterinstall

.include <bsd.prog.mk>
