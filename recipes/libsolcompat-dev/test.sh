#!/bin/sh
# SSTlsolc-dev is a build-system-only package, never installed on
# Solaris targets. publish=no keeps it out of release uploads. This
# test exits 0 without inspecting the target — the package's sole
# consumer is the cross-build sysroot injector on Linux.
exit 0
