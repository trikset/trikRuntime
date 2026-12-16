#!/bin/bash
# Run make check under LSAN. SSOT for CI workflows.
# Usage: scripts/run-lsan-tests.sh
set -euo pipefail

export TRIK_PYTHONPATH=$(python3 -c "import sys; import os; print(os.pathsep.join(sys.path))")
export ASAN_OPTIONS="detect_leaks=1:halt_on_error=0:fast_unwind_on_malloc=0:symbolize=1"
export LSAN_OPTIONS="suppressions=${PWD}/bin/lsan.supp:fast_unwind_on_malloc=0"
export QT_QPA_PLATFORM=minimal

make -k check TESTARGS="-platform minimal" 2>&1
