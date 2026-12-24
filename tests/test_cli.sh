#!/bin/sh
#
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
#
# Command-line checks that need no root: -V, and bad options.
set -u
prog=${1:?usage: test_cli.sh PROGRAM}
fail=0
problem() { printf 'cli check failed: %s\n' "$*" >&2; fail=1; }

version=$(sed -n 's/^#define PFRATE_VERSION[[:space:]]*"\(.*\)"$/\1/p' version.h)
[ -n "$version" ] || problem "no PFRATE_VERSION in version.h"

# -V works without root: it must not need /dev/pf.
out=$("$prog" -V 2>&1); status=$?
[ "$status" = 0 ] || problem "-V exit status $status"
[ "$out" = "pfrate $version" ] || problem "-V printed \"$out\", want \"pfrate $version\""

for args in "-z" "-s 0" "-s 3601" "-n 0" "-n x" "-o 2m" "extra"; do
	# shellcheck disable=SC2086
	out=$("$prog" $args 2>&1 </dev/null); status=$?
	[ "$status" = 1 ] || problem "\"$args\" exit status $status, want 1"
	[ -n "$out" ] || problem "\"$args\" printed no message"
done
"$prog" -z 2>&1 | grep -q '^usage: pfrate \[-bpV\] \[-l pattern\]' ||
    problem "usage does not list -p, -V and -l"
"$prog" -z 2>&1 | grep -q '\[-w columns\]' || problem "usage does not list -w"

# Bad column lists are refused before /dev/pf is opened, so the message
# is about the columns even without root.
for list in "" "2m" "1m,1m" "1m," "24h,,1m"; do
	out=$("$prog" -w "$list" 2>&1 </dev/null); status=$?
	[ "$status" = 1 ] || problem "-w \"$list\" exit status $status, want 1"
	case $out in
	*"bad columns"*) ;;
	*) problem "-w \"$list\" printed \"$out\"" ;;
	esac
done

[ "$fail" = 0 ] || exit 1
echo "cli checks passed: -V is pfrate $version; bad options and columns exit 1"
