# Replace the compatibility block while preserving the surrounding header.
# Inputs are a guarded fragment followed by the installed header.
function directive(line) {
    if (line !~ /^[[:space:]]*#/) return ""
    sub(/^[[:space:]]*#[[:space:]]*/, "", line)
    sub(/[^a-zA-Z_].*$/, "", line)
    return line
}
FILENAME == ARGV[1] {
    lines[++count] = $0
    if (!first && $0 ~ /^#ifndef _SOLCOMPAT_/) {
        guard = $2
        first = count
    }
    if (first) {
        cmd = directive($0)
        if (cmd == "if" || cmd == "ifdef" || cmd == "ifndef") ++new_depth
        if (cmd == "endif" && --new_depth < 0) invalid = 1
    }
    next
}
{
    if (!depth && first && $0 ~ ("^[[:space:]]*#[[:space:]]*ifndef[[:space:]]+" guard "([[:space:]]|$)")) {
        if (!found++) {
            for (i = first; i <= count; ++i) print lines[i]
        }
        depth = 1
        next
    }
    if (depth) {
        cmd = directive($0)
        if (cmd == "if" || cmd == "ifdef" || cmd == "ifndef") ++depth
        if (cmd == "endif") --depth
        next
    }
    if (guard == "_SOLCOMPAT_STDLIB_H_APPEND") {
        if ($0 == "#define _SOLCOMPAT_NATIVE_LLDIV_T 1") next
        if ($0 ~ /^[[:space:]]*}[[:space:]]*lldiv_t[[:space:]]*;/) {
            print
            print "#define _SOLCOMPAT_NATIVE_LLDIV_T 1"
            next
        }
    }
    print
}
END {
    if (depth || new_depth || invalid || !first) exit 1
    if (!found) {
        print ""
        for (i = 1; i <= count; ++i) print lines[i]
    }
}
