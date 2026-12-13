PKG_CODE="SSTrand"
VERSION="1.0.0"
URL="https://codeload.github.com/smuellerDD/jitterentropy-library/tar.gz/refs/tags/v3.7.0"
SHA256="f5eaccc9d2977c83308651be9379f09f34348398f419e8f8b5bbd95928c777ed"

build_solrandom() {
    banner "Building: solrandom ${VERSION}"
    local recipe_path="${BASH_SOURCE[0]}"
    if [ -L "${recipe_path}" ]; then
        local recipe_link
        recipe_link=$(readlink "${recipe_path}") || return 1
        recipe_path="$(dirname -- "${recipe_path}")/${recipe_link}"
    fi
    local recipe_directory
    recipe_directory=$(CDPATH= cd -- "$(dirname -- "${recipe_path}")" && pwd) || return 1
    local source_directory="${recipe_directory}/../../solrandom"
    local staging_destination="${STAGING}/solrandom"
    rm -rf "${staging_destination}" || return 1
    local archive="${SOURCES}/jitterentropy-library-3.7.0.tar.gz"
    local jent="${WORK}/jitterentropy-library-3.7.0"
    download "$URL" "$archive" || return 1
    printf '%s  %s\n' "$SHA256" "$archive" | sha256sum -c - || return 1
    rm -rf "$jent" || return 1
    tar -xzf "$archive" -C "$WORK" || return 1
    patch -d "$jent" -p1 < "$recipe_directory/gethrtime.patch" || return 1
    # Upstream requires unoptimized noise sampling. No internal timer threads.
    local unit objects=()
    for unit in base gcd health noise sha3 timer; do
        ${CC} -mcpu=v8 -O0 -fwrapv -std=gnu11 -include sys/time.h \
            -I"$jent" -I"$jent/src" -c "$jent/src/jitterentropy-$unit.c" \
            -o "$jent/$unit.o" || return 1
        objects+=("$jent/$unit.o")
    done
    install -Dm 0644 "$jent/LICENSE" "${staging_destination}/opt/sst/share/doc/SSTrand/Jitterentropy-LICENSE" || return 1
    local obj="${WORK}/solrandom.o"
    local sdk="${SYSROOT_ORIG:-${SYSROOT}}"
    local inc drv="${staging_destination}/kernel/drv"
    inc=$(${CC} -print-file-name=include) || return 1
    mkdir -p "$drv" || return 1
    ${CC} -D_KERNEL -D__EXTENSIONS__ -mcpu=v8 -O2 -std=gnu99 \
        -ffreestanding -fno-builtin -nostdinc -I"$inc" -I"$sdk/usr/include" \
        -Wno-implicit-int -Wno-incompatible-pointer-types -Wno-int-conversion \
        -include "${source_directory}/kernel_abi.h" \
        -c "${source_directory}/solrandom.c" -o "$obj" || return 1
    ${LD} -r -o "$drv/solrandom" "$obj" || return 1
    install -m 0644 "${source_directory}/solrandom.conf" "$drv/" || return 1
    mkdir -p "${staging_destination}/opt/sst/sbin" || return 1
    ${CC} -mcpu=v8 -O2 -std=gnu11 -I"$jent" -I"$jent/src" -include sys/time.h \
        "${source_directory}/solrandom_seed.c" "${objects[@]}" -nodefaultlibs -lgcc -lc -lgcc \
        -o "${staging_destination}/opt/sst/sbin/solrandom-seed" || return 1
    mkdir -p "${staging_destination}/etc/rc2.d" || return 1
    install -m 0744 "${recipe_directory}/S25solrandom" \
        "${staging_destination}/etc/rc2.d/" || return 1
    find "${staging_destination}" -type d -exec chmod 0755 {} + || return 1
    chmod 0755 "$drv/solrandom" "${staging_destination}/opt/sst/sbin/solrandom-seed" || return 1
    pkg_staging "${PKG_CODE}" "${VERSION}" "${staging_destination}" "${recipe_directory}"
}
