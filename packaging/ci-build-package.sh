#!/usr/bin/env bash
set -euo pipefail
# Run inside the prepared native build image. /src is an immutable git export.
source /src/packaging/ci-common.sh
[[ $# == 3 ]] || { ci_die 'Usage: ci-build-package.sh DISTRO ARCH TAG'; exit 2; }
distro=$1 arch=$2 tag=$3
ci_check_platform "$distro" "$arch"
mkdir -p /build/qaketerm /out /ccache
cp -a /src/. /build/qaketerm/
cd /build/qaketerm
source_version=$(ci_validate_release_version "$tag")
version=$(ci_package_version "$distro" "$source_version")
codename=$(ci_codename "$distro")
# Only this temporary build copy receives the distribution-specific revision.
sed -i "1s/^qaketerm ([^)]*) [^;]*;/qaketerm ($version) $codename;/" debian/changelog
[[ "$(dpkg-parsechangelog --show-field Version)" == "$version" ]]
[[ "$(dpkg-parsechangelog --show-field Distribution)" == "$codename" ]]
dpkg-checkbuilddeps
export QT_QPA_PLATFORM=offscreen CTEST_OUTPUT_ON_FAILURE=1 LANG=C.UTF-8 LC_ALL=C.UTF-8
export CCACHE_DIR=/ccache CCACHE_BASEDIR=/build/qaketerm CCACHE_MAXSIZE=512M CCACHE_COMPILERCHECK=content
export CMAKE_CXX_COMPILER_LAUNCHER=ccache
export DEB_BUILD_OPTIONS="parallel=$(nproc) noautodbgsym"
ccache --zero-stats
dpkg-buildpackage -b -us -uc
ccache --show-stats
ccache --cleanup
package="/build/qaketerm_${version}_${arch}.deb"
[[ -f "$package" ]] || { ci_die "Expected package missing: $package"; exit 1; }
[[ "$(dpkg-deb -f "$package" Package)" == qaketerm ]]
[[ "$(dpkg-deb -f "$package" Version)" == "$version" ]]
[[ "$(dpkg-deb -f "$package" Architecture)" == "$arch" ]]
dpkg-deb --info "$package"
install -m 0644 "$package" /out/
(cd /out && sha256sum "${package##*/}" > "SHA256SUMS-${distro}-${arch}")
echo "PASS: $distro/$arch built and tested $version"
