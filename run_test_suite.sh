#!/bin/bash
# ============================================================================
# VisualGasic Automated Test Suite Runner
# ============================================================================
# Runs all test_*.vg files in test_proj/test_suite/ headlessly.
# Each .vg file must print "PASS: <name>" or "FAIL: <name>: <reason>" lines.
# Usage: ./run_test_suite.sh [filter]
#   filter: optional glob pattern to match test filenames (e.g. "test_array*")
#           filtered runs execute only matching VG fixtures
#   --vg-only: skip GDScript + Narcea golden phases (set automatically when
#              VG_TEST_SUITE_VG_ONLY=1, as in CI)
# Env:
#   GODOT — path to Godot binary (auto-detected if unset)
#   VG_TEST_SUITE_VG_ONLY=1 — same as --vg-only
#   VG_TEST_SUITE_ARGS_PATH=1 — pass each fixture as cmdline arg after --;
#     do not write test_proj/current_test.txt (safe concurrent use)
# ============================================================================

set -euo pipefail

TEST_DIR="test_proj/test_suite"
RUNNER="run_suite.gd"
TIMEOUT_SECS=20
FILTER="test_*.vg"
VG_ONLY=0
FILTERED_RUN=0
# Data-only fixtures, debugger traces, and imported helpers have dedicated
# harnesses and are not standalone runtime tests.
SKIP_FILES=(
    test_sprite_data_resolver.vg
    test_vector_data_resolver.vg
    test_import_grid_helpers_lib.vg
    test_input_key_edge_press.vg
    test_step_lines.vg
    test_step_loop.vg
    test_try_raise_helper.vg
    test_fixture_canvas.vg       # rendered: scripts/run_canvas_contracts.py
    test_fixture_qb_present.vg   # rendered: scripts/run_canvas_contracts.py
    test_fixture_screen_fullscreen.vg  # rendered: scripts/run_canvas_contracts.py
)

# Platform-specific FFI smoke tests (libc vs kernel32/ucrtbase).
PLATFORM_SKIP_FILES=()
case "$(uname -s)" in
    Linux)
        PLATFORM_SKIP_FILES+=(test_declare_ffi_windows.vg)
        ;;
    MINGW*|MSYS*|CYGWIN*|Windows_NT)
        PLATFORM_SKIP_FILES+=(test_declare_ffi.vg)
        ;;
    *)
        PLATFORM_SKIP_FILES+=(test_declare_ffi.vg test_declare_ffi_windows.vg)
        ;;
esac

while [[ $# -gt 0 ]]; do
    case "$1" in
        --vg-only)
            VG_ONLY=1
            shift
            ;;
        *)
            FILTER="$1"
            FILTERED_RUN=1
            shift
            ;;
    esac
done

if [[ "${VG_TEST_SUITE_VG_ONLY:-0}" == "1" ]]; then
    VG_ONLY=1
fi

# Godot binary: GODOT env, then 4.6, then 4.5, then any Godot_v* in repo root
GODOT="${GODOT:-}"
if [[ -z "$GODOT" || ! -x "$GODOT" ]]; then
    case "$(uname -s)" in
        MINGW*|MSYS*|CYGWIN*|Windows_NT)
            for candidate in \
                "./Godot_v4.6.1-stable_win64.exe" \
                "./Godot_v4.6.1-stable_win64_console.exe" \
                ./Godot_v4.6*_win64.exe \
                ./Godot_v4.6*_win64_console.exe; do
                if [[ -f "$candidate" ]]; then
                    GODOT="$candidate"
                    break
                fi
            done
            ;;
        *)
            for candidate in \
                "./Godot_v4.6.1-stable_linux.x86_64" \
                "./Godot_v4.6-stable_linux.x86_64" \
                "./Godot_v4.5.1-stable_linux.x86_64" \
                ./Godot_v4.6*_linux.x86_64 \
                ./Godot_v4.5*_linux.x86_64; do
                if [[ -x "$candidate" ]]; then
                    GODOT="$candidate"
                    break
                fi
            done
            ;;
    esac
fi

GODOT_BASE_ARGS=(--headless --path test_proj -s "$RUNNER")
if [[ "$(uname -s)" == Linux ]]; then
    GODOT_USER_DATA_BASE="${VG_GODOT_USER_DATA_DIR:-${TMPDIR:-/tmp}}"
    mkdir -p "$GODOT_USER_DATA_BASE"
    GODOT_USER_DATA_BASE="$(cd "$GODOT_USER_DATA_BASE" && pwd -P)"
    GODOT_USER_DATA_DIR="$(mktemp -d "$GODOT_USER_DATA_BASE/vg-suite.XXXXXX")"
    trap 'rm -rf -- "$GODOT_USER_DATA_DIR"' EXIT
fi

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
BOLD='\033[1m'
NC='\033[0m'  # No Color

# Counters
TOTAL_PASS=0
TOTAL_FAIL=0
TOTAL_ERROR=0
TOTAL_FILES=0
FAILED_FILES=()
ERROR_FILES=()

