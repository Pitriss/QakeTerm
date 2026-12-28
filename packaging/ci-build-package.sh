#!/usr/bin/env bash
set -euo pipefail
# Run inside the prepared native build image. /src is an immutable git export.
source /src/packaging/ci-common.sh
[[ $# == 2 ]] || { ci_die 'Usage: ci-build-package.sh ARCH TAG'; exit 2; }
arch=$1 tag=$2
ci_check_platform debian13 "$arch"
mkdir -p /build/qaketerm /out /ccache
cp -a /src/. /build/qaketerm/
cd /build/qaketerm
version=$(ci_validate_release_version "$tag")
[[ "$(dpkg-parsechangelog --show-field Distribution)" == trixie ]]
dpkg-checkbuilddeps
export QT_QPA_PLATFORM=offscreen CTEST_OUTPUT_ON_FAILURE=1 LANG=C.UTF-8 LC_ALL=C.UTF-8
export CCACHE_DIR=/ccache CCACHE_BASEDIR=/build/qaketerm CCACHE_MAXSIZE=512M CCACHE_COMPILERCHECK=content
export CMAKE_CXX_COMPILER_LAUNCHER=ccache
export DEB_BUILD_OPTIONS="parallel=$(nproc) noautodbgsym"
ccache --zero-stats
dpkg-buildpackage -b -us -uc
ccache --show-stats
ccache --cleanup

packages=(
    qaketerm
    qaketerm-provider-rdp
    qaketerm-provider-vnc
    qaketerm-provider-scrcpy
    qaketerm-provider-vmrc
    qaketerm-provider-ssh
)
artifacts=()
for name in "${packages[@]}"; do
    package="/build/${name}_${version}_${arch}.deb"
    [[ -f "$package" && ! -L "$package" ]] || { ci_die "Expected package missing: $package"; exit 1; }
    [[ "$(dpkg-deb -f "$package" Package)" == "$name" ]]
    [[ "$(dpkg-deb -f "$package" Version)" == "$version" ]]
    [[ "$(dpkg-deb -f "$package" Architecture)" == "$arch" ]]
    dpkg-deb --info "$package"
    install -m 0644 "$package" /out/
    artifacts+=("${package##*/}")
done
(
    cd /out
    sha256sum "${artifacts[@]}" > "SHA256SUMS-${arch}"
)
echo "PASS: Debian 13/$arch built and tested ${#packages[@]} packages for $version"
