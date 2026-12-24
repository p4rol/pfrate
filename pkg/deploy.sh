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
# Replaces the installed pfrate package with PACKAGE: pkg_delete, then
# pkg_add, then checks the result.  Run as root.  A pfrate that is running
# keeps the old program until it is restarted.
set -eu
package=${1:?usage: doas sh pkg/deploy.sh pfrate-VERSION.tgz}
[ "$(id -u)" = 0 ] || { echo "deploy.sh: run as root (doas)" >&2; exit 1; }
[ -f "$package" ] || { echo "deploy.sh: $package not found" >&2; exit 1; }
version=$(basename "$package" .tgz)
version=${version#pfrate-}

# A package signed with a key in /etc/signify installs as is; an unsigned
# one only when asked for.
flags=
if ! pkg_info -f "$package" >/dev/null 2>&1; then
	[ "${PFRATE_UNSIGNED-}" = 1 ] || {
		echo "deploy.sh: $package is unsigned or its key is not in" \
		    "/etc/signify; set PFRATE_UNSIGNED=1 to install anyway" >&2
		exit 1
	}
	flags="-D unsigned"
fi

# Files installed by hand (make install) belong to no package; pkg_add
# would stop on them.  Say so rather than delete them.
fish=/usr/local/share/fish/vendor_completions.d/pfrate.fish
for file in /usr/local/sbin/pfrate /usr/local/man/man8/pfrate.8 "$fish"; do
	if [ -e "$file" ] && [ -z "$(pkg_info -E "$file" 2>/dev/null)" ]; then
		echo "deploy.sh: $file is not from a package (make install?);" \
		    "remove it first" >&2
		exit 1
	fi
done

if installed=$(pkg_info -e 'pfrate-*' | sed -n 's/^inst://p') &&
    [ -n "$installed" ]; then
	echo "deploy.sh: removing $installed"
	pkg_delete pfrate
fi
echo "deploy.sh: adding pfrate-$version"
pkg_add $flags "$package"

fail=0
check() {
	if [ "$2" = "$3" ]; then
		echo "  ok   $1: $2"
	else
		echo "  FAIL $1: $2 (expected $3)"
		fail=1
	fi
}
check "package" "$(pkg_info -e "pfrate-$version" | sed -n 's/^inst://p')" \
    "pfrate-$version"
check "program" "$(/usr/local/sbin/pfrate -V)" "pfrate $version"
check "fish completions" "$(pkg_info -E "$fish" 2>/dev/null |
    sed -n '1s/^.*: //p')" "pfrate-$version"
check "manual" "$(man -w pfrate)" /usr/local/man/man8/pfrate.8
[ "$fail" = 0 ] || { echo "deploy.sh: checks failed" >&2; exit 1; }
echo "deploy.sh: pfrate $version installed; run it with: doas pfrate"
