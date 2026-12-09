# Solaris 7 SPARC testing

Use the matching Solaris 7 SDK and run the Makefile's compatibility checks with GNU Make.

```sh
make check compat-tests check-clock-sysroot SYSROOT="$SYSROOT"
```

Run the target checks on Solaris 7 with the staged library on the test program's library search path. The clock, offset ABI and random/filesystem checks use the paired `check-clock-sysroot`, `check-offset-abi` and `check-random-fs` build targets and the corresponding `test-*` targets.

On an emulated SPARCstation 4, installed GCC 15.3 compiled and ran C, the C++ exception test and the floating-point conversion test. OpenSSH 10.6p2 completed privilege-separated key exchange and accepted fresh public-key sessions after packaged service restarts.
