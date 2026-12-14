PKG_CODE="SSTlsolc"
VERSION="1.0.4"
URL=""
SHA256=""

# SSTlsolc — libsolcompat runtime: libsolcompat.so.1 + libsolcompat.so
# symlink at /opt/sst/lib. Shipped to Solaris targets.
#
# The static archive libsolcompat.a lives in a companion package,
# SSTlsolc-dev (see packages/libsolcompat-dev/), which is build-
# system-only and filtered out of release uploads via publish=no.
build_libsolcompat() {
    banner "Building: libsolcompat (runtime shared library)"

    # prepare_sysroot's fast path (SST_SYSROOT_TARBALL extract) returns
    # early without creating ${WORK}/libsolcompat-build/, so pull
    # libsolcompat.so.1 from the extracted sysroot when the build dir
    # isn't present. Legacy in-container rebuild path still works too.
    local lbuild="${WORK}/libsolcompat-build"
    local so_src
    if [ -f "${lbuild}/libsolcompat.so.1" ]; then
        so_src="${lbuild}/libsolcompat.so.1"
    elif [ -f "${SYSROOT}/usr/lib/libsolcompat.so.1" ]; then
        so_src="${SYSROOT}/usr/lib/libsolcompat.so.1"
    else
        die "libsolcompat.so.1 not found in ${lbuild}/ or ${SYSROOT}/usr/lib/"
    fi

    local dest="${STAGING}/libsolcompat"
    rm -rf "$dest"
    mkdir -p "${dest}${PREFIX}/lib" \
             "${dest}${PREFIX}/share/doc/solcompat"

    # Install the .so at ${PREFIX}/lib (= /opt/sst/lib), the same place SST
    # binaries rpath at link time. Earlier layouts shipped to /usr/lib and
    # left /opt/sst/lib/libsolcompat unmanaged — when an older SSTlsolc had
    # been installed there, it shadowed the new /usr/lib copy via rpath
    # search order and downstream packages (SSTlstdc 15.2 missed
    # secure_getenv, SSTossh 10.3 missed ucred_getrgid, SSTgawk 5.4 missed
    # mbrtoc32) failed at runtime even though libsolcompat had all three
    # symbols. Owning ${PREFIX}/lib here lets pkgadd replace cleanly on
    # upgrade and pkgrm remove cleanly on uninstall.
    cp "${so_src}" "${dest}${PREFIX}/lib/libsolcompat.so.1"
    ln -sf libsolcompat.so.1 "${dest}${PREFIX}/lib/libsolcompat.so"

    # Docs from the read-only libsolcompat source bind mount — present
    # on both fast-path and legacy.
    cp "${LIBSOLCOMPAT}/README.md" "${dest}${PREFIX}/share/doc/solcompat/" 2>/dev/null || true
    cp "${LIBSOLCOMPAT}/LICENSE"   "${dest}${PREFIX}/share/doc/solcompat/" 2>/dev/null || true
    if [ -f "${LIBSOLCOMPAT}/MATH-NOTICES" ]; then
        cp "${LIBSOLCOMPAT}/MATH-NOTICES" "${dest}${PREFIX}/share/doc/solcompat/" || return 1
    fi

    pkg_staging "${PKG_CODE}" "${VERSION}" "${dest}" "${PACKAGES_DIR}/libsolcompat"
}
