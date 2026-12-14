# SSTvfs engineering build

Separate Solaris 7 SPARC pseudo-device. Test only on disposable overlays.
Device protocol 3 supports no-follow opens on existing UFS regular files
and directories and UFS linkat with either zero or AT_SYMLINK_FOLLOW. It obtains current caller
credentials for every request. No checks made via the diagnostic type
query are used to authorize opens. The kernel takes a single lookup
reference and transfers that reference to the descriptor on success.
Other filesystems, special files, swap files and mandatory-lock files
are outside this initial contract. Requires matching private kernel ABI.
No generic O_NOFOLLOW flag may be passed to Solaris open.

The opt-in sst_vfs.h redirects open, open64 and linkat. Its openat and
openat64 wrappers consume the private bit. Legacy entry points reject it.
Exclusive creation uses the Solaris O_EXCL guarantee, independently of
the UFS-only existing-file path. No second pathname lookup is used for
truncation. FD_CLOEXEC is set with fcntl after opening and is not atomic
with a concurrent fork. Keep legacy applications on their original API.
