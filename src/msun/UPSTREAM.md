# SPARC binary128 math

These C implementations come from FreeBSD 14.3-RELEASE, commit
`8c9ce319fef765890ce518cab85d3a470b669849`. The directory layout preserves
the relative imports used by the trigonometric reduction code.

- `src/` and `ld128/` contain the selected files from FreeBSD `lib/msun`.
- `src/fpmath.h` comes from `lib/libc/include/fpmath.h`. The SPARC
  layout in `src/_fpmath.h` adapts `lib/libc/aarch64/_fpmath.h` for
  big-endian binary128 and a 32-bit C long.
- `ld128/tgamma128.[ch]` and `ARM-LICENSE` come from
  `contrib/arm-optimized-routines`. The upstream per-file notices apply.
- `src/math_private.h` supplies the Solaris integer types, byte-order
  constants and compiler annotations. The cosine kernel's local pi/4
  constant has internal linkage. The build exports the existing public math
  declarations and hides the polynomial tables and reduction routines.

[FreeBSD source at the imported revision](https://github.com/freebsd/freebsd-src/tree/8c9ce319fef765890ce518cab85d3a470b669849/lib/msun)

The SPARC port keeps the near-zero polynomial in `log1pl` at quad precision
when the residual of 1+x would lose significant bits. The small-argument
cutoffs in `erfl` and `erfcl` account for the 113-bit significand.
`tgammal` classifies binary128 values at their original width while
bootstrapping with an older SDK header.
