# Security

## Reporting a problem

Please report a security problem privately: on GitHub, open the
repository's Security tab and choose "Report a vulnerability". Do not
open a public issue for it. Say which version you used (`pfrate -V`), what
you did, and what happened.

## Supported versions

Only the latest release gets security fixes.

## What pfrate can do

pfrate must be started as root, to open `/dev/pf`. It opens it read-only,
then hides the whole filesystem with unveil(2) and becomes the user
`nobody` before it reads any rules. pledge(2) is not used, because it does
not allow the ioctls that read the rules. pfrate never changes the
ruleset: the kernel refuses the ioctls that change it on a read-only
`/dev/pf`.
