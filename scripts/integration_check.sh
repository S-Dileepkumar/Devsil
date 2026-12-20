#!/bin/bash
# Integration test: run DevSil CLI against all specimens, verify exit 0 + JSON metrics block
set -u
DIR="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$DIR/build/src/DevSil"
FAIL=0
for sv in "$DIR"/tests/specimens/*.sv; do
    OUT="$($BIN "$sv" 2>&1)"
    RC=$?
    # Surface the real module count so a PASS can't hide a zero-extraction.
    # DevSil JSON has format "modules": N, with a space after the colon.
    NMODS=$(echo "$OUT" | grep -oE '"modules"[[:space:]]*:[[:space:]]*[0-9]+' | grep -oE '[0-9]+' | head -1)
    NMODS=${NMODS:-?}
    if [ $RC -ne 0 ]; then
        echo "FAIL [$sv]: exit $RC"; FAIL=1
    elif [ -z "$(echo "$OUT" | grep -oE '"modules"[[:space:]]*:[[:space:]]*[0-9]+')" ]; then
        echo "FAIL [$sv]: missing JSON metrics"; FAIL=1
    else
        echo "PASS [$sv] ($(basename "$sv"))  modules=$NMODS"
    fi
done
exit $FAIL
