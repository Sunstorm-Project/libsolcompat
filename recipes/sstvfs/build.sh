PKG_CODE="SSTvfs"
VERSION="1.0.0"
URL=""
SHA256=""

build_sstvfs() {
    banner "Building: sstvfs ${VERSION}"
    local recipe src out dest
    recipe=$(dirname "$(readlink -f "${BASH_SOURCE[0]}")") || return 1
    src="${LIBSOLCOMPAT:-${recipe}/../..}/sstvfs"
    if [ ! -f "$src/build.sh" ] && [ -f "${recipe}/../../sstvfs/build.sh" ]; then
        src="${recipe}/../../sstvfs"
    fi
    ensure_deps sstvfs || return 1
    out="${WORK}/sstvfs"
    dest="${STAGING:?}/sstvfs"
    rm -rf "$dest" || return 1
    CC="$CC" LD="$LD" NM="$NM" SYSROOT_ORIG="${SYSROOT_ORIG:?}" \
        bash "$src/build.sh" "$out" || return 1
    install -Dm 0644 "$out/sstvfs" "$dest/kernel/drv/sstvfs" || return 1
    install -Dm 0644 "$src/sstvfs.conf" "$dest/kernel/drv/sstvfs.conf" || return 1
    # This probe must work before SSTlsolc and its dependent packages exist.
    "$CC" --sysroot="$SYSROOT_ORIG" -mcpu=v8 -O2 -I"$src" \
        "$recipe/probe.c" -nodefaultlibs -lgcc -lc -lgcc -o "$out/sstvfs-check" || return 1
    install -Dm 0755 "$out/sstvfs-check" "$dest${PREFIX}/sbin/sstvfs-check" || return 1
    install -Dm 0644 "$src/../LICENSE" "$dest${PREFIX}/share/doc/SSTvfs/LICENSE" || return 1
    find "$dest" -type d -exec chmod 0755 {} + || return 1
    pkg_staging "$PKG_CODE" "$VERSION" "$dest" "$recipe"
}
