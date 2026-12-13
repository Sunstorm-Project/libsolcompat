# libsolcompat

libsolcompat helps C and C++ programs that need newer Unix features run on
Solaris 7 for SPARC. It adds clocks for measuring elapsed time, file and
network functions, process creation, and extended-precision math.

## Using the library

Build with the Sunstorm SDK headers and link with `-lsolcompat`. Include the
usual C headers in your program. For example, `<time.h>` provides
`clock_gettime(CLOCK_MONOTONIC, &now)` for measuring elapsed time.

Use matching SDK headers and runtime libraries when building programs that
use file sizes or offsets.

## Building

On SPARC, install the matching Solaris 7 SDK headers, GCC, and GNU Make.
Then run these commands from the source directory.

```sh
export CC=gcc CFLAGS="-std=gnu11 -O2 -mcpu=v7 -D__EXTENSIONS__"
gmake
```

To build on another system or stage a package, follow the
[build instructions](docs/building.md). See [testing.md](testing.md) for verification.

## Solaris 7 limits

The thread CPU clock measures a single thread when it has its own Solaris
lightweight process. It returns `ENOTSUP` when threads share that resource.
Thread locale selection covers text conversion, sorting, numbers, dates and currency. Some
Solaris functions still use the process locale. On UFS, `posix_fallocate`
returns `EINVAL` if it cannot reserve the requested space.

When `pselect` or `ppoll` changes the signal mask and waits on a descriptor
or a timeout, a signal handler can run just before the wait begins. The
call can then keep waiting after the signal arrives.

## License

[MIT license](LICENSE) · [Bundled code notices](MATH-NOTICES)

## Solaris randomness

The independent [solrandom](solrandom/README.md) kernel driver and one-shot
seed helper ship in SSTrand. Install it before SSTlsolc. The runtime uses
/dev/urandom directly. No entropy daemon starts or is required. A caller
can explicitly configure an external EGD socket on systems lacking both
devices. Startup never uses this override. The libsolcompat-dev recipe
produces lsolca, a build-only archive excluded from publication.
