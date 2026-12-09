# Building the Solaris 7 SDK

Use a writable copy of the GCC 15.3 Solaris 7 sysroot. The example assumes
the SPARC cross tools are on the host’s PATH and GNU Make is named `make`.

```sh
export SYSROOT=/path/to/solaris7-sysroot-copy
export CC=sparc-sun-solaris2.7-gcc
export CXX=sparc-sun-solaris2.7-g++
export AR=sparc-sun-solaris2.7-ar
export NM=sparc-sun-solaris2.7-nm
export CFLAGS="-std=gnu11 -O2 --sysroot=$SYSROOT -mcpu=v7 -D__EXTENSIONS__ -L$SYSROOT/usr/lib"
make install-headers SYSROOT="$SYSROOT"
make
make install-toolchain SYSROOT="$SYSROOT"
```

`install-toolchain` installs the runtime, static archive and system header
additions. When refreshing an existing compiler, update the matching copies in
GCC’s `include-fixed` tree. A stale fixed header can override the sysroot copy.

During native compiler packaging, run `make install-native-headers
NATIVE_INCLUDE_DIR=/path/to/staged/include-fixed` using Python 3 on the
build host. Preserve the pipeline’s guarded-block refresh for existing vendor
headers. For libstdc++, apply `make install-cxx-overlay` after configuration
has generated its include tree, before building runtime objects. Set
`CXX_INCLUDE_DIR` to that tree and `CXX_SOURCE_ROOT` to the GCC sources
when it contains generated links. Package both the wrappers and the matching
original headers under `.solcompat-upstream`.

To stage a package, run `make install DESTDIR=/path/to/staging PREFIX=/opt/sst`.
This installs the library and notices under the staging directory.

See [testing.md](../testing.md) for verification.
