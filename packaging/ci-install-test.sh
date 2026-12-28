#!/usr/bin/env bash
set -euo pipefail
# Run in a clean distro base image, not the compiler image.
source /ci/ci-common.sh
[[ $# == 4 ]] || { ci_die 'Usage: ci-install-test.sh DISTRO ARCH SOURCE_VERSION VARIANT'; exit 2; }
distro=$1 arch=$2 version=$3 variant=$4
ci_check_platform "$distro" "$arch"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+-[0-9]+$ ]] || { ci_die "Invalid package version: $version"; exit 1; }
case "$variant" in core|rdp|vnc|scrcpy|vmrc|ssh) ;; *) ci_die "Invalid package variant: $variant"; exit 2 ;; esac

core="/packages/qaketerm_${version}_${arch}.deb"
(cd /packages && sha256sum --strict --check "SHA256SUMS-${arch}")
[[ -f "$core" && ! -L "$core" ]]
[[ "$(dpkg-deb -f "$core" Package)" == qaketerm ]]
[[ "$(dpkg-deb -f "$core" Version)" == "$version" ]]
[[ "$(dpkg-deb -f "$core" Architecture)" == "$arch" ]]

install_args=("$core")
expected_provider=
if [[ "$variant" != core ]]; then
    provider="qaketerm-provider-$variant"
    provider_deb="/packages/${provider}_${version}_${arch}.deb"
    [[ -f "$provider_deb" && ! -L "$provider_deb" ]]
    [[ "$(dpkg-deb -f "$provider_deb" Package)" == "$provider" ]]
    [[ "$(dpkg-deb -f "$provider_deb" Version)" == "$version" ]]
    [[ "$(dpkg-deb -f "$provider_deb" Architecture)" == "$arch" ]]
    install_args+=("$provider_deb")
    expected_provider=$variant
fi

export DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8 LC_ALL=C.UTF-8
apt-get update
apt-get install -y --no-install-recommends "${install_args[@]}" xvfb xauth xdotool dbus-x11 fonts-dejavu-core
[[ "$(dpkg-query -W -f='${Version}' qaketerm)" == "$version" ]]
[[ "$(dpkg-query -W -f='${Architecture}' qaketerm)" == "$arch" ]]
if [[ "$distro" == devuan6 ]]; then
    for init_package in systemd systemd-sysv; do
        if [[ $(dpkg-query -W -f='${db:Status-Status}' "$init_package" 2>/dev/null || true) == installed ]]; then
            ci_die "Unexpected init dependency: $init_package"
            exit 1
        fi
    done
fi

test -x /usr/bin/qaketerm
test -f /usr/share/applications/io.github.pitriss.qaketerm.desktop
ldd_output=$(ldd /usr/bin/qaketerm)
printf '%s\n' "$ldd_output"
case "$ldd_output" in *'not found'*) ci_die 'Missing core shared libraries'; exit 1 ;; esac

provider_files=()
while IFS= read -r file; do provider_files+=("$file"); done < <(find /usr/lib -type f -path '*/qaketerm/providers/*.so' -print | sort)
if [[ "$variant" == core ]]; then
    ((${#provider_files[@]} == 0)) || { ci_die 'Core package unexpectedly installed a provider'; exit 1; }
else
    ((${#provider_files[@]} == 1)) || { ci_die "Expected exactly one provider, found ${#provider_files[@]}"; exit 1; }
    plugin=${provider_files[0]}
    plugin_ldd=$(ldd "$plugin")
    printf '%s\n' "$plugin_ldd"
    case "$plugin_ldd" in *'not found'*) ci_die "Missing shared libraries for $variant provider"; exit 1 ;; esac
    case "$variant" in
        rdp) command -v xfreerdp3 >/dev/null ;;
        scrcpy) command -v adb >/dev/null ;;
        vmrc) test -f /usr/share/applications/io.github.pitriss.qaketerm.vmrc.desktop ;;
        ssh) command -v ssh >/dev/null; test -x /usr/bin/qts-cli; test -x /usr/libexec/qaketerm/qaketerm-ssh-askpass; qts-cli --help >/dev/null ;;
    esac
fi

useradd --create-home --shell /bin/bash qake-smoke
provider_output=$(runuser -u qake-smoke -- env HOME=/home/qake-smoke QT_QPA_PLATFORM=offscreen /usr/bin/qaketerm --list-session-providers)
printf '%s\n' "$provider_output"
if [[ "$variant" == core ]]; then
    [[ -z "$provider_output" ]] || { ci_die "Core-only install loaded an unexpected provider: $provider_output"; exit 1; }
else
    [[ "$(printf '%s\n' "$provider_output" | cut -f1)" == "$expected_provider" ]] || {
        ci_die "Installed provider was not loaded as $expected_provider"
        exit 1
    }
fi

timeout --kill-after=5s 45s runuser -u qake-smoke -- env HOME=/home/qake-smoke QT_QPA_PLATFORM=xcb dbus-run-session -- xvfb-run -a bash /ci/ci-window-smoke.sh
echo "PASS: $variant package set installed, provider-probed and opened QakeTerm $version on $distro/$arch"
