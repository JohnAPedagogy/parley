#!/usr/bin/env bash
# Runs Moonshine's own tests, unchanged, on a fresh copy of its repository at the pinned commit.
# Run in WSL. Downloads voice assets and models the first time.
set -u
here="$(cd "$(dirname "$0")" && pwd)"
source_dir="${1:-$here/../../moonshine}"
commit=d8d8fa2
copy="${PARLEY_ORIGINALS:-$HOME/parley-originals}/moonshine"

if [ ! -d "$copy" ]; then
    git clone --quiet --no-hardlinks "$source_dir" "$copy" || exit 1
fi
git -C "$copy" checkout --quiet "$commit" || exit 1

status=0
for name in core python wasm docs; do
    echo "== test-$name.sh"
    if "$copy/scripts/test-$name.sh"; then
        echo "== test-$name.sh passed"
    else
        echo "== test-$name.sh failed"
        status=1
    fi
done
exit $status
