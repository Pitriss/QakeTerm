#!/usr/bin/env bash
set -euo pipefail

[[ $# == 4 ]] || { echo 'Usage: scrcpy-runtime-build.sh ARCH RUNTIME_TAG OUTPUT_DIR WORK_DIR' >&2; exit 2; }
arch=$1
runtime_tag=$2
out=$3
work=$4
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=/dev/null
source "$here/scrcpy-runtime.conf"

case "$arch" in amd64|arm64) ;; *) echo "Unsupported architecture: $arch" >&2; exit 2 ;; esac
[[ "$(dpkg --print-architecture)" == "$arch" ]] || { echo "Container architecture does not match $arch" >&2; exit 1; }
expected_tag="scrcpy-runtime-v${SCRCPY_VERSION}-${SCRCPY_RUNTIME_REVISION}"
[[ "$runtime_tag" == "$expected_tag" ]] || { echo "Runtime tag $runtime_tag does not match $expected_tag" >&2; exit 1; }

rm -rf "$work/src" "$work/build" "$work/package"
mkdir -p "$work" "$out"
git init -q "$work/src"
git -C "$work/src" remote add origin "$SCRCPY_REPOSITORY"
git -C "$work/src" fetch --depth 1 origin "refs/tags/${SCRCPY_TAG}:refs/tags/${SCRCPY_TAG}"
git -C "$work/src" checkout -q --detach "$SCRCPY_TAG"
actual_commit=$(git -C "$work/src" rev-parse HEAD)
[[ "$actual_commit" == "$SCRCPY_COMMIT" ]] || { echo "Unexpected scrcpy commit: $actual_commit" >&2; exit 1; }

if [[ -n "${SCRCPY_DEPS_CACHE:-}" ]]; then
    mkdir -p "$SCRCPY_DEPS_CACHE"
    rm -rf "$work/src/app/deps/work"
    ln -s "$SCRCPY_DEPS_CACHE" "$work/src/app/deps/work"
fi

cd "$work/src"
app/deps/sdl.sh linux native static
app/deps/dav1d.sh linux native static
app/deps/ffmpeg.sh linux native static
app/deps/libusb.sh linux native static

_DEPS_INSTALL_DIR="$PWD/app/deps/work/install/linux-native-static"
_SYSTEM_PC_DIR="$work/system-pkgconfig"
mkdir -p "$_SYSTEM_PC_DIR"
for pc in libdrm libva libva-drm; do
    pc_dir=$(pkg-config --variable=pcfiledir "$pc")
    ln -sf "$pc_dir/$pc.pc" "$_SYSTEM_PC_DIR/"
done
unset PKG_CONFIG_PATH
export PKG_CONFIG_LIBDIR="$_DEPS_INSTALL_DIR/lib/pkgconfig:$_SYSTEM_PC_DIR"

meson setup "$work/build" \
    -Dc_args="-I$_DEPS_INSTALL_DIR/include" \
    -Dc_link_args="-L$_DEPS_INSTALL_DIR/lib" \
    --buildtype=release --strip -Db_lto=true \
    -Dcompile_server=false -Dportable=true -Dstatic=true
ninja -C "$work/build"

wget -q "$SCRCPY_SERVER_URL" -O "$work/scrcpy-server"
printf '%s  %s\n' "$SCRCPY_SERVER_SHA256" "$work/scrcpy-server" | sha256sum --check --status

runtime_name="qaketerm-scrcpy-runtime-${SCRCPY_VERSION}-${SCRCPY_RUNTIME_REVISION}-linux-${arch}"
runtime_dir="$work/package/$runtime_name"
mkdir -p "$runtime_dir/licenses"
install -m 0755 "$work/build/app/scrcpy" "$runtime_dir/scrcpy"
install -m 0644 "$work/scrcpy-server" "$runtime_dir/scrcpy-server"
install -m 0644 LICENSE "$runtime_dir/LICENSE.scrcpy"

