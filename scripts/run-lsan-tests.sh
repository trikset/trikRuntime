#!/bin/bash
# Run make check under LSAN. SSOT for CI workflows.
# Usage: scripts/run-lsan-tests.sh
set -euo pipefail

export TRIK_PYTHONPATH=$(python3 -c "import sys; import os; print(os.pathsep.join(sys.path))")
if [[ "$(uname)" == "Darwin" ]]; then
	# LSAN (leak detection) is not supported on macOS — ASan runs without it.
	# detect_leaks=1 causes Abort trap on macos-15 runners.
	export ASAN_OPTIONS="halt_on_error=1:fast_unwind_on_malloc=0:symbolize=1"
else
	export ASAN_OPTIONS="detect_leaks=1:detect_stack_use_after_return=1:halt_on_error=1:fast_unwind_on_malloc=0:symbolize=1"
	export LSAN_OPTIONS="suppressions=${PWD}/bin/lsan.supp:fast_unwind_on_malloc=0"
fi
export QT_QPA_PLATFORM=minimal
# Qt runtime warnings abort the process. Fix the warning at the source,
# don't suppress it here. Pre-set environment vars to avoid spurious
# warnings from headless/container runners (RockyLinux CI).
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/tmp/runtime-root}"
export HOME="${HOME:-${PWD}}"
# PulseAudio client library warns in headless containers — suppress connection attempt.
export PULSE_SERVER="${PULSE_SERVER:-none}"
export QT_FATAL_WARNINGS=1

make -k check TESTARGS="-platform minimal" 2>&1