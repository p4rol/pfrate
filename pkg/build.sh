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
# Builds pfrate-VERSION.tgz in the current directory with pkg_create(1)
# from pkg/PLIST, without the ports tree, and signs it with pkg_sign(1)
# when the secret key exists.  pfrate needs only the base system.
set -eu
prog=${1:?usage: pkg/build.sh PROGRAM [SECRET-KEY]}
key=${2-}
version=$("$prog" -V | awk '{print $2}')
package=pfrate-$version.tgz
work=$(mktemp -d "${TMPDIR:-/tmp}/pfrate-pkg.XXXXXXXX")
trap 'rm -rf "$work"' 0

fake=$work/fake
fish=usr/local/share/fish/vendor_completions.d
install -d "$fake/usr/local/sbin" "$fake/usr/local/man/man8" "$fake/$fish"
install -c -s -m 555 "$prog" "$fake/usr/local/sbin/pfrate"
install -c -m 444 pfrate.8 "$fake/usr/local/man/man8/pfrate.8"
install -c -m 444 pfrate.fish "$fake/$fish/pfrate.fish"

rm -f "$package"
pkg_create -x -B "$fake" -p /usr/local -d pkg/DESCR -f pkg/PLIST \
    -D COMMENT="average traffic rates for each pf rule label" \
    -D FULLPKGPATH=local/pfrate -D PORTSDIR=/nonexistent \
    "$work/$package"

if [ -n "$key" ] && [ -f "$key" ]; then
	mkdir "$work/signed"
	pkg_sign -s signify2 -s "$key" -o "$work/signed" "$work/$package"
	mv "$work/signed/$package" "$package"
	echo "pkg/build.sh: $package signed with $(basename "$key" .sec)"
else
	mv "$work/$package" "$package"
	echo "pkg/build.sh: $package is unsigned (no key${key:+ at $key});" \
	    "pkg_add needs -D unsigned"
fi
