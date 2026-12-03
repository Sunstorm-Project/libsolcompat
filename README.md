# libsolcompat

libsolcompat helps C and C++ programs use newer Unix features on Solaris 7
for SPARC. It provides clocks, file and network functions, process creation,
and formatted output.

## Using the library

Build with the Sunstorm SDK headers and link with `-lsolcompat`. For programs
that use file sizes or offsets, rebuild with the matching SDK when updating
the library.

## Building and testing

On SPARC with the prepared SDK, GCC and GNU Make, run the following commands.

```sh
export CC=gcc CFLAGS="-std=gnu11 -O2 -mcpu=v7 -D__EXTENSIONS__"
gmake
gmake check test
```

To stage a package, run
`gmake install DESTDIR=/path/to/staging PREFIX=/opt/sst`.

[Cross-compiling and testing](docs/building.md) · [MIT license](LICENSE)
