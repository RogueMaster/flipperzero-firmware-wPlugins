#!/bin/sh
# Report how far the vendored files have drifted from upstream PSP2DC, and check
# that each deviation we deliberately made is still present.
#
#   tools/vendor-check.sh          report
#   tools/vendor-check.sh --fail   exit 1 on drift or a missing deviation (CI)
#
# vmu_core.* are expected to differ from upstream: it is the base for our
# patches, so a change there means upstream moved under them and every deviation
# listed below needs re-checking.
set -e
cd "$(dirname "$0")/.."

UPSTREAM=${UPSTREAM:-scratch/upstream}
[ -d "$UPSTREAM/psp/app" ] || { echo "run 'just upstream' first" >&2; exit 1; }

# Each deviation: a name, and a string that must still appear in our copy.
# Keep this in step with the notes in src/vmu_core.h.
check() {
    name=$1 file=$2 needle=$3
    if grep -qF -- "$needle" "src/$file"; then
        printf '  %-28s present\n' "$name"
    else
        printf '  %-28s MISSING from src/%s\n' "$name" "$file"
        FAIL=1
    fi
}

FAIL=0
printf '%-12s %-10s %s\n' FILE STATE DETAIL
for f in vmu_core.c vmu_core.h; do
    if diff -q "src/$f" "$UPSTREAM/psp/app/$f" >/dev/null 2>&1; then
        printf '%-12s %-10s %s\n' "$f" identical ""
    else
        n=$(diff "src/$f" "$UPSTREAM/psp/app/$f" | grep -cE '^[<>]' || true)
        printf '%-12s %-10s %s\n' "$f" modified "$n diff lines vs upstream"
    fi
done

echo
echo "upstream HEAD: $(cd "$UPSTREAM" && git rev-parse --short HEAD 2>/dev/null || echo unknown)"

# Name what upstream changed in the files we vendor. The line counts above say
# how far we are from upstream, which is always >0 for vmu_core.* because of our
# deviations; this says whether *upstream* has moved, which is the question that
# decides whether a patch needs re-checking.
printf '\nupstream changes in the vendored files:\n'
for f in vmu_core.c vmu_core.h; do
    up="$UPSTREAM/psp/app/$f"
    if [ ! -f "$up" ]; then
        printf '  %-12s not in upstream (renamed or removed?) \n' "$f"
    elif diff -q "src/$f" "$up" >/dev/null 2>&1; then
        printf '  %-12s unchanged upstream, matches ours\n' "$f"
    else
        # The hunk headers are enough to see which regions upstream touched.
        n=$(diff -u "src/$f" "$up" | grep -cE '^@@' || true)
        printf '  %-12s %s differing region(s) vs ours\n' "$f" "$n"
    fi
done
echo "deliberate deviations from upstream:"
check "trimmed flash"          vmu_core.c 'vmu_core_create_sized'
check "flash accessors"        vmu_core.c 'vmu_core_flash_mut'
check "flash_len"              vmu_core.c 'vmu_core_flash_len'
check "flash_dirty"            vmu_core.c 'vmu_core_flash_dirty'
check "vmu_core_halted"        vmu_core.c 'int vmu_core_halted'
check "wake_halted"            vmu_core.c 'static void wake_halted'
check "P3INT guard"            vmu_core.c 'p3int_armed'
check "one-shot wake latch"    vmu_core.c 'c->wake_pending = 1'
check "EXIT_EX named"          vmu_core.h 'VMU_BIOS_EXIT_EX'
check "EXIT_EX handled"        vmu_core.c 'case VMU_BIOS_EXIT_EX:'

if [ "${1:-}" = "--fail" ] && [ "$FAIL" -ne 0 ]; then
    echo
    echo "vendored files drifted, or a documented deviation went missing." >&2
    echo "Re-check src/vmu_core.h's deviation notes before adopting upstream." >&2
    exit 1
fi
