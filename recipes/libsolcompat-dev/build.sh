PKG_CODE="lsolca"
VERSION="1.0.0"
URL=""
SHA256=""

# SSTlsolc-dev — libsolcompat static archive. Cross-build sysroot uses
# this for any static-link fallback scenarios during toolchain bootstrap
# and package builds. Never shipped to Solaris targets (publish=no).
#
# Shares source with SSTlsolc. prepare_sysroot() already builds
# libsolcompat.a into ${WORK}/libsolcompat-build; we just package it.
build_libsolcompat_dev() {
    banner "Building: libsolcompat-dev (static archive)"

    # prepare_sysroot's fast path returns early without creating the
    # libsolcompat-build dir, so pull libsolcompat.a from the extracted
    # sysroot when necessary.
    local lbuild="${WORK}/libsolcompat-build"
    local a_src
    if [ -f "${lbuild}/libsolcompat.a" ]; then
        a_src="${lbuild}/libsolcompat.a"
    elif [ -f "${SYSROOT}/usr/lib/libsolcompat.a" ]; then
        a_src="${SYSROOT}/usr/lib/libsolcompat.a"
    else
        die "libsolcompat.a not found in ${lbuild}/ or ${SYSROOT}/usr/lib/"
    fi

    local dest="${STAGING}/libsolcompat-dev"
    rm -rf "$dest"
    mkdir -p "${dest}/usr/lib" \
             "${dest}${PREFIX}/share/doc/solcompat-dev"

    cp "${a_src}" "${dest}/usr/lib/libsolcompat.a"

    cat > "${dest}${PREFIX}/share/doc/solcompat-dev/README" << 'DEV_README_EOF'
SSTlsolc-dev — libsolcompat static archive for cross-build sysroot use.
This package is build-system-only (traits: publish=no). Do not install
on Solaris 7 target systems. The runtime companion SSTlsolc ships
libsolcompat.so.1 which is sufficient for target runtime.
DEV_README_EOF

    pkg_staging "${PKG_CODE}" "${VERSION}" "${dest}" "${PACKAGES_DIR}/libsolcompat-dev"
}
