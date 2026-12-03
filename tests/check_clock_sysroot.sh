#!/bin/sh
# Compile/link only; run the generated binaries on Solaris 7.
# SYSROOT must be a disposable copy: exercise canonical install and refresh.
set -eu
: "${SYSROOT:?set SYSROOT to a disposable Solaris 7 sysroot}"
CC=${CC:-gcc}
CXX=${CXX:-g++}
NM=${NM:-nm}
MAKE=${MAKE:-make}
OUT=${OUT:-tests/gen/clock}
LIB=${LIB:-./libsolcompat.so.2}
mkdir -p "$OUT"
$MAKE install-headers SYSROOT="$SYSROOT"
$MAKE install-headers SYSROOT="$SYSROOT"
[ "$(grep -c '^#define clock_gettime solcompat_clock_gettime$' "$SYSROOT/usr/include/time.h")" -eq 1 ]
for lang in c c++; do
    compiler=$CC
    [ "$lang" = c ] || compiler=$CXX
    # Native librt deliberately comes first. Inspect the object as well:
    # runtime success alone could accidentally depend on weak alias order.
    # Select the freshly installed headers ahead of bootstrap include-fixed.
    $compiler ${CFLAGS:-} --sysroot="$SYSROOT" -isystem "$SYSROOT/usr/include" -x "$lang" -c \
        tests/clock_sysroot.c -o "$OUT/clock-$lang.o"
    $NM -u "$OUT/clock-$lang.o" > "$OUT/clock-$lang.symbols"
    grep ' U solcompat_clock_gettime$' "$OUT/clock-$lang.symbols"
    grep ' U solcompat_clock_getres$' "$OUT/clock-$lang.symbols"
    $CC ${CFLAGS:-} --sysroot="$SYSROOT" "$OUT/clock-$lang.o" \
        -lrt "$LIB" -o "$OUT/clock-$lang"
done
