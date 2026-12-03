# libsolcompat

POSIX.1-2024 compatibility library for Solaris 7 SPARC.

libsolcompat bridges the gap between Solaris 7's SUSv2/POSIX.1-1997 APIs and the POSIX.1-2024 (Issue 8) standard. It provides 300+ functions across 23 source files that are missing from Solaris 7 but required by current versions of GCC, GNU coreutils, Python, OpenSSL, git, SDL2, ScummVM, and other tools.

Part of the [Sunstorm Project](https://github.com/Sunstorm-Project). Installed as Wave 0 in the SST build pipeline — every subsequent package links against it.

## What It Provides

| Module | Functions |
|--------|-----------|
| **snprintf** | C99-conformant `snprintf`/`vsnprintf` (Solaris 7 returns -1 on truncation) |
| **string** | `strndup`, `strnlen`, `strlcpy`, `strlcat`, `strcasestr`, `memmem`, `strsep`, `stpcpy`, `stpncpy`, `strchrnul`, `memrchr`, `strsignal`, `strerror_r` (GNU-compatible) |
| **stdio** | `getline`, `getdelim`, `vasprintf`, `asprintf`, `dprintf`, `fmemopen`, `open_memstream`, `preadv`, `pwritev` |
| **stdlib** | `setenv`, `unsetenv`, `mkdtemp`, `_Exit`, `strtoimax`, `strtoumax`, `strtof`, `strtold`, `atoll`, `qsort_r`, `imaxabs`, `imaxdiv` |
| **c99_types** | `SCN*` scan format macros, `INTMAX_C`/`UINTMAX_C` |
| **network** | `getaddrinfo`/`freeaddrinfo`/`gai_strerror`/`getnameinfo`, `inet_ntop`/`inet_pton`, full IPv6 types (`struct sockaddr_in6`, `struct sockaddr_storage`, `IN6_IS_ADDR_*`), `getifaddrs`/`freeifaddrs`, `if_nametoindex`/`if_indextoname`/`if_nameindex`, `accept4`, `sockatmark` |
| **clock** | `CLOCK_MONOTONIC` (via `gethrtime()`), `CLOCK_PROCESS_CPUTIME_ID`, `CLOCK_THREAD_CPUTIME_ID`, `clock_nanosleep`, `timegm` |
| **math** | 100+ C99 functions: all float (`fabsf`, `sinf`, ...) and long double (`fabsl`, `sinl`, ...) variants, `round`, `trunc`, `log2`, `exp2`, `fdim`, `fmin`, `fmax`, `tgamma`, `nearbyint`, `lrint`/`llrint`, `lround`/`llround`, `nan`/`nanf`/`nanl`, `fpclassify`, `NAN`, `INFINITY`, `cexp` |
| **fenv** | Full C99 `<fenv.h>`: `fegetround`/`fesetround`, `feclearexcept`/`feraiseexcept`/`fetestexcept`, `fegetenv`/`fesetenv`, `feholdexcept`/`feupdateenv` — real SPARC FSR implementation |
| **memory** | `posix_memalign`, `aligned_alloc`, `reallocarray`, `posix_madvise`, `MAP_ANONYMOUS` wrapper (redirects through `/dev/zero`) |
| **filesystem** | `utimes`, `futimens`, `utimensat`, `flock`, `scandir`/`alphasort`, `fdopendir`, `dirfd`, `posix_fadvise`, `posix_fallocate` |
| **at_funcs** | `openat`, `mkdirat`, `renameat`, `unlinkat`, `fstatat`, `fchownat`, `fchmodat`, `readlinkat`, `symlinkat`, `linkat`, `faccessat` (mutex-protected `fchdir` emulation) |
| **pty** | `posix_openpt`, `openpty`, `forkpty`, `login_tty`, `cfmakeraw` |
| **process** | `daemon`, `err`/`warn`/`errx`/`warnx`, `posix_spawn`/`posix_spawnp` (full file_actions + spawnattr), `pipe2`, `dup3`, `mkostemp`, `execvpe`, `getgrouplist` |
| **poll** | `ppoll`, `pselect` |
| **random** | `explicit_bzero`, `getentropy`, `arc4random`/`arc4random_buf`/`arc4random_uniform` |
| **ctype** | `isblank`, locale-aware `_l` variants: `isalnum_l`, `isalpha_l`, `isblank_l`, `iscntrl_l`, `isdigit_l`, `isgraph_l`, `islower_l`, `isprint_l`, `ispunct_l`, `isspace_l`, `isupper_l`, `isxdigit_l`, `tolower_l`, `toupper_l` |
| **locale** | `newlocale`/`uselocale`/`freelocale`/`duplocale`, `locale_t`, `LC_*_MASK`, `LC_GLOBAL_LOCALE`, `nl_langinfo_l` |
| **threading** | `pthread_setname_np`, `sem_timedwait`, `pthread_condattr_getclock`/`setclock`, `pthread_attr_getstack`/`setstack` |
| **mqueue** | `mq_timedreceive`, `mq_timedsend` |
| **getopt** | `getopt_long`, `getopt_long_only` |
| **atomic** | GCC `__atomic_*` builtins (load/store/exchange/CAS/fetch_add/fetch_or/...) for 1/4/8-byte types, plus Solaris-style `atomic_add_int`/`atomic_cas_uint`/`atomic_swap_ptr` |
| **hwcap** | `getisax()` stub (Solaris 9+ feature) |
| **xpg** | `__xpg6` symbol, `KSTAT_DATA_STRING` constants |
| **sysroot headers** | Installed via `sysroot-overlay/` (wholly new headers Solaris 7 lacks: `stdint.h`, `endian.h`, `fenv.h`, `getopt.h`, `atomic.h`, `ifaddrs.h`, `error.h`, `complex.h`, `mntent.h`, `pty.h`, `spawn.h`, `stdatomic.h`, `stdbool.h`, `threads.h`, `uchar.h`, `ucred.h`, `xlocale.h`, `netinet/in6.h`, `sys/auxv.h`, `sys/random.h`, `sys/soundcard.h`, `sys/xattr.h`) and `sysroot-prep/*.append`/`*.prepend` (POSIX/C99 additions appended to pristine Solaris 7 headers: `stdio.h`, `stdlib.h`, `string.h`, `math.h`, `time.h`, `locale.h`, `sys/mman.h`, `sys/socket.h`, `netdb.h`, …) |

## Building

### Cross-compile (from x86_64 Linux host using the toolchain container)

```sh
make \
  CC=sparc-sun-solaris2.7-gcc \
  AR=sparc-sun-solaris2.7-ar \
  RANLIB=sparc-sun-solaris2.7-ranlib \
  CFLAGS="-O2 --sysroot=/opt/sysroot-build -mcpu=v7 -D__EXTENSIONS__"
```

Cross-compiler lives at `/opt/cross/bin/sparc-sun-solaris2.7-*` inside the toolchain container. Sysroot is at `/opt/sysroot-build`.

### Native (on Solaris 7 SPARC)

```sh
gmake
```

### Install

```sh
gmake install DESTDIR=/path/to/staging PREFIX=/opt/sst
```

This installs:
- `lib/libsolcompat.a` — static library
- `lib/libsolcompat.so.2` — shared library
- `include/solcompat/*.h` — implementation headers for the solcompat-extension API

Separately, `make install-headers` applies the `sysroot-overlay/` and `sysroot-prep/` trees to the cross-sysroot so pristine Solaris 7 headers gain POSIX/C99 declarations that the libsolcompat `.a`/`.so.2` back at link time. This is driven by `toolchain/bootstrap.sh` in the sst-build-pipeline and is not normally invoked standalone.

## Usage

### Cross-compile (sst-build-pipeline)

The pipeline's `toolchain/bootstrap.sh` runs `make install-headers` into the writable sysroot and links `libsolcompat.so.2` into `cc1`'s `DT_NEEDED` via `patches.sh` Patch 7 (`LIB_SPEC`). No per-package configuration is needed; every target binary picks up libsolcompat automatically.

### Selective

```c
#include <solcompat/snprintf.h>
#include <solcompat/string_ext.h>
```

## CI

`.github/workflows/ci.yml` runs on push to `master` and on tag push (`v*`).

Three jobs:

1. **cross-compile** — Pulls toolchain image, builds `libsolcompat.a` and `libsolcompat.so.2`, verifies symbol table.

2. **qemu-test** — Cross-compiles test binary, boots Solaris 7 VM via QEMU, transfers and runs `test_all` natively.

3. **release** — Creates GitHub Release on `v*` tag push. Packages library + headers into `libsolcompat-<version>-sparc-solaris7.tar.gz`.

## POSIX Coverage Auditing

The SST build pipeline includes `scripts/audit-posix-coverage.sh` which compares Solaris 7 system libraries + libsolcompat against the POSIX.1-2024 (Issue 8) mandatory function list to identify remaining gaps. Run it with the sysroot for accurate results:

```sh
./scripts/audit-posix-coverage.sh \
  --sysroot /opt/sysroot \
  --libsolcompat /path/to/libsolcompat \
  --nm /opt/cross/bin/sparc-sun-solaris2.7-nm
```

## ABI 2 rebuild requirement

ABI 2 corrects the native/large-file filesystem calling conventions. Bare
`openat` and `fstatat` use native `off_t`/`struct stat`; 64-bit file-offset
consumers use `openat64`/`fstatat64` through the installed headers. There are
no aliases retaining the former broken calling convention.

The runtime SONAME is `libsolcompat.so.2`. Do not create a `.so.1` compatibility
symlink. Rebuild the prepared sysroot, toolchain/runtime libraries and affected
packages together; reject old `libsolcompat.so.1` dependencies in the rebuilt
artifacts. Existing distribution/package pins have not been advanced by this
local audit. The old pipeline's hardcoded `.so.1` paths must be migrated before
shipping ABI 2; see the audit report.

## Testing

```sh
gmake test
```

Runs `tests/test_all.c` covering all subsystems. Requires Solaris 7 SPARC (or QEMU). In CI this is handled by the `qemu-test` job.

### Installed clock API regression

Use a disposable Solaris 7 sysroot with the target compiler and library:

```sh
gmake check-clock-sysroot SYSROOT=/tmp/solaris-test-sysroot \
  CC=sparc-sun-solaris2.7-gcc CXX=sparc-sun-solaris2.7-g++ \
  NM=sparc-sun-solaris2.7-nm CFLAGS="-O2 -mcpu=v7 -D__EXTENSIONS__"
```

This builds the library, runs `install-headers` twice (including stale-block
refresh), and compiles C and C++ `<ctime>` consumers of ordinary `<time.h>`.
It selects the generated headers ahead of bootstrap `include-fixed` and
verifies references to `solcompat_clock_gettime` and `solcompat_clock_getres`.
Native `-lrt` deliberately precedes libsolcompat. On Solaris 7, run
`gmake test-clock-sysroot` with the same variables, or transfer the two
`tests/gen/clock/clock-*` executables and `libsolcompat.so.2` to an isolated
target directory and run with that directory in `LD_LIBRARY_PATH`.
The runtime check covers all four advertised clock IDs, resolutions,
monotonic advancement and `EINVAL` for invalid IDs. Thread CPU time retains
the existing process-time approximation.

The installed time header must redirect the extended clock APIs even when
native librt wins resolution of the library's bare weak aliases. The aliases
remain unchanged for consumers that bypass these headers.

For pipeline integration, advance `sst-build-pipeline`'s `libs/libsolcompat`
submodule from `0f424d9ec637d76ac9f531b6aa7f0f1130b082f0` to the fix, rebuild
the prepared sysroot, and apply its existing append-to-`include-fixed`
mirroring step before rebuilding consumers. Updating only `SSTlsolc`'s
`/opt/sst/lib/libsolcompat.so.2` cannot fix already compiled native clock
references: the correction is in the build headers. The runtime package
also owns explicit `solcompat/*.h` headers, which already provide these
redirects. No release pin or publication changes are made by this fix.

Audit edge regressions can be built with `make check-audit` and run on
Solaris 7 with `make test-audit`. The follow-up spawn, threading, memory-stream
and float-step checks use `make check-followup` / `make test-followup`.
The random-provider and filesystem ABI cases use `make check-random-fs` /
`make test-random-fs`, with freshly installed target headers selected.
See the [audit report](docs/audit-2026-12-02.md)
for reproduced bugs, entropy-provider requirements and remaining limitations.

## Design Notes

- **Thread safety**: The `*at()` functions use a global mutex + `fchdir()` dance. Single-threaded code is unaffected; multi-threaded code gets serialized through these specific calls.
- **IPv6**: Emulated over IPv4 via `gethostbyname`. Solaris 7 has experimental IPv6 kernel support but we don't rely on it. Full `struct sockaddr_in6` and `IN6_IS_ADDR_*` macros are provided for compilation compatibility.
- **No ELF TLS**: Solaris 7's linker doesn't support `__thread`. Use `--disable-tls` when building GCC (which activates emutls in libgcc).
- **Random quality**: If SUNWski is installed, `/dev/random` provides real entropy. Otherwise falls back to a PRNG seeded from `gethrtime()`.
- **fenv.h**: Real SPARC FSR (floating-point status register) implementation via inline assembly, not stubs.
- **Locale**: Per-thread locale (`newlocale`/`uselocale`) delegates to global `setlocale()`. The `_l` ctype variants ignore the locale argument. This is sufficient for the "temporarily switch to C locale" pattern used by most software.
- **MAP_ANONYMOUS**: Solaris 7 kernel has no anonymous mmap. The wrapper opens `/dev/zero` and uses it as the backing fd — transparent to callers.

## Target Environment

- Solaris 7 (SunOS 5.7) SPARC
- GCC cross-compiler (`sparc-sun-solaris2.7-gcc`) or native GCC
- Install prefix: `/opt/sst`

## License

MIT — see [LICENSE](LICENSE)

### Clock-header validation (2026-12-02)

An isolated SDK cross-build passed `make check` (5 checks) and
`make check-clock-sysroot`. On an isolated QEMU Solaris 7/SPARC guest, the
same C and C++ regression compiled against the original `decdda0` header
failed with `EINVAL`; both passed with the corrected generated header and
native `-lrt` first. The matching library was used for both revisions.
Physical SPARC validation was not performed.
