#!/bin/bash
# Build a freestanding, relocatable Solaris 7 driver from the original SDK.
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
out=${1:?usage: build.sh output-directory}
: "${CC:?}" "${LD:?}" "${NM:?}" "${SYSROOT_ORIG:?}"
mkdir -p "$out"
inc=$("$CC" -print-file-name=include)
"$CC" -D_KERNEL -D__EXTENSIONS__ -mcpu=v8 -O2 -std=gnu99 \
    -ffreestanding -fno-builtin -nostdinc -I"$inc" -I"$SYSROOT_ORIG/usr/include" \
    -Wno-implicit-int -Wno-incompatible-pointer-types -Wno-int-conversion \
    -include "$src/kernel_abi.h" -c "$src/sstvfs.c" -o "$out/sstvfs.o"
"$LD" -r -o "$out/sstvfs" "$out/sstvfs.o"
export LC_ALL=C
readelf -h "$out/sstvfs" >"$out/header"
grep 'Class:.*ELF32' "$out/header"
grep 'Data:.*big endian' "$out/header"
grep 'Type:.*REL ' "$out/header"
grep 'Machine:.*Sparc' "$out/header"
"$NM" "$out/sstvfs" >"$out/symbols"
for entry in _init _info _fini; do
    grep " T ${entry}$" "$out/symbols"
done
# Keep accidental runtime helper or userland library calls out of the module.
"$NM" -u "$out/sstvfs" | while read -r kind symbol; do
    case "$kind:$symbol" in
        U:ddi_copyin|U:ddi_create_minor_node|U:ddi_get_instance|U:ddi_prop_op|\
        U:ddi_remove_minor_node|U:fassign|U:getminor|U:lookupname|U:lookuppn|\
        U:mod_driverops|U:mod_info|U:mod_install|U:mod_remove|U:nochpoll|\
        U:nodev|U:nulldev|U:pn_free|U:pn_get|U:threadp|U:ufs_vnodeops|U:vn_rele) ;;
        *) echo "Unreviewed kernel import: $kind $symbol" >&2; exit 1 ;;
    esac
done
