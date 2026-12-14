#!/bin/sh
# libsolcompat/test.sh — runs on the Solaris 7 VM after pkgadd of SSTlsolc.
# Exit 0 = pass; non-zero = fail.
#
# SSTlsolc ships libsolcompat.so.1 + libsolcompat.so symlink at /opt/sst/lib.
# The static archive libsolcompat.a lives in SSTlsolc-dev which is a
# build-system-only package not shipped to Solaris targets.

set -e

LIB_DIR=/opt/sst/lib

if [ ! -f "$LIB_DIR/libsolcompat.so.1" ]; then
    echo "FAIL: libsolcompat.so.1 not found in $LIB_DIR"
    ls -la "$LIB_DIR"/libsolcompat* 2>&1 | head
    exit 1
fi

file "$LIB_DIR/libsolcompat.so.1" | grep -i sparc >/dev/null \
    || { echo "FAIL: libsolcompat.so.1 is not a SPARC artifact: `file $LIB_DIR/libsolcompat.so.1`"; exit 1; }

echo "PASS: libsolcompat runtime present at $LIB_DIR/libsolcompat.so.1"
