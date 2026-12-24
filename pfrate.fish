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

# fish completions for pfrate(8). The package puts this file in
# /usr/local/share/fish/vendor_completions.d, where fish finds the
# completions of the programs it does not come with.
#
# tests/test_fish.sh checks that each option of pfrate.c and each column of
# rate.c is here, and tries the completions with fish if it is installed.

# The columns, as rate_window_names in rate.c.
function __pfrate_columns
    printf '%s\n' 1m 5m 15m 1h 3h 6h 12h 24h
end

# What -o takes: rules, name, or a column.
function __pfrate_orders
    printf '%s\t%s\n' rules 'the order of the rules (the default)'
    printf '%s\t%s\n' name 'the labels by name'
    for column in (__pfrate_columns)
        printf '%s\t%s\n' $column "the busiest labels in $column first"
    end
end

# What -w takes: a list such as 1m,1h,24h, each column at most once. After
# a comma, each column not yet listed, after the list so far. fish's own
# __fish_complete_list is not used: its sed expression uses \+, which
# OpenBSD's sed does not take.
function __pfrate_column_list
    set -l before (string match -r -- '^.*,' "$(commandline -ct)")
    set -l listed (string split -- , "$before")
    for column in (__pfrate_columns)
        contains -- $column $listed; and continue
        printf '%s%s\n' "$before" $column
    end
end

complete -c pfrate -f
complete -c pfrate -s b -d 'print each update as plain text'
complete -c pfrate -s l -x -d 'show only the labels that match this pattern'
complete -c pfrate -s n -x -d 'stop after this many updates'
complete -c pfrate -s o -x -a '(__pfrate_orders)' -d 'the order of the labels'
complete -c pfrate -s p -d "show each label's share of the total"
complete -c pfrate -s s -x -d 'update every this many seconds (1 to 3600)'
complete -c pfrate -s V -d 'print the version'
complete -c pfrate -s w -x -a '(__pfrate_column_list)' -d 'show only these columns, such as 1m,1h,24h'
