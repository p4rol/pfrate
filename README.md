# pfrate

Shows how many packets and bits per second match each labelled pf rule on
OpenBSD, averaged over 1, 5 and 15 minutes and 1, 3, 6, 12 and 24 hours.
`systat rules` shows the counters as they are now; pfrate shows how traffic
has changed over the day.

![pfrate full screen after a day: packet and bit rates of seven labels over windows from 1 minute to 24 hours](screenshots/full-screen.svg)

The full screen after a day: web traffic is busier now than its 24-hour
average, VPN traffic quieter. Batch mode (`-b`) prints the same tables as
text, with the date and time in the first line; here after 5 minutes, so
the windows of 15 minutes and longer still show the average since it
started. The labels and traffic in the screenshots and the examples are
made up, not a real ruleset.

```
pfrate 1.2.1  2026-12-24 14:05:00  every 10s, sampled for 5m00s, in rule order
Packets per second
 Label       1m     5m    15m     1h     3h     6h    12h    24h
 web        861    852    856    858    858    858    858    858
 dns         43     41     41     41     41     41     41     41
 ntp        127    122    121    121    121    121    121    121
 mail       3.0    3.0    3.0    3.0    3.0    3.0    3.0    3.0
 ssh in     0.4    0.4    0.4    0.4    0.4    0.4    0.4    0.4
 vpn        197    206    207    208    208    208    208    208
 blocked     25     25     25     25     25     25     25     25
 Total     1.3k   1.2k   1.3k   1.3k   1.3k   1.3k   1.3k   1.3k

Bits per second
 Label       1m     5m    15m     1h     3h     6h    12h    24h
 web       7.3M   7.2M   7.2M   7.3M   7.3M   7.3M   7.3M   7.3M
 dns        35k    33k    33k    33k    33k    33k    33k    33k
 ntp        93k    90k    89k    89k    89k    89k    89k    89k
 mail       17k    17k    17k    17k    17k    17k    17k    17k
 ssh in     489    510    512    512    512    512    512    512
 vpn       1.4M   1.4M   1.4M   1.4M   1.4M   1.4M   1.4M   1.4M
 blocked    12k    12k    12k    12k    12k    12k    12k    12k
 Total     8.8M   8.8M   8.8M   8.8M   8.8M   8.8M   8.8M   8.8M
```

A rule gets a label with the `label` option in `pf.conf`. Rules that share a
label are added together, including rules inside anchors:

```
pass in  on egress proto udp to port ntp label "ntp"
pass out on egress proto udp to port ntp label "ntp"
```

## Build and install

pfrate needs OpenBSD and nothing outside the base system; it is tested on
OpenBSD 8.0. It reads the kernel's own rule structures, so build it again
after upgrading OpenBSD.

Install it as a package, so `pkg_info` knows about it and `pkg_delete`
removes it:

```
make package-check                         # builds and checks pfrate-VERSION.tgz
doas sh pkg/deploy.sh pfrate-VERSION.tgz   # replaces the installed package
```

The package is unsigned unless `PKG_KEY` names a signify(1) secret key of
your own, for example `make package-check PKG_KEY=~/keys/my-pkg.sec
PKG_PUB=/etc/signify/my-pkg.pub`; `PKG_PUB` makes the check verify the
signature too. `pkg_add` accepts a signed package when the public key is in
`/etc/signify`, and an unsigned one only with `-D unsigned` (`pkg/deploy.sh`
asks for `PFRATE_UNSIGNED=1`). `pkg/deploy.sh` checks the package, the
program version and the manual afterwards. An older pfrate installed with `make install`
belongs to no package; remove its two files before the first deploy.

The package also puts completions for the fish shell in
`/usr/local/share/fish/vendor_completions.d`. In fish, Tab then completes the
options, the orders of `-o` and the columns of `-w`, also after `doas`.

## Use

pfrate must be started as root to open `/dev/pf`. It then runs as `nobody`
and cannot see the filesystem.

