# libsolcompat — POSIX Compatibility Library for Solaris 7
#
# Builds with GCC (cross or native). No GNU make extensions required,
# but GNU make is recommended (gmake on Solaris).
#
# Cross-compile:  make CC=sparc-sun-solaris2.7-gcc AR=sparc-sun-solaris2.7-ar
# Native:         make
#
# Install targets:
#   make install                     — traditional install to PREFIX
#   make install-native-headers NATIVE_INCLUDE_DIR= — fill native GCC header gaps (host Python3)
#   make install-headers SYSROOT=    — headers only (for bootstrap / fixincludes timing)
#   make install-runtime SYSROOT=    — libsolcompat.so.1 + symlinks (target runtime)
#   make install-dev     SYSROOT=    — libsolcompat.a + headers (build-system dev)
#   make install-toolchain SYSROOT=  — install-runtime + install-dev (fat sysroot)
#
# Linkage model: libsolcompat ships as a shared library (libsolcompat.so.1)
# on Solaris targets. The .so carries DT_NEEDED for libsocket/libnsl/libresolv/
# libm/libc, so consumers get transitive deps automatically. The .a is a
# bootstrap fallback for the toolchain build and for any static-link
# scenarios on the build system; it is NOT shipped to Solaris targets.

CC       ?= gcc
AR       ?= ar
RANLIB   ?= ranlib
NM       ?= nm
PYTHON   ?= python3
CFLAGS   ?= -O2 -Wall -Wextra -Wno-unused-parameter
CPPFLAGS ?= -D_REENTRANT -I$(CURDIR)/include
LDFLAGS  ?=
PICFLAGS  = -fPIC

PREFIX   ?= /opt/sst
LIBDIR    = $(PREFIX)/lib
INCDIR    = $(PREFIX)/include/solcompat
DOCDIR    = $(PREFIX)/share/doc/solcompat

SONAME    = libsolcompat.so.1
SOVERSION = 1.0.0

# Source files
SRCS = src/snprintf.c \
       src/getcwd.c \
       src/mntent.c \
       src/string.c \
       src/scandir.c \
       src/positioned_vector.c \
       src/stdio.c \
       src/memstream.c \
       src/strtofloat.c \
       src/stdlib.c \
       src/c99_types.c \
       src/network.c \
       src/socket_flags.c \
       src/clock.c \
       src/fmal.c \
       src/fmaf.c \
       src/fma.c \
       src/math.c \
       src/frexpl.c \
       src/memory.c \
       src/filesystem.c \
       src/at_funcs.c \
       src/file_space.c \
       src/pty.c \
       src/threads.c \
       src/process.c \
       src/spawn.c \
       src/poll.c \
       src/random.c \
       src/wchar.c \
       src/stubs.c src/locale.c src/multibyte.c \
       src/hwcap.c \
       src/xpg.c \
       src/getopt_long.c \
       src/ctype_compat.c \
       src/atomic_ops.c \
       src/fenv.c \
       src/cxa_atexit.c \
       src/error.c \
       src/dl_iterate_phdr.c \
       src/complex_math.c \
       src/ssp.c

MSUN_SRCS = src/msun/ld128/b_tgammal.c src/msun/ld128/e_lgammal_r.c \
            src/msun/ld128/e_powl.c src/msun/ld128/invtrig.c \
            src/msun/ld128/k_cosl.c src/msun/ld128/k_sinl.c \
            src/msun/ld128/k_tanl.c src/msun/ld128/s_erfl.c \
            src/msun/ld128/s_exp2l.c src/msun/ld128/s_expl.c \
            src/msun/ld128/s_logl.c src/msun/src/e_acoshl.c \
            src/msun/src/e_acosl.c src/msun/src/e_asinl.c \
            src/msun/src/e_atan2l.c src/msun/src/e_atanhl.c \
            src/msun/src/e_coshl.c src/msun/src/e_hypotl.c \
            src/msun/src/e_lgammal.c src/msun/src/e_sinhl.c \
            src/msun/src/k_rem_pio2.c src/msun/src/s_asinhl.c \
            src/msun/src/s_atanl.c src/msun/src/s_cbrtl.c \
            src/msun/src/s_cosl.c src/msun/src/s_sinl.c \
            src/msun/src/s_tanhl.c src/msun/src/s_tanl.c
SRCS += $(MSUN_SRCS)

OBJS     = $(SRCS:.c=.o) src/scandir64.o
PIC_OBJS = $(SRCS:.c=.lo) src/scandir64.lo

# ====================================================================
# Build targets — always produce both static and shared
# ====================================================================
all: libsolcompat.a $(SONAME)

