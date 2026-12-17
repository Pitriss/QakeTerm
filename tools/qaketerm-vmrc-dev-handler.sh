#!/usr/bin/env bash
# Install only a user-local desktop entry for a test build. Do not select it
# as the default URI handler or overwrite the normal installed desktop entry.
set -euo pipefail
root=$(pwd -P)
if [[ ! -f "$root/src/providers/vmrc/VmrcProvider.cpp" ]]; then
    printf '%s\n' 'Run from the QakeTerm project root.' >&2
    exit 1
fi
build=$(cd "${1:-.tmp/build}" && pwd -P)
config="$root/.tmp/session-provider-test-config"
binary="$build/src/qaketerm"
providers="$build/session-providers"
if [[ ! -x "$binary" || ! -f "$providers/libqaketerm-vmrc-provider.so" ]]; then
    printf '%s\n' 'Build QakeTerm with the VMRC provider enabled first.' >&2
    exit 1
fi
data_home=${XDG_DATA_HOME:-"$HOME/.local/share"}
if [[ "$data_home" != /* ]]; then
    printf '%s\n' 'XDG_DATA_HOME must be absolute.' >&2
    exit 1
fi
app_dir="$data_home/applications"
wrapper_dir="$data_home/qaketerm/vmrc-dev"
wrapper="$wrapper_dir/launch"
desktop="$app_dir/io.github.pitriss.qaketerm.vmrc-dev.desktop"
# Avoid ambiguous escaping of reserved Desktop Entry Exec characters.
case "$wrapper" in
    *'"'*|*'\'*|*'$'*|*'`'*|*'%'*|*$'\n'*|*$'\r'*|*$'\t'*)
        printf '%s\n' 'Unsupported characters in the user-local launcher path.' >&2
        exit 1;;
esac
mkdir -p -- "$app_dir" "$wrapper_dir"
# mktemp + rename avoids partial desktop/launcher files and symlink writes.
tmp_wrapper=$(mktemp "$wrapper_dir/launch.XXXXXXXX")
tmp_desktop=$(mktemp "$app_dir/.qaketerm-vmrc.XXXXXXXX")
trap 'rm -f -- "$tmp_wrapper" "$tmp_desktop"' EXIT
{
    printf '#!/usr/bin/env bash\nset -euo pipefail\n'
    printf 'export XDG_CONFIG_HOME=%q\n' "$config"
    printf 'export QAKETERM_PROVIDER_PATH=%q\n' "$providers"
    if [[ -n "${QAKETERM_VMRC_PATH:-}" ]]; then
        printf 'export QAKETERM_VMRC_PATH=%q\n' "$QAKETERM_VMRC_PATH"
    fi
    printf '[[ $# -eq 1 ]] || exit 2\n'
    printf 'exec %q --vmrc "$1"\n' "$binary"
} > "$tmp_wrapper"
{
    printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=QakeTerm VMRC (development build)' 'NoDisplay=false' 'Terminal=false' 'MimeType=x-scheme-handler/vmrc;'
    printf 'Exec="%s" %%u\n' "$wrapper"
} > "$tmp_desktop"
chmod 0755 "$tmp_wrapper"
chmod 0644 "$tmp_desktop"
mv -f -- "$tmp_wrapper" "$wrapper"
mv -f -- "$tmp_desktop" "$desktop"
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$app_dir"
fi
printf 'Installed: %s\n' "$desktop"
printf '%s\n' 'Default URI handler unchanged. Use xdg-mime default explicitly when ready.'
