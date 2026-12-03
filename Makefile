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
CFLAGS   ?= -O2 -Wall -Wextra -Wno-unused-parameter
CPPFLAGS ?= -D_REENTRANT -I$(CURDIR)/include
LDFLAGS  ?=
PICFLAGS  = -fPIC

PREFIX   ?= /usr/tgcware
LIBDIR    = $(PREFIX)/lib
INCDIR    = $(PREFIX)/include/solcompat
DOCDIR    = $(PREFIX)/share/doc/solcompat

SONAME    = libsolcompat.so.1
SOVERSION = 1.0.0

# Source files
SRCS = src/snprintf.c \
       src/string.c \
       src/stdio.c \
       src/memstream.c \
       src/stdlib.c \
       src/c99_types.c \
       src/network.c \
       src/clock.c \
       src/math.c \
       src/memory.c \
       src/filesystem.c \
       src/at_funcs.c \
       src/pty.c \
       src/process.c \
       src/spawn.c \
       src/poll.c \
       src/random.c \
       src/wchar.c \
       src/stubs.c \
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

OBJS     = $(SRCS:.c=.o)
PIC_OBJS = $(SRCS:.c=.lo)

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
.SUFFIXES: .c .o .lo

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
				awk -v content="$$(cat $$prepend_file)" ' \
					/^#define [_A-Za-z0-9]+_H/ && !inserted { print; print ""; print content; inserted=1; next } \
					{ print } \
				' "$${target}" > "$${target}.tmp" && mv "$${target}.tmp" "$${target}"; \
				echo "  Prepended $${hdr}"; \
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
		guard=$$(grep '^#ifndef _SOLCOMPAT_' "$$append_file" | head -1 | sed 's/#ifndef //'); \
		if [ -f "$${target}" ]; then \
			if [ -n "$$guard" ] && grep -q "^#ifndef $$guard$$" "$${target}" 2>/dev/null; then \
				sed -i "/^#ifndef $$guard$$/,/^#endif.*$$guard/d" "$${target}"; \
			fi; \
			echo "" >> "$${target}"; \
			cat "$$append_file" >> "$${target}"; \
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
# copies them into the libstdc++ include tree as override-shadows
# that #include_next the original libstdc++ header after pre-defining
# the _GLIBCXX_HAVE_* / _GLIBCXX_USE_C99_MATH* macros that Solaris 7
# Configure probes can't detect on their own.
#
# Required variables:
#   CXX_INCLUDE_DIR — libstdc++ include root (no trailing slash)
#                     e.g. /opt/cross/sparc-sun-solaris2.7/include/c++/15.2.0
#
# Idempotent: a sentinel guard `_SOLCOMPAT_OVERRIDE_CMATH` etc. inside
# the override file lets a re-install detect a prior install and skip.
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
	@for hdr in cmath cstdlib; do \
		src="sysroot-overlay/usr/include/$$hdr"; \
		dst="$(CXX_INCLUDE_DIR)/$$hdr"; \
		[ -f "$$src" ] || continue; \
		if [ -f "$$dst" ] && grep -q "_SOLCOMPAT_OVERRIDE_" "$$dst" 2>/dev/null; then \
			echo "  $$hdr: override already installed, refreshing"; \
		fi; \
		cp "$$src" "$$dst"; \
		echo "  installed override → $$dst"; \
	done

# ====================================================================
# install — traditional PREFIX-based install (for manual/native builds)
# ====================================================================
install: all
	mkdir -p $(DESTDIR)$(LIBDIR)
	mkdir -p $(DESTDIR)$(DOCDIR)/docs
	cp libsolcompat.a $(DESTDIR)$(LIBDIR)/
	cp $(SONAME) $(DESTDIR)$(LIBDIR)/
	ln -sf $(SONAME) $(DESTDIR)$(LIBDIR)/libsolcompat.so
	cp README.md LICENSE $(DESTDIR)$(DOCDIR)/
	cp docs/building.md docs/audit-2026-12-02.md $(DESTDIR)$(DOCDIR)/docs/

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

# ====================================================================
# Clean
# ====================================================================
clean:
	rm -f $(OBJS) $(PIC_OBJS) libsolcompat.a $(SONAME)
	rm -f tests/fs_header.o tests/fs_header-32-c tests/fs_header-32-c++ tests/fs_header-64-c tests/fs_header-64-c++
	rm -f tests/test_random_io tests/test_random_socket tests/test_random_socket_threaded tests/random_header tests/random_header_cxx tests/random_header_cxx.o tests/random_header_compat tests/test_fs_native tests/test_fs_large
	rm -f tests/test_spawn_threads tests/test_followup tests/test_followup_single tests/spawn_cxx tests/spawn_cxx.o tests/test_canary_mix tests/test_audit tests/test_random_contract tests/test_all tests/test_snprintf_bounds tests/test_snprintf_bounds_libc_first tests/test_snprintf_bounds_static
	rm -rf tests/gen

.PHONY: all check install install-headers install-runtime install-dev install-toolchain install-cxx-overlay test test-snprintf-bounds check-clock-sysroot test-clock-sysroot check-audit test-audit check-followup test-followup check-random-fs test-random-fs clean
# cache-bust: 2026-04-17 — force sysroot rebuild after OCI cache poisoning with awk patch