libsolcompat.a: $(OBJS)
	$(AR) rcs $@ $(OBJS)

# Shared library with DT_NEEDED for Solaris 7 system libraries.
#
# -nodefaultlibs: suppress GCC's default LIB_SPEC (which would otherwise
# auto-append -lsolcompat, the library we're currently building).
# We explicitly list every library we need to record DT_NEEDED entries
# for so downstream consumers get transitive deps for free.
#
# -lgcc (static) only — NOT -lgcc_s. Cross-toolchains are typically built
# --disable-shared for libgcc, so libgcc_s.so.1 may not exist. libgcc.a
# carries PIC objects by default even with --disable-shared, so we can
# link it statically into the shared solcompat library.
#
# -lc must come after -lgcc because libc references some libgcc
# runtime symbols indirectly.
$(SONAME): $(PIC_OBJS)
	$(CC) -shared -Wl,-h,$(SONAME) -Wl,-z,notext -nodefaultlibs \
	      -o $@ $(PIC_OBJS) $(LDFLAGS) \
	      -lgcc -lc -lgcc -lrt -lsocket -lnsl -lresolv -lm -ldl

# Header/symbol consistency suite. Runs as part of the default build so
# CI picks it up automatically.
check: libsolcompat.a
	@CC="$(CC)" NM="$(NM)" \
	 CFLAGS="$(CFLAGS)" CPPFLAGS="$(CPPFLAGS)" \
	 LIB=libsolcompat.a \
	 sh tests/check_headers.sh

# Installed-header contract; SYSROOT must be a disposable target sysroot.
check-clock-sysroot: all
	CC="$(CC)" CXX="$(CXX)" NM="$(NM)" CFLAGS="$(CFLAGS)" \
	 SYSROOT="$(SYSROOT)" LIB="./$(SONAME)" sh tests/check_clock_sysroot.sh

# Run after check-clock-sysroot, on Solaris 7 (native or QEMU).
test-clock-sysroot: check-clock-sysroot
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH tests/gen/clock/clock-c
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH tests/gen/clock/clock-c++

# Focused edge contracts from the Solaris 7 audit. Compile separately from
# execution so cross builds can transfer binaries to a target guest.
check-audit: all
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-builtin -o tests/test_audit \
		tests/test_audit.c ./$(SONAME) -lrt
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_random_contract \
		tests/test_random_contract.c ./$(SONAME) -lsocket -lnsl
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror=shift-count-overflow -o tests/test_canary_mix \
		tests/test_canary_mix.c

test-audit: check-audit
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_audit
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_random_contract
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_canary_mix

# Second audit pass: spawn/attributes, float stepping and memory streams.
check-followup: all
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-builtin -o tests/test_followup \
		tests/test_followup.c ./$(SONAME) -lrt -lpthread
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-builtin -o tests/test_followup_single \
		tests/test_followup.c ./$(SONAME) -lrt
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_spawn_threads \
		tests/test_spawn_threads.c ./$(SONAME) -lpthread
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c++ -c tests/spawn_cxx.cc -o tests/spawn_cxx.o
	$(CC) $(CFLAGS) -o tests/spawn_cxx tests/spawn_cxx.o ./$(SONAME)

test-followup: check-followup
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_followup
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_followup_single
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/spawn_cxx
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_spawn_threads

# Random-provider protocol/error regressions and both filesystem ABIs.
# Compile against the freshly installed target headers (including include-fixed
# refresh), then run these binaries on Solaris 7.
check-random-fs: all
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_random_io tests/test_random_io.c ./$(SONAME) -lsocket -lnsl -lrt
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_random_socket tests/test_random_socket.c ./$(SONAME) -lsocket -lnsl -lrt
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_random_socket_threaded tests/test_random_socket.c ./$(SONAME) -lsocket -lnsl -lrt -lpthread
	$(CC) $(CPPFLAGS) $(CFLAGS) -Werror=implicit-function-declaration -o tests/random_header tests/random_header.c ./$(SONAME)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c++ -c tests/random_header.c -o tests/random_header_cxx.o
	$(CC) $(CFLAGS) -o tests/random_header_cxx tests/random_header_cxx.o ./$(SONAME)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DAUDIT_EXPLICIT_COMPAT -o tests/random_header_compat tests/random_header.c ./$(SONAME)
	$(CC) $(CPPFLAGS) $(CFLAGS) -U_FILE_OFFSET_BITS -D_FILE_OFFSET_BITS=32 -o tests/test_fs_native tests/test_fs_at.c ./$(SONAME)
	$(CC) $(CPPFLAGS) $(CFLAGS) -U_FILE_OFFSET_BITS -D_FILE_OFFSET_BITS=64 -o tests/test_fs_large tests/test_fs_at.c ./$(SONAME)
	@for bits in 32 64; do for lang in c c++; do \
		$(CC) $(CPPFLAGS) $(CFLAGS) -U_FILE_OFFSET_BITS -D_FILE_OFFSET_BITS=$$bits -x "$$lang" -c tests/fs_header.c -o tests/fs_header.o && \
		$(CC) $(CFLAGS) -o "tests/fs_header-$$bits-$$lang" tests/fs_header.o ./$(SONAME) || exit 1; \
	done; done

