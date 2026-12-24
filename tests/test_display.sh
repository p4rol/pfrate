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
# The first line in batch mode: version, then the date and time of the
# update.  Needs root, as pfrate reads /dev/pf.
set -u
prog=${1:?usage: test_display.sh PROGRAM}
fail=0
problem() { printf 'display check failed: %s\n' "$*" >&2; fail=1; }

version=$(sed -n 's/^#define PFRATE_VERSION[[:space:]]*"\(.*\)"$/\1/p' version.h)
first=$("$prog" -b -n 1 | head -1)
pattern="^pfrate $version  [0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}  every 1s, sampled for 0m00s, in rule order\$"
echo "$first" | grep -Eq "$pattern" || problem "first line is \"$first\""
first=$("$prog" -b -n 1 -o 24h | head -1)
echo "$first" | grep -q ', busiest 24h first$' || problem "with -o 24h: \"$first\""
header=$("$prog" -b -n 1 -w 24h,1m | sed -n 3p)
echo "$header" | grep -Eq '^ Label +24h +1m$' || problem "with -w 24h,1m: \"$header\""
none=$("$prog" -b -n 1 -l no-such-label-here | sed -n 2p)
[ "$none" = "No label matches." ] || problem "with -l no-such-label-here: \"$none\""

[ "$fail" = 0 ] || exit 1
echo "display checks passed: $first"
