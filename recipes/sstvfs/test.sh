#!/bin/sh
set -eu
test -s /kernel/drv/sstvfs.conf
test -s /kernel/drv/sstvfs
grep '^sstvfs[ 	]' /etc/name_to_major >/dev/null
/opt/sst/sbin/sstvfs-check