echo -e "${BOLD}╔══════════════════════════════════════════════════╗${NC}"
echo -e "${BOLD}║     VisualGasic Automated Test Suite             ║${NC}"
echo -e "${BOLD}╚══════════════════════════════════════════════════╝${NC}"
echo ""

# Check prerequisites
_godot_ok=0
if [[ -n "$GODOT" ]]; then
    case "$(uname -s)" in
        MINGW*|MSYS*|CYGWIN*|Windows_NT)
            [[ -f "$GODOT" ]] && _godot_ok=1
            ;;
        *)
            [[ -x "$GODOT" ]] && _godot_ok=1
            ;;
    esac
fi
if [[ "$_godot_ok" -ne 1 ]]; then
    echo -e "${RED}ERROR: Godot binary not found at $GODOT${NC}"
    exit 1
fi

if [ ! -d "$TEST_DIR" ]; then
    echo -e "${RED}ERROR: Test directory not found at $TEST_DIR${NC}"
    exit 1
fi

# Collect test files
TEST_FILES=()
while IFS= read -r test_file; do
    TEST_FILES+=("$test_file")
done < <(find "$TEST_DIR" -name "$FILTER" -type f | sort)

if [ ${#TEST_FILES[@]} -eq 0 ]; then
    echo -e "${YELLOW}No test files matching '$FILTER' in $TEST_DIR${NC}"
    exit 0
fi

echo -e "${CYAN}Found ${#TEST_FILES[@]} test file(s)${NC}"
echo -e "${CYAN}Godot: $GODOT${NC}"
echo ""

run_with_timeout() {
    local seconds="$1"
    shift
    if command -v timeout >/dev/null 2>&1; then
        timeout "$seconds" "$@"
    elif command -v gtimeout >/dev/null 2>&1; then
        gtimeout "$seconds" "$@"
    elif command -v perl >/dev/null 2>&1; then
        perl -e 'alarm shift; exec @ARGV' "$seconds" "$@"
    else
        echo "ERROR: no timeout utility available (tried timeout, gtimeout, perl)" >&2
        return 127
    fi
}

run_fixture() {
    local fixture="$1"
    shift
    if [[ "$(uname -s)" == Linux ]]; then
        local fixture_data="$GODOT_USER_DATA_DIR/$fixture"
        mkdir -p "$fixture_data" || return 1
        XDG_DATA_HOME="$fixture_data" VG_EXPECT_USER_DATA_ROOT="$fixture_data" \
            run_with_timeout "$TIMEOUT_SECS" "$GODOT" "${GODOT_BASE_ARGS[@]}" "$@"
    else
        run_with_timeout "$TIMEOUT_SECS" "$GODOT" "${GODOT_BASE_ARGS[@]}" "$@"
    fi
}

# Preflight: verify GDExtension loads and VG prints PASS/FAIL.
ARGS_PATH="${VG_TEST_SUITE_ARGS_PATH:-0}"
if [[ "$ARGS_PATH" == "1" ]]; then
    smoke_out=$(run_fixture smoke -- "res://test_suite/test_arr_simple.vg" 2>&1) || true
else
    echo "res://test_suite/test_arr_simple.vg" > test_proj/current_test.txt
    smoke_out=$(run_fixture smoke 2>&1) || true
fi
if ! echo "$smoke_out" | grep -q "^PASS:"; then
    echo -e "${RED}FATAL: GDExtension smoke test failed (no PASS: from test_arr_simple.vg)${NC}"
    echo -e "${YELLOW}Hint: run scripts/prepare_ci_gdextension.sh after scons build${NC}"
    echo "$smoke_out" | tail -40
    exit 1
fi
echo -e "${GREEN}GDExtension smoke OK${NC}"
echo ""

# Run each test
for vg_file in "${TEST_FILES[@]}"; do
    fname=$(basename "$vg_file")
    skip=0
    for s in "${SKIP_FILES[@]}"; do
        if [[ "$fname" == "$s" ]]; then
            skip=1
            break
        fi
    done
    for s in "${PLATFORM_SKIP_FILES[@]}"; do
        if [[ "$fname" == "$s" ]]; then
            skip=1
            break
        fi
    done
    if [[ "$skip" -eq 1 ]]; then
        if [[ "$fname" == test_declare_ffi* ]]; then
            echo -e "  ${CYAN}SKIP${NC} $fname  ${CYAN}(platform FFI — $(uname -s))${NC}"
        else
            echo -e "  ${CYAN}SKIP${NC} $fname  ${CYAN}(fixture — GDScript harness)${NC}"
        fi
        continue
    fi
    TOTAL_FILES=$((TOTAL_FILES + 1))
    
    # Run headlessly, capture output
    if [[ "$ARGS_PATH" == "1" ]]; then
        output=$(run_fixture "$fname" -- "res://test_suite/$fname" 2>&1) || true
    else
        # Write current test path for the runner
        echo "res://test_suite/$fname" > test_proj/current_test.txt
        output=$(run_fixture "$fname" 2>&1) || true
    fi
    
    # Count PASS and FAIL lines
    pass_count=$(echo "$output" | grep -c "^PASS:" || true)
    fail_count=$(echo "$output" | grep -c "^FAIL:" || true)

    # An unhandled runtime error aborts the rest of the fixture; the PASS
    # lines printed before it must not make the file green.  The engine
    # prints this line only when no On Error handler is active.  Fixtures
    # that deliberately leave an error unhandled opt out with a
    # `' EXPECT_UNHANDLED_RUNTIME_ERROR` comment.
    abort_count=$(echo "$output" | grep -c "^\[VG Runtime Error " || true)
    if [ "$abort_count" -gt 0 ] && ! grep -q "EXPECT_UNHANDLED_RUNTIME_ERROR" "$vg_file"; then
        abort_lines=$(echo "$output" | grep -m 3 "^\[VG Runtime Error " || true)
        while read -r line; do
            if [ -n "$line" ]; then
                echo -e "       ${RED}ABORTED: $line${NC}"
            fi
        done <<< "$abort_lines"
        fail_count=$((fail_count + abort_count))
    fi
    
    # Detect if test produced no PASS/FAIL at all (broken test)
    if [ "$pass_count" -eq 0 ] && [ "$fail_count" -eq 0 ]; then
        echo -e "  ${YELLOW}???${NC}  $fname  ${YELLOW}(no assertions)${NC}"
        echo "$output" | tail -8 | sed 's/^/       /'
        ERROR_FILES+=("$fname (no assertions)")
        TOTAL_ERROR=$((TOTAL_ERROR + 1))
    elif [ "$fail_count" -gt 0 ]; then
        echo -e "  ${RED}FAIL${NC} $fname  (${GREEN}$pass_count passed${NC}, ${RED}$fail_count failed${NC})"
        # Show failure details
        echo "$output" | grep "^FAIL:" | while read -r line; do
            echo -e "       ${RED}$line${NC}"
        done || true
        FAILED_FILES+=("$fname")
    else
        echo -e "  ${GREEN}OK${NC}   $fname  (${GREEN}$pass_count passed${NC})"
    fi
    
    TOTAL_PASS=$((TOTAL_PASS + pass_count))
    TOTAL_FAIL=$((TOTAL_FAIL + fail_count))
done

# Summary
echo ""
echo -e "${BOLD}══════════════════════════════════════════════════${NC}"
echo -e "${BOLD}RESULTS:${NC}"
echo -e "  Files:      $TOTAL_FILES"
echo -e "  Assertions: $((TOTAL_PASS + TOTAL_FAIL))"
echo -e "  ${GREEN}Passed:     $TOTAL_PASS${NC}"
echo -e "  ${RED}Failed:     $TOTAL_FAIL${NC}"
echo -e "  ${YELLOW}Errors:     $TOTAL_ERROR${NC}"

if [ ${#FAILED_FILES[@]} -gt 0 ]; then
    echo ""
    echo -e "${RED}Failed files:${NC}"
    for f in "${FAILED_FILES[@]}"; do
        echo -e "  ${RED}✗${NC} $f"
    done
fi

if [ ${#ERROR_FILES[@]} -gt 0 ]; then
    echo ""
    echo -e "${YELLOW}Error files:${NC}"
    for f in "${ERROR_FILES[@]}"; do
        echo -e "  ${YELLOW}?${NC} $f"
    done
fi

echo -e "${BOLD}══════════════════════════════════════════════════${NC}"

# ---------------------------------------------------------------------------
# Phase 2: GDScript test suites (tests/test_*.gd) — covers VB6 importer, etc.
# ---------------------------------------------------------------------------
GD_FAIL=0
if [[ "$VG_ONLY" -eq 0 && "$FILTERED_RUN" -eq 0 && -x "tests/run_gd_tests.sh" ]]; then
    echo ""
    echo -e "${BOLD}── GDScript suites (tests/) ──${NC}"
    if ! bash tests/run_gd_tests.sh; then
        GD_FAIL=1
    fi
fi

# ---------------------------------------------------------------------------
# Phase 3: Narcea Golden Path — Tier A + B (fixture + recorded replay)
# ---------------------------------------------------------------------------
NARCEA_GOLDEN_FAIL=0
if [[ "$VG_ONLY" -eq 0 && "$FILTERED_RUN" -eq 0 && -x "scripts/run_narcea_golden.sh" ]]; then
    echo ""
    echo -e "${BOLD}── Narcea Golden Path (Tier A) ──${NC}"
    if ! bash scripts/run_narcea_golden.sh --tier A; then
        NARCEA_GOLDEN_FAIL=1
    fi
    echo ""
    echo -e "${BOLD}── Narcea Golden Path (Tier B) ──${NC}"
    if ! bash scripts/run_narcea_golden.sh --tier B; then
        NARCEA_GOLDEN_FAIL=1
    fi
fi

# Exit code
if [ "$TOTAL_FAIL" -gt 0 ] || [ "$TOTAL_ERROR" -gt 0 ] || [ "$GD_FAIL" -ne 0 ] || [ "$NARCEA_GOLDEN_FAIL" -ne 0 ]; then
    exit 1
else
    echo -e "${GREEN}All tests passed! ✓${NC}"
    exit 0
fi
