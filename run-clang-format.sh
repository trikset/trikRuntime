#!/bin/bash
set -euo pipefail

# 1. Select clang-format binary
if [[ -n "${1:-}" ]]; then
    CF_BIN="clang-format-$1"
elif command -v clang-format-15 >/dev/null 2>&1; then
    CF_BIN="clang-format-15"
else
    CF_BIN="clang-format"
fi

# 2. Verify binary exists and version >= 15.0.0
if ! command -v "$CF_BIN" >/dev/null 2>&1; then
    echo "Error: '$CF_BIN' not found. Usage: $0 <clang-format-version-not-less-than-15>" >&2
    exit 1
fi

CF_VERSION=$("$CF_BIN" --version | grep -Eo '[0-9]+\.[0-9]+\.[0-9]+' | head -n 1)
if ! printf "15.0.0\n%s\n" "$CF_VERSION" | sort -CV; then
    echo "Error: $CF_BIN is version $CF_VERSION (requires >= 15.0.0)" >&2
    exit 1
fi

# 3. Git-tracked directories to skip from formatting
TRACKED_IGNORED_DIRS=(
    "./trikScriptRunner/generated_cpp/pytrikcontrol"
    "./trikScriptRunner/generated_cpp/pytrikcontrolinternal"
    "./trikHal/src/trik/usbMsp"
    "./tmp"
)

# Convert directories into Git negative pathspecs (e.g., ":!tmp/**")
EXCLUDE_SPECS=()
for DIR in "${TRACKED_IGNORED_DIRS[@]}"; do
    DIR="${DIR#./}" # Strip leading ./
    DIR="${DIR%/}"  # Strip trailing /
    EXCLUDE_SPECS+=(":!${DIR}/**")
done

# 4. Format all non-gitignored .cpp and .h files, excluding TRACKED_IGNORED_DIRS
#    (Run from repo root or ensure paths match git root via :(top))
git ls-files -z --cached --others --exclude-standard -- '*.cpp' '*.h' "${EXCLUDE_SPECS[@]}" \
    | xargs -0 -r -n 20 -P "$(nproc)" "$CF_BIN" --verbose --style=file -i
