#!/usr/bin/env bash
set -euo pipefail
# Run in a clean distro base image, not the compiler image.
source /ci/ci-common.sh
[[ $# == 3 ]] || { ci_die 'Usage: ci-install-test.sh DISTRO ARCH SOURCE_VERSION'; exit 2; }
distro=$1 arch=$2
ci_check_platform "$distro" "$arch"
version=$3
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+-[0-9]+$ ]] || { ci_die "Invalid package version: $version"; exit 1; }
package="/packages/qaketerm_${version}_${arch}.deb"
(cd /packages && sha256sum --check "SHA256SUMS-${arch}")
[[ -f "$package" ]]
[[ "$(dpkg-deb -f "$package" Package)" == qaketerm ]]
[[ "$(dpkg-deb -f "$package" Version)" == "$version" ]]
[[ "$(dpkg-deb -f "$package" Architecture)" == "$arch" ]]
export DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8 LC_ALL=C.UTF-8
apt-get update
apt-get install -y --no-install-recommends "$package" xvfb xauth xdotool dbus-x11 fonts-dejavu-core
[[ "$(dpkg-query -W -f='${Version}' qaketerm)" == "$version" ]]
[[ "$(dpkg-query -W -f='${Architecture}' qaketerm)" == "$arch" ]]
if [[ "$distro" == devuan6 ]]; then
    # The package must be usable without installing the systemd init system.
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
case "$ldd_output" in *'not found'*) ci_die 'Missing shared libraries'; exit 1 ;; esac
useradd --create-home --shell /bin/bash qake-smoke
# Use a fresh non-root account and an actual X11 Qt platform, not the build tree.
timeout --kill-after=5s 45s runuser -u qake-smoke -- env HOME=/home/qake-smoke QT_QPA_PLATFORM=xcb dbus-run-session -- xvfb-run -a bash /ci/ci-window-smoke.sh
echo "PASS: installed and opened QakeTerm $version on $distro/$arch"