```
doas pfrate                        # full screen; o order, p shares, q quits
doas pfrate -o 1h                  # busiest labels over the last hour first
doas pfrate -w 1m,1h,24h           # only these columns: fits a narrow screen
doas pfrate -l ntp -l 'dns-*'      # only labels containing ntp, or starting dns-
doas pfrate -p                     # each label's share of the total
doas pfrate -b -s 60 -n 1440       # plain text once a minute for a day
```

| Option | Meaning |
|---|---|
| `-b` | Plain text instead of full screen; the default when output is not a terminal |
| `-l pattern` | Only labels that match; a plain word matches anywhere, `* ? [` match the whole label as in the shell; any case; repeatable |
| `-n count` | Stop after `count` updates |
| `-o order` | `rules` (default), `name`, or a column such as `1m` for busiest first |
| `-p` | Each label's share of the total instead of its rate |
| `-s seconds` | Update every `seconds` seconds (default 1, at most 3600) |
| `-V` | Print the version and exit |
| `-w columns` | Only these columns, in this order, e.g. `1m,1h,24h` |

Each table ends with a Total row: the sum of every label that matches `-l`,
including any that do not fit on the screen. It always shows the rate, so
with `-p` you can see what 100% is:

![pfrate -p: each label's share of the total packets and bits, with the Total row still a rate](screenshots/shares.svg)

With `-w`, only the chosen columns, so the tables fit a narrow terminal
(the first line is cut at the edge of the screen):

![pfrate -w 1m,1h,24h on a 44-column terminal: three columns per table](screenshots/narrow.svg)

## How the averages work

Each column is an exponentially weighted moving average, like the load
average, with its window as the time constant. Each sample is weighted by the
real time since the last one, so a slow or missed sample does not distort the
figures.

- Until pfrate has run for a whole window, that column is the average since
  it started. The first line says how long that is.
- A dash means no average yet: every label needs two samples.
- When the ruleset is reloaded, the counters restart from zero. pfrate starts
  again from the new values instead of counting the gap as no traffic.
- A label that is no longer in the ruleset falls towards zero.

`man ./pfrate.8` has the details.

## Source

| File | What it does |
|---|---|
| `pfrate.c` | Options, keys, the update loop, dropping root |
| `display.c` | The text of the display: tables, filter, columns, totals, shares |
| `pfread.c` | Reads the rules of every ruleset and anchor from `/dev/pf` |
| `labels.c` | Adds up rules that share a label; sorting |
| `rate.c` | The averages and number formatting |
| `version.h` | The version |
| `pfrate.fish` | Completions for the fish shell |
| `pkg/` | Package build (`build.sh`), deploy (`deploy.sh`) and packing list |
| `screenshots/` | The images in this README, drawn from made-up labels and traffic |
| `tests/test_pfrate.c` | Tests for `labels.c` and `rate.c`: `make test` |
| `tests/test_render.c` | Every line of the display for each layout: `make test` |
| `tests/test_cli.sh` | `-V` and bad options: `make test` |
| `tests/test_fish.sh` | `pfrate.fish` has each option and column of the program, and fish completes them: `make test` |
| `tests/test_pf.c` | Reads the real rules 2,000 times through one `/dev/pf`: `doas make test-pf` |
| `tests/test_display.sh` | Batch output from the real rules: first line, `-w`, `-l`: `doas make test-pf` |
| `tests/test_package.sh` | The package's contents and signature: `make package-check` |
| `tests/test_licence.sh` | Each source file starts with the notice in `LICENSE`: `make test` |

## Releasing

1. Set the new version in `version.h`.
2. On the OpenBSD host: `make test`, `doas make test-pf` and
   `make package-check`.
3. Merge to `main` and tag it `vVERSION`.
4. Keep a copy of the package, then
   `doas sh pkg/deploy.sh pfrate-VERSION.tgz`. To go back, deploy the
   previous version's package the same way.

## Bugs

Report bugs in [GitHub Issues](https://github.com/p4rol/pfrate/issues).
Report security problems privately, as [SECURITY.md](SECURITY.md) describes.

## Licence

pfrate is free software under the ISC licence, the licence OpenBSD prefers
for new code: see [LICENSE](LICENSE). Each source file carries the same
notice, and `make test` checks that it does.
