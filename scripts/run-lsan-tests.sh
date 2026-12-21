#!/bin/bash
# Run make check under ASAN/LSAN/UBSan. SSOT for CI workflows.
# Usage: scripts/run-lsan-tests.sh
set -euo pipefail

# ---- Python debug options (centralized for all platforms) ----
export PYTHONDEVMODE=1
export PYTHONMALLOC=malloc_debug
export PYTHONFAULTHANDLER=1
export PYTHONVERBOSE=2
export PYTHONDEBUG=2

# ---- Sanitizer options ----
ASAN_BASE="handle_segv=2:detect_stack_use_after_return=1:halt_on_error=1:fast_unwind_on_malloc=0:symbolize=1"

if [[ "$(uname)" == "Darwin" ]]; then
	export ASAN_OPTIONS="${ASAN_BASE}"
else
	export ASAN_OPTIONS="detect_leaks=1:${ASAN_BASE}"
	export LSAN_OPTIONS="suppressions=${PWD}/bin/lsan.supp:fast_unwind_on_malloc=0"
fi

export TRIK_PYTHONPATH=$(python3 -c "import sys; import os; print(os.pathsep.join(sys.path))")
export QT_QPA_PLATFORM=minimal

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/tmp/runtime-root}"
export HOME="${HOME:-${PWD}}"
export PULSE_SERVER="${PULSE_SERVER:-none}"
export QT_FATAL_WARNINGS=1

make -k check TESTARGS="-platform minimal" 2>&1