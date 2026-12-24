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
# The package built by pkg/build.sh: the program, manual and fish
# completions and nothing else, the program is this version, the manual
# matches pfrate.8, the completions pfrate.fish, and the signature checks
# out when a public key is given.
set -eu
package=${1:?usage: test_package.sh PACKAGE PROGRAM [PUBLIC-KEY]}
prog=${2:?usage: test_package.sh PACKAGE PROGRAM [PUBLIC-KEY]}
pub=${3-}
work=$(mktemp -d "${TMPDIR:-/tmp}/pfrate-package-test.XXXXXXXX")
trap 'rm -rf "$work"' 0
fail=0
problem() { printf 'package check failed: %s\n' "$*" >&2; fail=1; }

tar -xzf "$package" -C "$work"
contents=$work/+CONTENTS
[ -f "$contents" ] || { problem "no +CONTENTS"; exit 1; }
version=$("$prog" -V | awk '{print $2}')
for line in "@name pfrate-$version" "@cwd /usr/local" "@bin sbin/pfrate" \
    "@man man/man8/pfrate.8"; do
	grep -qxF "$line" "$contents" || problem "missing: $line"
done
grep -q '^@depend ' "$contents" && problem "has dependencies: $(grep '^@depend ' "$contents")"
files=$(grep -E '^@(file|bin|man|rcscript|lib|shell|so|static-lib|info|sample) ' \
    "$contents" | awk '{print $2}' | sort | tr '\n' ' ')
[ "$files" = "man/man8/pfrate.8 sbin/pfrate " ] || problem "unexpected files: $files"
[ -f "$work/sbin/pfrate" ] && [ "$("$work/sbin/pfrate" -V)" = "pfrate $version" ] ||
    problem "packaged program is not $version"
cmp -s "$work/man/man8/pfrate.8" pfrate.8 || problem "packaged manual differs from pfrate.8"
fish=share/fish/vendor_completions.d/pfrate.fish
grep -qxF "$fish" "$contents" || problem "missing: $fish"
cmp -s "$work/$fish" pfrate.fish ||
    problem "packaged fish completions differ from pfrate.fish"
if [ -n "$pub" ]; then
	signify -qVz -p "$pub" -x "$package" -m /dev/null ||
	    problem "signature does not verify with $pub"
fi
[ "$fail" = 0 ] || exit 1
echo "package checks passed: $(basename "$package"): program $version, manual, fish completions${pub:+, signature}"
