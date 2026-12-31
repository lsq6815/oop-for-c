#!/usr/bin/env bash
# Configure, build, and run the OOP runtime test/benchmark suites with pretty output.

set -u

export LC_NUMERIC=C

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"

# ---------------------------------------------------------------------------
# Colors and usage
# ---------------------------------------------------------------------------

BOLD=""
CYAN=""
GREEN=""
RED=""
YELLOW=""
MAGENTA=""
RESET=""

usage() {
  printf '%s\n' \
    'Usage: scripts/run.sh test [--no-color]' \
    '       scripts/run.sh bench [--no-color]' \
    '' \
    'Options:' \
    '  --no-color   Disable ANSI colors' \
    '  --color      Force ANSI colors on' \
    '  -h, --help   Show this help'
}

MODE=""
COLOR_MODE="auto"

for arg in "$@"; do
  case "$arg" in
    test|bench)
      if [ -n "$MODE" ]; then
        printf 'run.sh: error: unexpected argument: %s\n' "$arg" >&2
        usage >&2
        exit 2
      fi
      MODE="$arg"
      ;;
    --color)
      COLOR_MODE="on"
      ;;
    --no-color)
      COLOR_MODE="off"
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      printf 'run.sh: error: unknown argument: %s\n' "$arg" >&2
      usage >&2
      exit 2
      ;;
  esac
done

if [ -z "$MODE" ]; then
  printf 'run.sh: error: missing command (test or bench)\n' >&2
  usage >&2
  exit 2
fi

case "$COLOR_MODE" in
  on)
    USE_COLOR=1
    ;;
  off)
    USE_COLOR=0
    ;;
  auto)
    if [ -t 1 ] && [ -z "${NO_COLOR:-}" ]; then
      USE_COLOR=1
    else
      USE_COLOR=0
    fi
    ;;
esac

if [ "$USE_COLOR" -eq 1 ]; then
  BOLD=$'\033[1m'
  CYAN=$'\033[36m'
  GREEN=$'\033[32m'
  RED=$'\033[31m'
  YELLOW=$'\033[33m'
  MAGENTA=$'\033[35m'
  RESET=$'\033[0m'
fi

# ---------------------------------------------------------------------------
# Temp file cleanup
# ---------------------------------------------------------------------------

STDOUT_FILE=""
STDERR_FILE=""

cleanup() {
  if [ -n "$STDOUT_FILE" ]; then
    rm -f -- "$STDOUT_FILE"
  fi
  if [ -n "$STDERR_FILE" ]; then
    rm -f -- "$STDERR_FILE"
  fi
}

trap cleanup EXIT

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

# Decode machine-protocol field escapes: \\, \t, \n, \r.
unescape_field() {
  local s=$1
  local out=""
  local i=0
  local n=${#s}
  local ch
  local next

  while [ "$i" -lt "$n" ]; do
    ch=${s:i:1}
    if [ "$ch" = '\' ] && [ $((i + 1)) -lt "$n" ]; then
      next=${s:i+1:1}
      case "$next" in
        '\')
          out+='\'
          ;;
        t)
          out+=$'\t'
          ;;
        n)
          out+=$'\n'
          ;;
        r)
          out+=$'\r'
          ;;
        *)
          out+='\'
          out+=$next
          ;;
      esac
      i=$((i + 2))
    else
      out+=$ch
      i=$((i + 1))
    fi
  done

  printf '%s' "$out"
}

