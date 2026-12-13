# solrandom (SSTrand) for Solaris 7 SPARC

SSTrand is a standalone package. It provides /dev/urandom and has no
runtime dependency on SSTsphw, PRNGD or libsolcompat. It does not implement
blocking /dev/random. Development builds are for qualification only.

## Physical SPARC

Install the verified package with pkgadd. To start immediately, run
`/etc/rc2.d/S25solrandom start` as root. The script also runs at boot.
An existing /dev/urandom owned by another provider is left alone.

The default one-shot helper runs Jitterentropy 3.7.0 with Solaris gethrtime,
oversampling 3, full health checks and no internal timer. It obtains 32
bytes before seeding. No manual seed is required. Use
`/opt/sst/sbin/solrandom-seed --check` to test the local jitter source
without changing kernel state. This check always tests the physical timer,
even on a guest configured to use the host.

A previously provisioned /etc/solrandom.seed is optional. If present it
must be a single-link, root-owned, private regular file of exactly 32 bytes.
The helper mixes it with fresh input and synchronizes its replacement
before writing to the driver. An invalid file prevents activation. A failed
collection never falls back to disk, process IDs, or the wall clock.

## QEMU sun4m

The emulated timer can fail Jitterentropy's resolution test. Use the host
source only on a trusted local host with serial B reserved exclusively for
SSTrand. Launch the foreground emulator through
`python3 solrandom_qemu.py qemu-system-sparc ...` with exactly one existing
`-serial` option for the console. The wrapper connects the second port via a
private socket pair and draws 32 fresh bytes from the host OS on each request.
Do not log, share, trace or redirect the entropy port.

In the guest, disable any other users of port B. Reserve both device names
for root and opt in before starting SSTrand. Do this only in the dedicated
VM, since it takes the port away from normal serial applications.

```sh
chown root /dev/cua/b /dev/term/b
chmod 600 /dev/cua/b /dev/term/b
(umask 077; : > /etc/solrandom.qemu)
/etc/rc2.d/S25solrandom start
```

The marker and both serial nodes must remain private to root. Remove the
marker to return to local jitter collection. The host channel depends on
exclusive access and a trusted launcher. It has no authentication over a
physical serial cable. Never enable this mode on a physical workstation.

## Operation

The seed minor is root-only. The kernel refuses unseeded opens with EAGAIN.
Each ChaCha20 block replaces the key with its first half and exposes only
the second half. The helper exits after seeding. To reseed explicitly,
run the start script again. A failed reseed leaves any prior live state
in place. A seeded driver refuses idle detach. The package removal script runs
`/opt/sst/sbin/solrandom-seed --stop` to erase state and allow detach.
An active reader makes this operation fail with EBUSY. Close all consumers
before removal. If an uninstall is interrupted after shutdown, restart the
service to restore output.
Cold boot cloned guests with a fresh entropy source before use. Restoring
live state can repeat output. Restart programs that cached another source.

Stop consumers and run `pkgrm SSTrand` to remove the package. Removal
preserves administrator-managed files. Retire any private seed separately.

## Verification

Use recipes/solrandom/build.sh with the pipeline common.sh and svr4pkg.py.
The recipe pins the Jitterentropy archive by SHA-256, builds its sampling
code at -O0 and links the boot helper against Solaris libc. The upstream
license is installed in /opt/sst/share/doc/SSTrand.

Run the following checks from the solrandom directory.

```sh
cc -O2 tests/test_random.c -o /tmp/test_random && /tmp/test_random
python3 -B tests/test_random_qemu.py
```

On Solaris, run recipes/solrandom/test.sh for the installed payload. Build
tests/test_random_device.c for SPARC and run it as root and an unprivileged
user after activation. It checks permissions, device identity and four
parallel readers with read sizes from 1 to 4097 bytes. These functional
checks cannot establish a numerical entropy bound or certify the generator.


In a disposable guest with no other consumers, run
`tests/test_random_lifecycle.sh` with the absolute path of the compiled
device test and a private empty directory on a persistent filesystem.
Reboot the guest, then repeat the command. The first pass explicitly stops
and reseeds the driver. The second checks automatic boot activation without
starting it by hand. Never use the lifecycle test on a production host.

## Original sst_random qualification on December 13, 2026

SSTrand 0.2.0 was built using GCC 15.3.0 for 32-bit SPARC and packaged
using pkg_staging and svr4pkg.py. The tested datastream SHA-256 was
`f5310a4ab9acc3800f1b6704421c71cfb36183fce4ed64ebd26c77956bc4ab90`.
No release was published.

- Physical SPARCstation 4, Solaris 7 Generic_106541-42. Verified transfer
  hashes, pkgadd, pkgchk, automatic first seed without a file (16.9 seconds),
  access as nobody, four concurrent readers before and after reseed,
  EBUSY on stop with an active reader, reseed (15.0 seconds), pkgrm and
  cleanup. Six repeated collector checks during development passed.
  A follow-up physical warm reboot via shutdown -i6 reached run level 3.
  Without manual restart, a seed file or VM mode, the driver passed the
  four-reader probe and pkgchk. Samples taken across reboot differed.
  After shutdown -i5 and physical power-on, Solaris reached run level 3
  at 15:51 CST. With no seed file, VM marker or manual service restart,
  pkgchk and the four-reader probe passed. The nobody account read four
  257-byte records. A new 32-byte sample differed from both earlier samples.
  The system log showed no filesystem errors during this boot. PRNGD
  remained enabled separately. These checks used the device directly.
- QEMU 11.1.4 SS-4, Solaris 7 Generic_106541-08. The local clock produced
  zero deltas and Jitterentropy reported ECOARSETIME. The explicitly
  configured host source passed two reboot cycles on disposable overlays.
  The checks covered a foreign link, insecure serial permissions, a malformed
  optional seed, unseeded opens, parallel reads as root and nobody, busy
  shutdown, stop, restart, boot-time activation and removal. Previously,
  seeding succeeded but idle unload erased the state before login.
- RFC 8439 and the 20-step OpenSSL comparison passed on macOS with ASan
  and UBSan and on the physical SPARCstation. The host socket test passed.
  No claim of FIPS certification or independent entropy validation is made.
