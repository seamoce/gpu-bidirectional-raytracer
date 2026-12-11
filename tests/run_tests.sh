#!/bin/bash
# Repository sanity checks (layout, header guards, scene files, Makefile).
# The behavioural tests are the unit tests: `make test`.
set -u
cd "$(dirname "$0")/.."

PASS=0
FAIL=0
pass() { echo "  ✓ $1"; PASS=$((PASS + 1)); }
fail() { echo "  ✗ $1"; FAIL=$((FAIL + 1)); }

echo "Layout"
for dir in src/kernel src/host src/backends/cpu src/backends/metal src/backends/cuda \
           src/apps/cli src/apps/macos src/apps/cuda src/apps/common tests/unit assets/scenes; do
    [ -d "$dir" ] && pass "$dir/" || fail "$dir/ missing"
done

echo "Every module has a unit test file"
for f in src/kernel/rt_*.h src/host/*.c src/backends/cpu/*.c; do
    module=$(basename "${f%.*}")
    case "$module" in rt_platform | rt_kernel) continue ;; esac
    [ -f "tests/unit/test_${module}.c" ] && pass "$module" || fail "$module has no tests/unit/test_${module}.c"
done

echo "Header guards"
for f in $(find src tests -name '*.h' -o -name '*.cuh'); do
    guard=$(grep -m1 -E '^#ifndef [A-Z0-9_]+_(H|CUH)$' "$f" | awk '{print $2}')
    if [ -n "$guard" ] && grep -qE "^#define $guard\$" "$f" && tail -3 "$f" | grep -q '^#endif'; then
        pass "$f"
    elif grep -q '^#import' "$f"; then
        pass "$f (Objective-C, #import)"
    else
        fail "$f has no proper include guard"
    fi
done

echo "Scene files"
for f in assets/scenes/*.scn; do
    if grep -q '^camera ' "$f" && grep -q '^size ' "$f" && grep -qE '^(sphere|quad) ' "$f"; then
        pass "$f"
    else
        fail "$f is not a valid scene"
    fi
done

echo "Includes"
if grep -rnE '#include "(/|\.\./)' src tests >/dev/null; then
    fail "absolute or ../ include paths found"
else
    pass "includes are relative to src/"
fi

echo "Makefile targets"
for target in all cpu metal cuda test clean; do
    grep -qE "^${target}:" Makefile && pass "$target" || fail "missing target $target"
done

echo
echo "Passed: $PASS  Failed: $FAIL"
[ "$FAIL" -eq 0 ]
