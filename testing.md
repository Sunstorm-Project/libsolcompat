# Solaris 7 SPARC testing

Use the matching Solaris 7 SDK and run the Makefile's compatibility checks with GNU Make.

```sh
make check compat-tests check-clock-sysroot SYSROOT="$SYSROOT"
```

Run the target checks on Solaris 7 with the staged library on the test program's library search path. The clock, offset ABI and random/filesystem checks use the paired `check-clock-sysroot`, `check-offset-abi` and `check-random-fs` build targets and the corresponding `test-*` targets.

On an emulated SPARCstation 4, installed GCC 15.3 compiled and ran C, the C++ exception test and the floating-point conversion test. OpenSSH 10.6p2 completed privilege-separated key exchange and accepted fresh public-key sessions after packaged service restarts.

The native stdio checks open a regular file and a memory stream with libc ahead of libsolcompat in the link command. The regular stream returns its descriptor and the memory stream reports EBADF. A gettext catalog was compiled and decoded with the same staged runtime on Solaris 7 SPARC in QEMU.

## SSTvfs ABI 3

Use a disposable 32-bit SunOS 5.7 sun4m guest with UFS on Generic_106541-08
or Generic_106541-42. Run `sh tests/check_sstvfs_kernel.sh` to test the
installer's kernel and installation-root restrictions.
Install SSTlsolc 1.0.4 first. The opt-in client must report ENOTSUP
before SSTvfs is installed. Install SSTvfs and run recipes/sstvfs/test.sh.
Build sstvfs/readtest.c twice against the installed SDK and library,
with _FILE_OFFSET_BITS=32 and 64 and both large-file feature macros.
Run each as an unprivileged account in a separate empty UFS directory.
The parent must be root-owned mode 0755 and contain a root-owned 0600 file
named private with the text protected. Verify its contents afterwards.

On QEMU SS4 both programs completed 64 iterations with a renamed parent,
matching inode and device, FD_CLOEXEC, rejection of live and dangling
symlinks, writable opens, hard links to regular files and symlinks, and
denial of read and truncate access to private. The original test_fs_at.c
passed for both widths without opting in. With the device held open,
preremove refused to unload it. Removal succeeded after close.

SSTvfs uses private SunOS interfaces. The target fassign takes a vnode
pointer by reference, calls the filesystem open routine and assigns
the resulting descriptor. Its allocation failure and open failure
paths leave the lookup reference with the caller. This implementation
limits existing-file operations to UFS and rejects special files. Recheck
that ownership contract against the matching kernel before enabling
other revisions. Refer to sstvfs/README.md for scope and limitations.

Python's os.link defaults to following the source symlink. ABI 2 refused
that flag, which stopped the upstream relative test while constructing its
fixture. ABI 3 adds a separate FOLLOW request for AT_SYMLINK_FOLLOW. A
zero-flag SSTvfs link must share the symlink inode, an explicit follow
must share the target inode, and following a dangling link must fail.
Both file-offset variants passed those checks on the packaged driver.


### Generic_106541-42 qualification

On a QEMU SPARCstation 4 with 7_Recommended, SSTvfs 1.0.0 rejected this
kernel. After reviewing fassign, we tested SSTvfs 1.0.1 with SSTlsolc
1.0.4 and SSTrsync 3.5.2. The client reported ENOTSUP before installation
and after removal. Both file-offset widths passed the unprivileged UFS
checks before and after reboot. A held control descriptor prevented
removal. Closing it allowed removal and reinstallation.

The packaged rsync local transfer test passed before and after reboot.
Upstream relative, links, delete, chmod, secure-relpath-validation and
symlink-ignore passed as nobody. Physical hardware remains untested.
