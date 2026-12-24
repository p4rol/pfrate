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
# pfrate.fish against the program: each letter of the getopt(3) string in
# pfrate.c is completed and no other, and the columns are those of
# rate_window_names in rate.c. Where fish is installed, fish reads the file
# and gives the expected completions. No root needed.
set -u
prog=${1:?usage: test_fish.sh PROGRAM}
file=pfrate.fish
fail=0
lines=0
problem() { printf 'fish check failed: %s\n' "$*" >&2; fail=1; }
export LC_ALL=C

optstring=$(sed -n 's/.*getopt(argc, argv, "\([^"]*\)").*/\1/p' pfrate.c)
[ -n "$optstring" ] || problem "no getopt string in pfrate.c"
letters=$(printf '%s' "$optstring" | tr -d ':' | fold -w 1 | sort | tr -d '\n')
have=$(sed -n 's/^complete -c pfrate .*-s \([^ ]\) .*/\1/p' "$file" | sort |
    tr -d '\n')
[ "$letters" = "$have" ] ||
    problem "the options are \"$letters\", but $file completes \"$have\""

columns=$(awk '/rate_window_names\[NWINDOWS\]/ { on = 1; next }
    on && /};/ { exit } on' rate.c | tr -d '"' | tr ',\t\n' '   ' |
    tr -s ' ' | sed 's/^ //; s/ $//')
[ -n "$columns" ] || problem "no columns read from rate.c"
have=$(sed -n "s/^    printf '%s\\\\n' \(1m.*\)$/\1/p" "$file")
[ "$columns" = "$have" ] ||
    problem "the columns are \"$columns\", but $file has \"$have\""

if ! command -v fish >/dev/null 2>&1; then
	[ "$fail" = 0 ] || exit 1
	echo "fish checks passed: ${#letters} options, the columns (no fish, so no completions were tried)"
	exit 0
fi

fish --no-execute "$file" || problem "fish cannot read $file"
if command -v fish_indent >/dev/null 2>&1; then
	fish_indent --check "$file" ||
	    problem "$file is not laid out as fish_indent lays it out"
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/pfrate-fish.XXXXXXXX") || exit 1
trap 'rm -rf "$tmp"' 0
mkdir "$tmp/completions" "$tmp/none" "$tmp/work"
cp "$file" "$tmp/completions/"
: >"$tmp/work/plain"

# What fish completes for the command line $1, with only this file's
# completions: one a line, with its description after a tab. fish sources
# the file: fish 4.2 does not autoload completions for complete -C in
# fish -c, as 4.9 does. fish_complete_path is an empty directory, so no
# installed copy is loaded beside it.
completions() {
	(cd "$tmp/work" && env XDG_CONFIG_HOME="$tmp/config" \
	    XDG_DATA_HOME="$tmp/data" fish --no-config -c \
	    'set fish_complete_path $argv[1]; source $argv[3]; complete -C $argv[2]' \
	    "$tmp/none" "$1" "$tmp/completions/$file") 2>"$tmp/err"
	[ ! -s "$tmp/err" ] ||
	    problem "\"$1\": fish wrote errors: $(cat "$tmp/err")"
}

# The completions for the command line $1 must be $2: the words only,
# sorted, separated by spaces.
expect() {
	lines=$((lines + 1))
	got=$(completions "$1" | cut -f 1 | sort | tr '\n' ' ')
	got=${got% }
	[ "$got" = "$2" ] || problem "\"$1\" gives \"$got\", not \"$2\""
}

sorted() { printf '%s\n' "$@" | sort | tr '\n' ' ' | sed 's/ $//'; }

expect "pfrate -" "$(printf '%s' "$letters" | fold -w 1 | sed 's/^/-/' |
    sort | tr '\n' ' ' | sed 's/ $//')"
expect "pfrate " ""
expect "pfrate -o " "$(sorted rules name $columns)"
expect "pfrate -w " "$(sorted $columns)"
expect "pfrate -w 1m," "$(sorted $(for c in $columns; do
    [ "$c" = 1m ] || echo "1m,$c"; done))"
expect "pfrate -w 1m,24h," "$(sorted $(for c in $columns; do
    [ "$c" = 1m ] || [ "$c" = 24h ] || echo "1m,24h,$c"; done))"
expect "pfrate -l " ""
expect "pfrate -s " ""
expect "pfrate -b -" "$(printf '%s' "$letters" | fold -w 1 | sed 's/^/-/' |
    sort | tr '\n' ' ' | sed 's/ $//')"
completions "pfrate -o " | grep -q "^rules	the order of the rules (the default)\$" ||
    problem "-o rules does not have its description"

[ "$fail" = 0 ] || exit 1
echo "fish checks passed: ${#letters} options, the columns, $lines command lines"
