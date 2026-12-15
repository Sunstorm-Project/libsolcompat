#!/bin/sh
# Test only the admission check, stopping before any driver management.
set -eu
cd "$(dirname "$0")/.."
gate=$(sed '/^if test "${UPDATE:-no}"/,$d' recipes/sstvfs/preinstall)
case "$gate" in *rem_drv*|*modunload*) exit 1;; esac
uname() {
    case "$1" in
        -s) echo SunOS ;;
        -r) echo 5.7 ;;
        -m) echo "$machine" ;;
        -v) echo "$revision" ;;
    esac
}
isainfo() { echo "$arch"; }
check() {
    revision=$1 machine=$2 arch=$3 PKG_INSTALL_ROOT=$4
    if (eval "$gate") 2>/dev/null; then result=allow; else result=deny; fi
    test "$result" = "$5" || { echo "unexpected $result for $*" >&2; exit 1; }
}
check Generic_106541-08 sun4m sparc / allow
check Generic_106541-42 sun4m sparc / allow
check Generic_106541-41 sun4m sparc / deny
check Generic_106541-43 sun4m sparc / deny
check Generic_106541-42 sun4u sparc / deny
check Generic_106541-42 sun4m sparcv9 / deny
check Generic_106541-42 sun4m sparc /alt deny
