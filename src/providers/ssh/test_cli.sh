#!/usr/bin/env bash
set -euo pipefail
cli=$1
"$cli" --help | grep -Fx 'qts-cli ssh pick'
"$cli" --help | grep -Fx 'qts-cli ssh tab <name|group/name|id>'
"$cli" --help | grep -Fx 'qts-cli ssh pick-tab'
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export HOME="$tmp/home" XDG_CONFIG_HOME="$tmp/config"
mkdir -p "$HOME" "$XDG_CONFIG_HOME/qaketerm"
cat > "$tmp/fake-ssh" <<'SH'
#!/bin/sh
printf '<%s>\n' "$@"
SH
chmod 700 "$tmp/fake-ssh"
# No credential storage access is needed for the default auth mode.
options=$(printf '{"host":"test.example","user":"tester","port":"2200","client":"%s","auth":"default","protocol":"ssh2"}' "$tmp/fake-ssh")
printf '{"version":1,"connections":[{"id":"f8e21647-8c0c-4c36-ab79-56cfbcfda188","name":"Test","group":"Lab","provider":"ssh","options":%s}]}\n' "$options" > "$XDG_CONFIG_HOME/qaketerm/connections.json"
"$cli" ssh list | grep -F 'Lab/Test'
result=$("$cli" ssh open Lab/Test)
grep -Fx '<2200>' <<< "$result"
grep -Fx '<tester>' <<< "$result"
grep -Fx '<test.example>' <<< "$result"
# A tab request without a working desktop bus must fail, not exec SSH
# in the current terminal or launch a second GUI.
if DBUS_SESSION_BUS_ADDRESS="unix:path=$tmp/nonexistent-bus" "$cli" ssh tab Lab/Test; then exit 1; fi
if "$cli" ssh tab Missing; then exit 1; fi
"$cli" alias add qts-test
test -L "$HOME/.local/bin/qts-test"
"$HOME/.local/bin/qts-test" ssh list | grep -F 'Lab/Test'
"$cli" alias remove qts-test
test ! -L "$HOME/.local/bin/qts-test"
printf 'unrelated\n' > "$HOME/.local/bin/qts-test"
if "$cli" alias add qts-test; then exit 1; fi
if "$cli" alias remove qts-test; then exit 1; fi
grep -Fx 'unrelated' "$HOME/.local/bin/qts-test"
payload=$(printf '%s' "$options" | base64 -w0 | tr '/+' '_-' | tr -d '=')
result=$("$cli" ssh terminal "$payload" /bin/sh -c 'printf "LOCAL-SHELL\n"')
grep -Fx '<test.example>' <<< "$result"
grep -Fx 'LOCAL-SHELL' <<< "$result"
echo 'PASS: saved SSH CLI, alias protection and return to local shell'