# Format nanoseconds as seconds with three decimals, e.g. 0.012s.
format_ns_seconds() {
  local ns=${1:-0}

  if ! [[ "$ns" =~ ^[0-9]+$ ]]; then
    printf '%s' "$ns"
    return
  fi

  local ms=$(( (10#$ns + 500000) / 1000000 ))
  printf '%d.%03ds' "$((ms / 1000))" "$((ms % 1000))"
}

# Locate the built executable for single-config and multi-config generators.
find_executable() {
  local build_dir=$1
  local exe=$2
  local subdir
  local suffix
  local candidate

  for subdir in "" Debug Release RelWithDebInfo MinSizeRel; do
    for suffix in "" ".exe"; do
      if [ -n "$subdir" ]; then
        candidate="$build_dir/$subdir/$exe$suffix"
      else
        candidate="$build_dir/$exe$suffix"
      fi
      if [ -f "$candidate" ]; then
        printf '%s\n' "$candidate"
        return 0
      fi
    done
  done

  return 1
}

print_stderr() {
  local file=$1
  local line

  if [ -s "$file" ]; then
    printf '\n%s%sstderr:%s\n' "$BOLD" "$RED" "$RESET"
    while IFS= read -r line || [ -n "$line" ]; do
      line=${line%$'\r'}
      printf '%s%s%s\n' "$RED" "$line" "$RESET"
    done < "$file"
  fi
}

# ---------------------------------------------------------------------------
# Machine-protocol parsers
# ---------------------------------------------------------------------------

parse_test_output() {
  local prog_rc=$1
  local line
  local tag
  local rest
  local name
  local ns
  local detail
  local dl
  local total
  local passed
  local failed
  local total_ns
  local secs
  local color
  local summary_seen=0

  while IFS= read -r line || [ -n "$line" ]; do
    line=${line%$'\r'}
    [ -z "$line" ] && continue
    tag=${line%%$'\t'*}

    case "$tag" in
      OOP_TEST)
        ;;
      OOP_TEST_RUN)
        rest=${line#*$'\t'}
        name=$(unescape_field "$rest")
        printf '%s%sRUN  %s%s\n' "$BOLD" "$CYAN" "$name" "$RESET"
        ;;
      OOP_TEST_DETAIL)
        rest=${line#*$'\t'}
        detail=$(unescape_field "$rest")
        if [ -n "$detail" ]; then
          while IFS= read -r dl || [ -n "$dl" ]; do
            printf '%s  %s%s\n' "$RED" "$dl" "$RESET"
          done <<< "$detail"
        fi
        ;;
      OOP_TEST_PASS|OOP_TEST_FAIL)
        rest=${line#*$'\t'}
        name=${rest%%$'\t'*}
        ns=${rest#*$'\t'}
        name=$(unescape_field "$name")
        secs=$(format_ns_seconds "$ns")
        if [ "$tag" = "OOP_TEST_PASS" ]; then
          printf '%s%sPASS %s (%s)%s\n' "$BOLD" "$GREEN" "$name" "$secs" "$RESET"
        else
          printf '%s%sFAIL %s (%s)%s\n' "$BOLD" "$RED" "$name" "$secs" "$RESET"
        fi
        ;;
      OOP_TEST_SUMMARY)
        rest=${line#*$'\t'}
        IFS=$'\t' read -r total passed failed total_ns <<< "$rest"
        total=${total:-0}
        passed=${passed:-0}
        failed=${failed:-0}
        total_ns=${total_ns:-0}
        secs=$(format_ns_seconds "$total_ns")
        if [ "$failed" = "0" ]; then
          color="$GREEN"
        else
          color="$RED"
        fi
        printf '\n%s%sSummary: %s passed, %s failed, %s total in %s%s\n' \
          "$BOLD" "$color" "$passed" "$failed" "$total" "$secs" "$RESET"
        summary_seen=1
        ;;
      *)
        ;;
    esac
  done < "$STDOUT_FILE"

  if [ "$summary_seen" -ne 1 ]; then
    printf '%s%sSummary missing: test output ended without OOP_TEST_SUMMARY (exit code %s)%s\n' \
      "$BOLD" "$RED" "$prog_rc" "$RESET"
  fi
}

parse_bench_output() {
  local prog_rc=$1
  local line
  local tag
  local rest
  local title
  local name
  local ns
  local mops
  local reason
  local formatted
  local ns_fmt
  local mops_fmt
  local unit
  local unit_color
  local padded
  local total
  local passed
  local failed
  local total_ns
  local secs
  local color
  local group_count=0
  local summary_seen=0

  while IFS= read -r line || [ -n "$line" ]; do
    line=${line%$'\r'}
    [ -z "$line" ] && continue
    tag=${line%%$'\t'*}

    case "$tag" in
      OOP_BENCH)
        ;;
      OOP_BENCH_GROUP)
        rest=${line#*$'\t'}
        title=$(unescape_field "$rest")
        if [ "$group_count" -gt 0 ]; then
          printf '\n'
        fi
        printf '%s%s== %s ==%s\n' "$BOLD" "$CYAN" "$title" "$RESET"
        group_count=$((group_count + 1))
        ;;
      OOP_BENCH_CASE)
        rest=${line#*$'\t'}
        name=${rest%%$'\t'*}
        rest=${rest#*$'\t'}
        ns=${rest%%$'\t'*}
        mops=${rest#*$'\t'}
        name=$(unescape_field "$name")
        formatted=$(LC_NUMERIC=C awk -v ns="$ns" -v mops="$mops" \
          'BEGIN {
             v = ns + 0;
             unit = "ns";
             if (v >= 1000) { v /= 1000; unit = "us"; }
             if (v >= 1000) { v /= 1000; unit = "ms"; }
             if (v >= 1000) { v /= 1000; unit = "s"; }
             printf "%10.2f|%s|%10.3f", v, unit, mops + 0
           }')
        if [ -n "$formatted" ]; then
          ns_fmt=${formatted%%|*}
          formatted=${formatted#*|}
          unit=${formatted%%|*}
          mops_fmt=${formatted#*|}
        else
          ns_fmt="$ns"
          unit="ns"
          mops_fmt="$mops"
        fi
        case "$unit" in
          ns) unit_color="$CYAN" ;;
          us) unit_color="$GREEN" ;;
          ms) unit_color="$YELLOW" ;;
          s)  unit_color="$MAGENTA" ;;
          *)  unit_color="" ;;
        esac
        printf -v padded '%-52s' "$name"
        printf '  %s%s%s %s%s %s/op%s %s%s Mops/s%s\n' \
          "$BOLD" "$padded" "$RESET" "$unit_color" "$ns_fmt" "$unit" \
          "$RESET" "$YELLOW" "$mops_fmt" "$RESET"
        ;;
      OOP_BENCH_FAIL)
        rest=${line#*$'\t'}
        name=${rest%%$'\t'*}
        reason=${rest#*$'\t'}
        name=$(unescape_field "$name")
        reason=$(unescape_field "$reason")
        printf '%s%sFAIL %s: %s%s\n' "$BOLD" "$RED" "$name" "$reason" "$RESET"
        ;;
      OOP_BENCH_SUMMARY)
        rest=${line#*$'\t'}
        IFS=$'\t' read -r total passed failed total_ns <<< "$rest"
        total=${total:-0}
        passed=${passed:-0}
        failed=${failed:-0}
        total_ns=${total_ns:-0}
        secs=$(format_ns_seconds "$total_ns")
        if [ "$failed" = "0" ]; then
          color="$GREEN"
        else
          color="$RED"
        fi
        printf '\n%s%sSummary: %s benchmarks, %s passed, %s failed in %s%s\n' \
          "$BOLD" "$color" "$total" "$passed" "$failed" "$secs" "$RESET"
        summary_seen=1
        ;;
      *)
        ;;
    esac
  done < "$STDOUT_FILE"

  if [ "$summary_seen" -ne 1 ]; then
    printf '%s%sSummary missing: benchmark output ended without OOP_BENCH_SUMMARY (exit code %s)%s\n' \
      "$BOLD" "$RED" "$prog_rc" "$RESET"
  fi
}

# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

if ! command -v cmake >/dev/null 2>&1; then
  printf 'run.sh: error: cmake not found in PATH\n' >&2
  exit 127
fi

case "$MODE" in
  test)
    BUILD_DIR="$ROOT/build"
    CONFIG="Debug"
    EXE_NAME="oop_tests"
    ;;
  bench)
    BUILD_DIR="$ROOT/build-release"
    CONFIG="Release"
    EXE_NAME="oop_bench"
    ;;
esac

printf 'Configuring %s (%s) in %s\n' "$EXE_NAME" "$CONFIG" "$BUILD_DIR"
cmake -S "$ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG"
rc=$?
if [ "$rc" -ne 0 ]; then
  exit "$rc"
fi

printf 'Building %s (%s)\n' "$EXE_NAME" "$CONFIG"
cmake --build "$BUILD_DIR" --config "$CONFIG"
rc=$?
if [ "$rc" -ne 0 ]; then
  exit "$rc"
fi

if ! EXE_PATH=$(find_executable "$BUILD_DIR" "$EXE_NAME"); then
  printf 'run.sh: error: could not find built executable %s under %s\n' \
    "$EXE_NAME" "$BUILD_DIR" >&2
  exit 1
fi
if [ -z "$EXE_PATH" ]; then
  printf 'run.sh: error: could not find built executable %s under %s\n' \
    "$EXE_NAME" "$BUILD_DIR" >&2
  exit 1
fi

if ! STDOUT_FILE=$(mktemp "${TMPDIR:-/tmp}/oop-run-stdout.XXXXXX"); then
  STDOUT_FILE=""
  printf 'run.sh: error: failed to create temporary stdout file\n' >&2
  exit 1
fi
if ! STDERR_FILE=$(mktemp "${TMPDIR:-/tmp}/oop-run-stderr.XXXXXX"); then
  STDERR_FILE=""
  printf 'run.sh: error: failed to create temporary stderr file\n' >&2
  exit 1
fi

"$EXE_PATH" --machine >"$STDOUT_FILE" 2>"$STDERR_FILE"
PROG_RC=$?

if [ "$MODE" = "test" ]; then
  parse_test_output "$PROG_RC"
else
  parse_bench_output "$PROG_RC"
fi

print_stderr "$STDERR_FILE"

exit "$PROG_RC"
