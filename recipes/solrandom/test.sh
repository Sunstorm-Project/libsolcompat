#!/bin/sh
set -eu
test -s /kernel/drv/solrandom.conf
file /kernel/drv/solrandom | grep -i sparc
file /kernel/drv/solrandom | grep -i relocatable
test -x /etc/rc2.d/S25solrandom
test -x /opt/sst/sbin/solrandom-seed
