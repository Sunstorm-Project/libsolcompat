#!/bin/sh
# For an isolated Solaris test guest after pkgadd, with no other consumers.
# Pass the absolute path to the compiled test_random_device and an empty,
# private working directory on persistent storage. Run again after reboot.
set -eu
umask 077
probe=$1
work=$2
case "$probe" in /*) ;; *) exit 2 ;; esac
cd "$work"
test -x "$probe"
test ! -f /etc/solrandom.seed
pkgchk SSTrand
if test -f before; then
    "$probe"
    dd if=/dev/urandom of=after bs=32 count=1
    test "`wc -c < after`" -eq 32
    test "`wc -c < before`" -eq 32
    if cmp before after; then echo 'FAIL: repeated first block' >&2; exit 1; fi
    rm before after
    echo 'PASS: automatic startup and distinct output after reboot'
    exit 0
fi
/etc/rc2.d/S25solrandom start
"$probe"
(
    exec 3</dev/urandom
    if /opt/sst/sbin/solrandom-seed --stop; then
        echo 'FAIL: driver stopped with an active reader' >&2
        exit 1
    fi
    dd bs=32 count=1 <&3 >/dev/null
)
/opt/sst/sbin/solrandom-seed --stop
if dd if=/dev/urandom of=/dev/null bs=32 count=1; then
    echo 'FAIL: unseeded read' >&2
    exit 1
fi
/etc/rc2.d/S25solrandom start
"$probe"
dd if=/dev/urandom of=before bs=32 count=1
test "`wc -c < before`" -eq 32
echo 'PASS: shutdown and reseed. Reboot the test guest and repeat this command.'