test-random-fs: check-random-fs
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_random_io
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_random_socket
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_random_socket_threaded
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/random_header
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/random_header_cxx
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/random_header_compat
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_fs_native
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_fs_large
	@for bits in 32 64; do for lang in c c++; do \
		LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH "./tests/fs_header-$$bits-$$lang" || exit 1; \
	done; done

# Compile rules
src/at_funcs.o src/at_funcs.lo: src/at_path.h sstvfs/sstvfs.h
.SUFFIXES: .c .o .lo

# Only the public math declarations have default visibility in this import.
$(MSUN_SRCS:.c=.o) $(MSUN_SRCS:.c=.lo): override CPPFLAGS += -Isrc/msun/src -Isrc/msun/ld128 -include src/msun/public.h
$(MSUN_SRCS:.c=.o) $(MSUN_SRCS:.c=.lo): override CFLAGS += -fno-builtin -ffp-contract=off -fvisibility=hidden
$(MSUN_SRCS:.c=.o) $(MSUN_SRCS:.c=.lo): $(wildcard src/msun/src/*.h src/msun/ld128/*.h) src/msun/public.h
src/msun/ld128/b_tgammal.o src/msun/ld128/b_tgammal.lo: src/msun/ld128/tgamma128.c

.c.o:
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

.c.lo:
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PICFLAGS) -c -o $@ $<

# math.o needs -fno-builtin for the entire TU.  math.c implements roughly
# 50 C99 math functions that are missing from Solaris 7 libm.  Every
# `float Xf(float x) { return (float)X((double)x); }` wrapper is a trap
# for GCC's builtin recognizer: GCC will see the idiom and fold it into
# a direct `Xf(x)` call — which tail-recurses forever because we ARE
# Xf's definition.  Observed in the wild: roundf at -O2 compiled to a
# bare `call roundf@plt` that loops forever under LD_PRELOAD ordering.
# Also covers the earlier fma/fmaf/fmal conflict with GCC 15's implicit
# inline declarations.


src/fma.o src/fma.lo src/fmaf.o src/fmaf.lo src/fmal.o src/fmal.lo: override CFLAGS += -ffp-contract=off -fno-builtin -frounding-math

src/strtofloat.o src/strtofloat.lo: override CFLAGS += -frounding-math -ffp-contract=off -fno-builtin

src/math.o: src/math.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-builtin -c -o $@ $<
src/math.lo: src/math.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PICFLAGS) -fno-builtin -c -o $@ $<

# complex_math.o hits the same builtin-fold trap: our cexp/cexpf bodies
# look like `expf(re)*cosf(im) + i*expf(re)*sinf(im)`, which GCC will
# collapse back into a cexp/cexpf call → self-recursion.
src/complex_math.o: src/complex_math.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-builtin -c -o $@ $<
src/complex_math.lo: src/complex_math.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PICFLAGS) -fno-builtin -c -o $@ $<

# atomic_ops.o: same builtin-fold trap, different idiom.  The five
# __sync_OP_and_fetch_4 wrappers are spelled
# `__sync_fetch_and_OP_4(p,v) <op> v` — exactly equivalent to a
# post-OP version, so GCC's __sync_* recognizer rewrites them back
# into a `call __sync_OP_and_fetch_4` libcall — which is *us*, hence
# infinite recursion.  Observed: wxSharedPtr refcount decrement
# spinning forever inside __sync_sub_and_fetch_4 on the wxApp::
# OnInitGui path (mushclient SPARC port, 2026-05-06).
src/atomic_ops.o: src/atomic_ops.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-builtin -c -o $@ $<
src/atomic_ops.lo: src/atomic_ops.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PICFLAGS) -fno-builtin -c -o $@ $<

# Generate source-authored forwarding wrappers only at GCC's private fixed-
# header root; no native vendor system header is modified or copied.
install-native-headers:
	@test -n "$(NATIVE_INCLUDE_DIR)" || { echo "NATIVE_INCLUDE_DIR is required" >&2; exit 1; }
	$(PYTHON) tools/materialize-native-headers.py "$(NATIVE_INCLUDE_DIR)"

# ====================================================================
# install-headers — patch sysroot to look GNU-standard
# ====================================================================
# Compiler-free; safe to run before a cross compiler exists (e.g.
# during toolchain bootstrap before GCC build so fixincludes captures
# the already-patched headers into include-fixed/).
#
# Three mechanisms:
#   1. sysroot-overlay/     — complete headers Solaris 7 lacks
#                             (stdint.h, fenv.h, spawn.h, getopt.h,
#                             endian.h, complex.h, stdbool.h, ...)
#   2. sysroot-prep/*.prepend — inserted after the first #define _XXX_H
#                               guard of an existing system header
#   3. sysroot-prep/*.append  — appended to existing system headers
#
# The sysroot contains NO references to solcompat/ in any header path.
# libsolcompat is a pure linking artifact — the sysroot IS the API.
install-headers:
	@ice="$(SYSROOT)/usr/openwin/include/X11/ICE/ICElib.h"; \
	if test -f "$$ice"; then $(PYTHON) tools/prepare-ice-header.py "$$ice"; fi
	@if test -f "$(SYSROOT)/usr/include/link.h"; then $(PYTHON) tools/prepare-link-header.py "$(SYSROOT)/usr/include/link.h"; fi
	@echo ""
	@echo "=== libsolcompat install-headers ==="
	@echo "  SYSROOT:     $(SYSROOT)"
	@echo ""
	@# --- Install sysroot-overlay (complete headers Solaris 7 lacks,
	@#     plus wholesale replacements like sys/int_types.h) ---
	@if [ -d sysroot-overlay ]; then \
		echo "Installing sysroot-overlay headers..."; \
		cp -r sysroot-overlay/* "$(SYSROOT)/"; \
		echo "  stdint.h, fenv.h, spawn.h, getopt.h, endian.h,"; \
		echo "  sys/int_types.h (fixed typedefs), etc."; \
	fi
	@# --- Patch sys/types.h: make longlong_t a real 'long long' always ---
	@# Solaris 7's sys/types.h gates the 'typedef long long longlong_t'
	@# on '__STDC__ - 0 == 0' (K&R-era compilers) and
	@# '!defined(__STRICT_ANSI__)'.  Both fail for modern C compilers
	@# in strict mode:
	@#   - gcc -std=c99 / -std=c11 sets __STDC__=1 AND __STRICT_ANSI__
	@#   - gcc -std=gnu99 sets __STDC__=1 but not __STRICT_ANSI__
	@#   - C++ compilers set __STDC__=1 (or undef it)
	@#
	@# When both gates fail, longlong_t becomes a union — which breaks
	@# off_t (= longlong_t with _FILE_OFFSET_BITS=64).  Any code that
	@# casts an integer to off_t (e.g. `(off_t)-1`, `(off_t)lseek(...)`)
	@# then fails with "cast to union type from type not present in
	@# union".
	@#
	@# GCC 15 unconditionally supports `long long` (C99 and C++11+),
	@# so the gate is obsolete.  Force-unconditional `long long`
	@# typedef by rewriting both gates to always evaluate true.
	@# IDEMPOTENT migration — handle FOUR pattern variants:
	@#   1. Raw Solaris 7:     #if __STDC__ - 0 == 0 && !defined(_NO_LONGLONG)
	@#   2. Raw Solaris 7 alt: #if  !defined(__STRICT_ANSI__) && !defined(_NO_LONGLONG)
	@#   3. Prior patch (C++): #if (defined(__cplusplus) || __STDC__ - 0 == 0) && !defined(_NO_LONGLONG)
	@#   4. Prior patch alt:   #if (defined(__cplusplus) || !defined(__STRICT_ANSI__)) && !defined(_NO_LONGLONG)
	@# All rewrite to the unconditional: #if !defined(_NO_LONGLONG)
	@# This handles persistent sysroot mounts that have accumulated
	@# prior patches across runs.
	@for longlong_header in \
	    "$(SYSROOT)/usr/include/sys/types.h" \
	    "$(SYSROOT)/usr/include/stdio.h"; do \
		[ -f "$$longlong_header" ] || continue; \
		awk '/^#if __STDC__ - 0 == 0 && !defined\(_NO_LONGLONG\)$$/ { \
		        print "/* _SOLCOMPAT_LONGLONG_CXX */"; \
		        print "#if !defined(_NO_LONGLONG)"; \
		        next; \
		     } \
		     /^#if  !defined\(__STRICT_ANSI__\) && !defined\(_NO_LONGLONG\)$$/ { \
		        print "/* _SOLCOMPAT_LONGLONG_CXX */"; \
		        print "#if !defined(_NO_LONGLONG)"; \
		        next; \
		     } \
		     /^#if \(defined\(__cplusplus\) \|\| __STDC__ - 0 == 0\) && !defined\(_NO_LONGLONG\)$$/ { \
		        print "#if !defined(_NO_LONGLONG)"; \
		        next; \
		     } \
		     /^#if \(defined\(__cplusplus\) \|\| !defined\(__STRICT_ANSI__\)\) && !defined\(_NO_LONGLONG\)$$/ { \
		        print "#if !defined(_NO_LONGLONG)"; \
		        next; \
		     } \
		     { print }' "$$longlong_header" > "$$longlong_header.tmp" && \
		mv "$$longlong_header.tmp" "$$longlong_header"; \
		if ! grep -q '^#if !defined(_NO_LONGLONG)$$' "$$longlong_header"; then \
			echo "FATAL: longlong_t unconditional form not present in $$longlong_header after awk" >&2; \
			grep -n '_NO_LONGLONG\|__STDC__\|__STRICT_ANSI__' "$$longlong_header" | head -10 >&2; \
			exit 1; \
		fi; \
		echo "  $$longlong_header longlong_t unconditional (always long long)" >&2; \
	done
	@# Path resolution rule for sysroot-prep entries:
	@#   If the relative path under sysroot-prep starts with "usr/" or
	@#   "opt/" we treat it as absolute-from-SYSROOT (so X11/openwin and
	@#   future SST-prefix headers can be patched directly). Otherwise
	@#   the entry is anchored at $(SYSROOT)/usr/include/<rel> for
	@#   backwards compatibility with the existing sys/socket.h, etc.
	@# --- Prepend content to existing headers (between guard and body) ---
	@for prepend_file in $$(find include/sysroot-prep -name '*.prepend' -type f 2>/dev/null); do \
		rel="$${prepend_file#include/sysroot-prep/}"; \
		hdr="$${rel%.prepend}"; \
		case "$${hdr}" in \
			usr/*|opt/*) target="$(SYSROOT)/$${hdr}" ;; \
			*)           target="$(SYSROOT)/usr/include/$${hdr}" ;; \
		esac; \
		guard=$$(grep '^#ifndef _SOLCOMPAT_' "$$prepend_file" | head -1 | sed 's/#ifndef //' || true); \
		if [ -f "$${target}" ]; then \
			if [ -n "$$guard" ] && grep -q "$$guard" "$${target}" 2>/dev/null; then \
				: ; \
			else \
				if awk -v source="$$prepend_file" ' \
					BEGIN { while ((getline line < source) > 0) content=content line "\n"; close(source) } \
					/^[[:space:]]*#[[:space:]]*define[[:space:]]+[_A-Za-z0-9]+_H([[:space:]]|$$)/ && !inserted { print; print ""; print content; inserted=1; next } \
					{ print } \
					END { if (!inserted) exit 1 } \
				' "$${target}" > "$${target}.tmp"; then \
					mv "$${target}.tmp" "$${target}"; \
					echo "  Prepended $${hdr}"; \
				else \
					rm -f "$${target}.tmp"; \
					echo "ERROR: cannot locate include guard for $${target}" >&2; exit 1; \
				fi; \
			fi; \
		fi; \
	done
	@# --- Append declarations to existing sysroot headers ---
	@# If the target already contains our guard, strip the existing
	@# _SOLCOMPAT_*_APPEND block first so newer .append content
	@# (added macros / declarations) replaces the old block in place.
	@# A plain guard-present skip leaves stale content forever: any
	@# SYSROOT_ORIG that was patched by an earlier install-headers run
	@# would permanently shadow .append updates, so libsolcompat bumps
	@# would silently no-op at sysroot-build time.
	@echo "Patching sysroot headers with POSIX/C99 declarations..."
	@for append_file in $$(find include/sysroot-prep -name '*.append' -type f); do \
		rel="$${append_file#include/sysroot-prep/}"; \
		hdr="$${rel%.append}"; \
		case "$${hdr}" in \
			usr/*|opt/*) target="$(SYSROOT)/$${hdr}" ;; \
			*)           target="$(SYSROOT)/usr/include/$${hdr}" ;; \
		esac; \
		if [ -f "$${target}" ]; then \
			tmp=$$(mktemp "$${target}.XXXXXX") || exit 1; \
			if cp -p "$${target}" "$$tmp" && \
			   awk -f tools/refresh-append.awk "$$append_file" "$${target}" > "$$tmp" && \
			   mv -f "$$tmp" "$${target}"; then :; else \
				rm -f "$$tmp"; echo "ERROR: cannot refresh $${target}" >&2; exit 1; \
			fi; \
			echo "  Patched $${hdr}"; \
		else \
			mkdir -p "$$(dirname "$${target}")"; \
			cat "$$append_file" > "$${target}"; \
			echo "  Created $${hdr}"; \
		fi; \
	done

# ====================================================================
# install-runtime — shared library only (what ships to Solaris target)
# ====================================================================
install-runtime: $(SONAME)
	@echo ""
	@echo "=== libsolcompat install-runtime ==="
	@echo "  SYSROOT: $(SYSROOT)"
	mkdir -p "$(SYSROOT)/usr/lib"
	cp $(SONAME) "$(SYSROOT)/usr/lib/$(SONAME)"
	ln -sf $(SONAME) "$(SYSROOT)/usr/lib/libsolcompat.so"
	@echo "  $(SONAME) + libsolcompat.so symlink"

# ====================================================================
# install-dev — static archive + patched headers (build-system only)
# ====================================================================
install-dev: libsolcompat.a install-headers
	@echo ""
	@echo "=== libsolcompat install-dev ==="
	@echo "  SYSROOT: $(SYSROOT)"
	mkdir -p "$(SYSROOT)/usr/lib"
	cp libsolcompat.a "$(SYSROOT)/usr/lib/libsolcompat.a"
	@echo "  libsolcompat.a installed"

# ====================================================================
# install-toolchain — convenience: runtime + dev (fat sysroot)
# ====================================================================
# Used during toolchain bootstrap to populate the cross-build sysroot
# with everything needed to compile AND link downstream packages.
install-toolchain: install-runtime install-dev

# ====================================================================
# install-cxx-overlay — install libsolcompat's C++ shadow headers
# (cmath, cstdlib, ...) INTO the libstdc++ include tree so they
# shadow the libstdc++-shipped versions.
# ====================================================================
# C++ standard headers like <cmath> are searched in the libstdc++
# install tree (e.g. ${CROSS_PREFIX}/${TARGET}/include/c++/${GCC_VER}/)
# BEFORE the sysroot's /usr/include — so the libsolcompat overrides
# at sysroot-overlay/usr/include/cmath, cstdlib never get consulted
# under their default `make install-headers` placement.  This target
# retains the original headers under .solcompat-upstream, then installs
# wrappers with explicit relative includes after pre-defining
# the _GLIBCXX_HAVE_* / _GLIBCXX_USE_C99_MATH* macros that Solaris 7
# Configure probes can't detect on their own.
#
# Required variables:
#   CXX_INCLUDE_DIR — libstdc++ include root (no trailing slash)
#                     e.g. /opt/cross/sparc-sun-solaris2.7/include/c++/15.2.0
#
# Generated build-header symlinks require CXX_SOURCE_ROOT; their source
# bytes are retained without writing through the symlink.
# Idempotent refresh preserves the original header bytes. An old wrapper
# without a retained original is rejected and requires a fresh compiler install.
install-cxx-overlay:
	@echo ""
	@echo "=== libsolcompat install-cxx-overlay ==="
	@echo "  CXX_INCLUDE_DIR: $(CXX_INCLUDE_DIR)"
	@if [ -z "$(CXX_INCLUDE_DIR)" ]; then \
		echo "ERROR: CXX_INCLUDE_DIR not set"; exit 1; \
	fi
	@if [ ! -d "$(CXX_INCLUDE_DIR)" ]; then \
		echo "ERROR: $(CXX_INCLUDE_DIR) does not exist"; exit 1; \
	fi
	$(PYTHON) tools/materialize-cxx-overlays.py sysroot-overlay/usr/include "$(CXX_INCLUDE_DIR)" --upstream-source-root "$(CXX_SOURCE_ROOT)"

# ====================================================================
# install — traditional PREFIX-based install (for manual/native builds)
# ====================================================================
install: all
	mkdir -p $(DESTDIR)$(LIBDIR)
	mkdir -p $(DESTDIR)$(DOCDIR)/docs
	cp libsolcompat.a $(DESTDIR)$(LIBDIR)/
	cp $(SONAME) $(DESTDIR)$(LIBDIR)/
	ln -sf $(SONAME) $(DESTDIR)$(LIBDIR)/libsolcompat.so
	cp README.md LICENSE MATH-NOTICES $(DESTDIR)$(DOCDIR)/
	cp docs/building.md docs/qualification.md docs/qualification-exports.md $(DESTDIR)$(DOCDIR)/docs/

# ====================================================================
# Tests (run on Solaris target or under QEMU)
# ====================================================================
# Links against libsolcompat.a with explicit transitive deps because
# test_all is invoked from the build dir where no libsolcompat.so
# symlink exists; this exercises the static archive path.
test: all
	cd tests && $(CC) $(CPPFLAGS) $(CFLAGS) -D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE=1 \
		-o test_all test_all.c \
		-L$(CURDIR) -lsolcompat -lrt -lsocket -lnsl -lresolv -lm -ldl && ./test_all

# Shared-library regression, including a libc-first dependency order.
test-snprintf-bounds: all
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_snprintf_bounds \
		tests/test_snprintf_bounds.c ./$(SONAME) -ldl
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_snprintf_bounds
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_snprintf_bounds_libc_first \
		tests/test_snprintf_bounds.c -lc ./$(SONAME) -ldl
	LD_LIBRARY_PATH=$(CURDIR):$$LD_LIBRARY_PATH ./tests/test_snprintf_bounds_libc_first
	$(CC) $(CPPFLAGS) $(CFLAGS) -o tests/test_snprintf_bounds_static \
		tests/test_snprintf_bounds.c ./libsolcompat.a -lrt -lsocket -lnsl -lresolv -lm -ldl
	./tests/test_snprintf_bounds_static

# Build with the prepared Solaris SDK; execute only on a Solaris target.
COMPAT_TESTS = $(addprefix tests/test_,printf_compat mntent_compat mnttab_native \
    long_double strtofloat quad_math quad_transcendentals quiet_math gamma snprintf_bounds dl_iterate_phdr timestamps getcwd_compat \
    locale_objects locale_calendar locale_multibyte single_byte_locales locale_collation locale_ctype locale_classification locale_printf locale_numbers wide_locale_numbers memstream_updates memstream_capacity memstream_unbuffered memstream_locks memstream_publication vector_atomic vector_cancel random_cancel socket_flags socket_flag_failures spawn_actions spawn_fork1 spawn_ids at_flags fstatat_layout \
    pipe_flags execvpe_env clock_thread_cpu wait_signals clock_deadline timegm_utc semaphore_deadline exec_credentials \
    fenv_traps fma fmal scalblnl neighbors math_classify inet_text interfaces nameinfo addrinfo fdopendir scandir_layout file_space issue8_io relative_nodes wide_strings c11_threads timed_locks dirfd_ops)

LOCALE_CXX_TESTS = tests/test_locale_calendar_cxx tests/test_locale_multibyte_cxx tests/test_locale_collation_cxx tests/test_locale_classification_cxx tests/test_locale_numbers_cxx tests/test_wide_locale_numbers_cxx
DIVISION_TESTS = tests/test_lldiv_c11 tests/test_lldiv_gnu11 tests/test_lldiv_cxx17 tests/test_lldiv_gnuxx17
COMPAT_TESTS += $(LOCALE_CXX_TESTS) $(DIVISION_TESTS)

compat-tests: $(COMPAT_TESTS)
$(filter-out tests/test_exec_credentials $(LOCALE_CXX_TESTS) $(DIVISION_TESTS),$(COMPAT_TESTS)): %: %.c $(SONAME)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-builtin -Isysroot-overlay/usr/include \
	    -o $@ $< $(CURDIR)/$(SONAME) -lm -ldl $(TEST_LIBS)

$(LOCALE_CXX_TESTS): tests/test_%_cxx: tests/test_%.c $(SONAME)
	$(CXX) $(CPPFLAGS) $(CFLAGS) -fno-builtin -x c++ -c $< -o $@.o
	$(CC) $(CFLAGS) $@.o ./$(SONAME) $(TEST_LIBS) -o $@

tests/test_lldiv_c11 tests/test_lldiv_gnu11: tests/test_lldiv_%: tests/test_lldiv.c $(SONAME)
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=$* -fno-builtin $< ./$(SONAME) -o $@

tests/test_lldiv_cxx17 tests/test_lldiv_gnuxx17: tests/test_lldiv_%: tests/test_lldiv.c $(SONAME)
	$(CXX) $(CPPFLAGS) $(CFLAGS) -std=$(subst xx,++,$*) -fno-builtin -x c++ -c $< -o $@.o
	$(CC) $(CFLAGS) $@.o ./$(SONAME) -o $@

# A protected exec ignores a private LD_LIBRARY_PATH. Link the candidate archive.
tests/test_exec_credentials: tests/test_exec_credentials.c libsolcompat.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isysroot-overlay/usr/include -nodefaultlibs -o $@ $< ./libsolcompat.a -lgcc -lc -lgcc -lrt -lsocket -lnsl -lresolv -lm -ldl

tests/test_interfaces tests/test_socket_flags: TEST_LIBS = -lsocket -lnsl
tests/test_random_cancel: TEST_LIBS = -lpthread -lsocket -lnsl
tests/test_random_cancel: src/random.c
tests/test_memstream_locks: src/memstream.c
tests/test_locale_multibyte tests/test_locale_multibyte_cxx: TEST_LIBS = -lpthread
tests/test_locale_objects tests/test_memstream_locks tests/test_vector_cancel: TEST_LIBS = -lpthread
tests/test_spawn_fork1 tests/test_clock_thread_cpu: TEST_LIBS = -lthread
tests/test_spawn_actions: TEST_LIBS = -lpthread -lrt -Wl,-z,origin -Wl,-R,'$$ORIGIN/..'
tests/test_dirfd_ops tests/test_timed_locks tests/test_c11_threads: TEST_LIBS = -lpthread -lrt
tests/test_clock_deadline tests/test_semaphore_deadline: TEST_LIBS = -lrt
tests/test_socket_flag_failures: src/socket_flags.c

test-compat: compat-tests
	@for test in $(COMPAT_TESTS); do \
	    LD_LIBRARY_PATH="$(CURDIR)" ./$$test || exit $$?; \
	done

# ====================================================================
# Clean
# ====================================================================
clean:
	rm -f $(COMPAT_TESTS) $(addsuffix .o,$(LOCALE_CXX_TESTS) $(filter %xx17,$(DIVISION_TESTS)))
	rm -f $(OBJS) $(PIC_OBJS) libsolcompat.a $(SONAME)
	rm -f tests/fs_header.o tests/fs_header-32-c tests/fs_header-32-c++ tests/fs_header-64-c tests/fs_header-64-c++
	rm -f tests/test_random_io tests/test_random_socket tests/test_random_socket_threaded tests/random_header tests/random_header_cxx tests/random_header_cxx.o tests/random_header_compat tests/test_fs_native tests/test_fs_large
	rm -f tests/test_spawn_threads tests/test_followup tests/test_followup_single tests/spawn_cxx tests/spawn_cxx.o tests/test_canary_mix tests/test_audit tests/test_random_contract tests/test_all tests/test_snprintf_bounds tests/test_snprintf_bounds_libc_first tests/test_snprintf_bounds_static
	rm -rf tests/gen

.PHONY: all check install install-headers install-runtime install-dev install-toolchain install-cxx-overlay test test-snprintf-bounds check-clock-sysroot test-clock-sysroot check-audit test-audit check-followup test-followup check-random-fs test-random-fs clean
# cache-bust: 2026-04-17 — force sysroot rebuild after OCI cache poisoning with awk patch

.PHONY: check-offset-abi test-offset-abi
check-offset-abi: all
	mkdir -p tests/gen/offset
	set -e; for bits in 32 64; do \
	  for name in positioned_vector scandir_abi space_consumer memstream_seek; do \
	    $(CC) $(CPPFLAGS) $(CFLAGS) -Werror=implicit-function-declaration -U_FILE_OFFSET_BITS -D_FILE_OFFSET_BITS=$$bits tests/test_$$name.c ./$(SONAME) $(LDFLAGS) -o tests/gen/offset/$$name-$$bits; \
	    $(CXX) $(CPPFLAGS) $(CFLAGS) -U_FILE_OFFSET_BITS -D_FILE_OFFSET_BITS=$$bits -x c++ -c tests/test_$$name.c -o tests/gen/offset/$$name-$$bits.o; \
	    $(CC) $(CFLAGS) tests/gen/offset/$$name-$$bits.o ./libsolcompat.a $(LDFLAGS) -ldl -o tests/gen/offset/$$name-$$bits-cxx; \
	  done; \
	done

test-offset-abi: check-offset-abi
	set -e; for bits in 32 64; do \
	  for name in positioned_vector scandir_abi space_consumer memstream_seek; do \
	    LD_LIBRARY_PATH=. tests/gen/offset/$$name-$$bits; \
	    LD_LIBRARY_PATH=. tests/gen/offset/$$name-$$bits-cxx; \
	  done; \
	done

src/scandir64.o: src/scandir.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -DSOLCOMPAT_SCANDIR64 -c -o $@ $<

src/scandir64.lo: src/scandir.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PICFLAGS) -DSOLCOMPAT_SCANDIR64 -c -o $@ $<

test-mman-linkage:
	$(PYTHON) tests/test_mman_cpp_linkage.py

.PHONY: compat-tests test-compat install-native-headers test-mman-linkage

src/locale.o src/locale.lo src/multibyte.o src/multibyte.lo src/ctype_compat.o src/ctype_compat.lo: src/locale_impl.h

src/multibyte.o src/multibyte.lo: src/single_byte_codesets.h
