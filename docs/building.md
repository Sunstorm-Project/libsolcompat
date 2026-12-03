# Cross-compiling and testing

Use the SPARC cross tools from the Sunstorm toolchain container and a
writable copy of the Solaris 7 sysroot.

```sh
export SYSROOT=/path/to/solaris7-sysroot-copy
export CC=sparc-sun-solaris2.7-gcc CXX=sparc-sun-solaris2.7-g++
export AR=sparc-sun-solaris2.7-ar NM=sparc-sun-solaris2.7-nm
export CFLAGS="-std=gnu11 -O2 --sysroot=$SYSROOT -mcpu=v7 -D__EXTENSIONS__ -L$SYSROOT/usr/lib"
make install-headers SYSROOT="$SYSROOT"
make
make install-toolchain SYSROOT="$SYSROOT"
make check check-clock-sysroot SYSROOT="$SYSROOT"
```

The installed runtime is `libsolcompat.so.1`. Refresh the compiler’s matching
fixed headers and rebuild programs that use the corrected clock, native file,
or large-file interfaces. Replacing a shared library cannot change the
declarations or symbol references compiled into a program.

On Solaris 7, run `make test-clock-sysroot` with the same variables. For a
cross-build, copy `tests/gen/clock/clock-c`, `tests/gen/clock/clock-c++`, and
the matching library into a private directory on the target. Run the two
programs with `LD_LIBRARY_PATH` set to that directory and verify their
library path with `ldd`.

The `check-audit`, `check-followup`, and `check-random-fs` targets build
additional regression programs. Their corresponding `test-` targets execute
them on Solaris. [Audit findings](audit-2026-12-02.md)
