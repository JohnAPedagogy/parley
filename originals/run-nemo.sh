#!/usr/bin/env bash
# Runs NeMo's own tests, unchanged, on a fresh copy of its repository at the pinned commit.
# Run in WSL inside a Python environment that has NeMo's test requirements installed.
set -u
here="$(cd "$(dirname "$0")" && pwd)"
source_dir="${1:-$here/../../nemo-speech}"
commit=9cb0cb0
copy="${PARLEY_ORIGINALS:-$HOME/parley-originals}/nemo-speech"

if [ ! -d "$copy" ]; then
    git clone --quiet --no-hardlinks "$source_dir" "$copy" || exit 1
fi
git -C "$copy" checkout --quiet "$commit" || exit 1

cd "$copy" && exec pytest --cpu --use_local_test_data tests/
