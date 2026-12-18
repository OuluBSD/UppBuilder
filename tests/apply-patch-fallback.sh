#!/usr/bin/env bash
# Regression check for the patch application fallback in Bridge.cpp.
#
# A patch that git apply rejects must not be reported as applied when the
# native applier cannot cleanly apply it. --apply-patches must exit non-zero.
#
# Usage:
#   tests/apply-patch-fallback.sh [path/to/uppbuilder]
#
# Cases:
#   1. fixtures/GLDraw-rejected.patch (git apply rejects it on a CRLF header)
#      expect: non-zero exit from --apply-patches, "Failed to apply patch" logged
#   2. fixtures/GLDraw-crlf.patch (CRLF-aware, git apply accepts it)
#      expect: exit 0
#
# Exit codes: 0 all cases behave as expected; 1 a case did not; 2 setup error.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
UPPB=${1:-$HERE/../uppbuilder}
FIX="$HERE/fixtures"

[ -x "$UPPB" ] || { echo "uppbuilder not executable: $UPPB" >&2; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git not found" >&2; exit 2; }

WORK=$(mktemp -d "${TMPDIR:-/tmp}/uppbuilder-patch-test.XXXXXX")
trap 'rm -rf "$WORK"' EXIT

# Build a throwaway upstream (uppsrc/GLDraw/GLDraw.h with CRLF endings) and a
# throwaway repo root holding patches/, so nothing touches ~/upp or BazaarCore.
make_tree() {
	local dir=$1 patch=$2
	mkdir -p "$dir/upp/uppsrc/GLDraw" "$dir/repo/patches"
	cp "$FIX/GLDraw.h.crlf" "$dir/upp/uppsrc/GLDraw/GLDraw.h"
	cp "$patch" "$dir/repo/patches/GLDraw.patch"
}

# Run --apply-patches in the throwaway repo. Prints the log path via $2.
run_apply() {
	local dir=$1 log=$2
	( cd "$dir/repo" && "$UPPB" --bazaarcore "$dir/repo" --upstream "$dir/upp/uppsrc" --apply-patches -v ) >"$log" 2>&1
}

FAILS=0

check_case() {
	local name=$1 patch=$2 want=$3
	local dir="$WORK/$name"
	local log="$WORK/$name.log"
	make_tree "$dir" "$patch"
	local rc=0
	run_apply "$dir" "$log" || rc=$?

	echo "== $name: exit=$rc (want $want)"
	grep -E 'Successfully applied|Failed to apply patch|Native patch' "$log" | sed 's/^/   /' || true

	if [ "$want" = "nonzero" ]; then
		if [ "$rc" -eq 0 ]; then
			echo "   FAIL: rejected patch was accepted (exit 0)"
			FAILS=$((FAILS + 1))
		else
			echo "   PASS"
		fi
	else
		if [ "$rc" -ne 0 ]; then
			echo "   FAIL: clean patch was rejected (exit $rc)"
			FAILS=$((FAILS + 1))
		else
			echo "   PASS"
		fi
	fi
}

check_case rejected "$FIX/GLDraw-rejected.patch" nonzero
check_case crlf "$FIX/GLDraw-crlf.patch" zero

if [ "$FAILS" -ne 0 ]; then
	echo "apply-patch-fallback: $FAILS case(s) failed"
	exit 1
fi
echo "apply-patch-fallback: all cases passed"
exit 0