machine=$(readelf -h "$runtime_dir/scrcpy" | sed -n 's/^ *Machine: *//p')
case "$arch:$machine" in
    amd64:*X86-64*|amd64:*x86-64*|arm64:*AArch64*) ;;
    *) echo "Unexpected ELF machine for $arch: $machine" >&2; exit 1 ;;
esac
if ldd "$runtime_dir/scrcpy" 2>&1 | grep -q 'not found'; then
    ldd "$runtime_dir/scrcpy" >&2
    echo 'scrcpy has unresolved shared libraries' >&2
    exit 1
fi
"$runtime_dir/scrcpy" --version
[[ ! -e "$runtime_dir/adb" ]] || { echo 'Managed runtime must not bundle adb' >&2; exit 1; }

cat > "$runtime_dir/BUILD-INFO" <<INFO
scrcpy_version=$SCRCPY_VERSION
scrcpy_tag=$SCRCPY_TAG
scrcpy_commit=$SCRCPY_COMMIT
qaketerm_runtime_revision=$SCRCPY_RUNTIME_REVISION
architecture=$arch
build_distribution=Debian 13 (trixie)
portable=true
static_dependencies=true
adb=bundled-no; use system adb
INFO

cat > "$runtime_dir/SOURCES.lock" <<SOURCES
scrcpy $SCRCPY_VERSION $SCRCPY_REPOSITORY $SCRCPY_COMMIT
scrcpy-server $SCRCPY_VERSION $SCRCPY_SERVER_URL $SCRCPY_SERVER_SHA256
SOURCES
for dep in sdl dav1d ffmpeg libusb; do
    script="app/deps/${dep}.sh"
    dep_version=$(sed -n 's/^VERSION=//p' "$script" | head -n1 | tr -d '"')
    dep_url=$(sed -n 's/^URL=//p' "$script" | head -n1 | tr -d '"')
    dep_url=${dep_url//'${VERSION}'/$dep_version}
    dep_url=${dep_url//'$VERSION'/$dep_version}
    dep_sha=$(sed -n 's/^SHA256SUM=//p' "$script" | head -n1 | tr -d '"')
    printf '%s %s %s %s\n' "$dep" "$dep_version" "$dep_url" "$dep_sha" >> "$runtime_dir/SOURCES.lock"
done

cat > "$runtime_dir/THIRD-PARTY-NOTICES" <<'NOTICE'
This archive is built by QakeTerm CI from the unmodified Genymobile scrcpy
source revision listed in BUILD-INFO. It is not an official Genymobile binary.
The client is linked with third-party components built by scrcpy's pinned
upstream dependency scripts. Exact source pins are recorded in SOURCES.lock.
QakeTerm does not bundle adb in this archive; use the system adb executable.
NOTICE

copy_license() {
    local src=$1 dst=$2
    [[ -f "$src" ]] && install -m 0644 "$src" "$runtime_dir/licenses/$dst"
}
copy_license app/deps/work/sources/sdl-3.4.22/LICENSE.txt SDL3-LICENSE.txt
copy_license app/deps/work/sources/dav1d-1.5.5/COPYING dav1d-COPYING
copy_license app/deps/work/sources/ffmpeg-9.1/LICENSE.md FFmpeg-LICENSE.md
copy_license app/deps/work/sources/ffmpeg-9.1/COPYING.LGPLv2.1 FFmpeg-COPYING.LGPLv2.1
copy_license app/deps/work/sources/ffmpeg-9.1/COPYING.LGPLv3 FFmpeg-COPYING.LGPLv3
copy_license app/deps/work/sources/libusb-1.0.30/COPYING libusb-COPYING

source_date_epoch=$(git show -s --format=%ct HEAD)
archive="$runtime_name.tar.gz"
tar --sort=name --mtime="@$source_date_epoch" --owner=0 --group=0 --numeric-owner -C "$work/package" -cf - "$runtime_name" | gzip -n -9 > "$out/$archive"
(
    cd "$out"
    sha256sum "$archive" > "$archive.sha256"
)
echo "PASS: built $out/$archive"
