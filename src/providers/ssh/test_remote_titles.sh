#!/usr/bin/env bash
set -euo pipefail
binary=$1
script_bin=$2
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir -p "$tmp/home"
# Test with a predictable login environment without modifying any user or
# system file. The actual generated rc stream is otherwise unchanged.
printf '%s\n' 'export QAKETERM_TEST_PROFILE=loaded' > "$tmp/system-profile"
"$binary" --remote-title-script | sed "s@/etc/profile@$tmp/system-profile@g" > "$tmp/remote"
cat > "$tmp/home/.bash_profile" <<'RC'
PROMPT_COMMAND='printf "existing-hook\n"'
PS1='QAKETERM-TEST> '
RC
printf 'cd /tmp\nsleep 0.1\nexit\n' | HOME="$tmp/home" SHELL=/bin/bash TERM=xterm HISTFILE=/dev/null \
    "$script_bin" -qefc "/bin/sh '$tmp/remote'" "$tmp/pty-log" > /dev/null
grep -Fq 'existing-hook' "$tmp/pty-log"
grep -Fq $':/tmp\a' "$tmp/pty-log"
grep -Fq $'\e]0;sleep\a' "$tmp/pty-log"
echo 'PASS: remote titles report cwd and command, preserving the existing prompt hook'
