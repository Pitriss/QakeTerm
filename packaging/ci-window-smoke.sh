#!/usr/bin/env bash
set -euo pipefail
log=$(mktemp)
/usr/bin/qaketerm > "$log" 2>&1 &
pid=$!
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    rm -f "$log"
}
trap cleanup EXIT
for ((attempt=0; attempt<60; attempt++)); do
    if ! kill -0 "$pid" 2>/dev/null; then
        cat "$log" >&2
        echo 'ERROR: QakeTerm exited before showing its window' >&2
        exit 1
    fi
    if xdotool search --onlyvisible --all --pid "$pid" --name '^QakeTerm$' >/dev/null 2>&1; then
        sleep 1
        if kill -0 "$pid" 2>/dev/null; then
            echo 'PASS: QakeTerm mapped its main X11 window and remained running'
            exit 0
        fi
    fi
    sleep 0.5
done
cat "$log" >&2
echo 'ERROR: No visible QakeTerm window' >&2
exit 1
