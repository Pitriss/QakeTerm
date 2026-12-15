#!/usr/bin/env bash
# Shared build/installation checks. Source this file; it does not change cwd.
ci_die() { printf 'ERROR: %s\n' "$*" >&2; return 1; }

ci_check_distro() {
    case "$1" in debian13|devuan6) ;; *) ci_die "Unsupported distribution: $1" ;; esac
}

ci_check_arch() {
    case "$1" in amd64|arm64) ;; *) ci_die "Unsupported architecture: $1" ;; esac
}

ci_base_image() {
    ci_check_distro "$1" || return
    local here image
    here=$(dirname -- "${BASH_SOURCE[0]}")
    image=$(awk -v distro="$1" '$1 == distro {print $2}' "$here/ci-bases.txt")
    [[ -n "$image" && "$image" != *$'\n'* ]] || { ci_die "Invalid base image for $1"; return 1; }
    printf '%s\n' "$image"
}

ci_image_ref() {
    ci_check_distro "$1" || return
    ci_check_arch "$2" || return
    local root digest owner
    root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
    digest=$(cd "$root" && sha256sum packaging/Dockerfile.build packaging/ci-bases.txt debian/control | sha256sum | cut -d' ' -f1) || return
    [[ "$digest" =~ ^[0-9a-f]{64}$ ]] || { ci_die 'Invalid build recipe digest'; return 1; }
    owner=${GITHUB_REPOSITORY_OWNER:-Pitriss}
    owner=${owner,,}
    [[ "$owner" =~ ^[a-z0-9][a-z0-9-]*$ ]] || { ci_die 'Invalid registry owner'; return 1; }
    printf 'ghcr.io/%s/qaketerm-build:%s-%s-%s\n' "$owner" "$1" "$2" "$digest"
}

ci_codename() {
    case "$1" in debian13) echo trixie ;; devuan6) echo excalibur ;; *) ci_die "Unsupported distribution: $1" ;; esac
}

ci_check_platform() {
    ci_check_distro "$1" || return
    ci_check_arch "$2" || return
    local expected_id expected_version expected_codename
    case "$1" in
        debian13) expected_id=debian; expected_version=13 ;;
        devuan6) expected_id=devuan; expected_version=6 ;;
    esac
    expected_codename=$(ci_codename "$1")
    # Do not let a wrong base or foreign architecture silently produce a package.
    (
        . /etc/os-release
        [[ "${ID:-}" == "$expected_id" ]] || { ci_die "Expected $expected_id, found ${ID:-unknown}"; exit 1; }
        [[ "${VERSION_ID:-}" == "$expected_version" || "${VERSION_ID:-}" == "$expected_version".* ]] || { ci_die "Expected release $expected_version, found ${VERSION_ID:-unknown}"; exit 1; }
        if [[ -n "${VERSION_CODENAME:-}" ]]; then
            [[ "$VERSION_CODENAME" == "$expected_codename" ]] || { ci_die "Expected $expected_codename, found $VERSION_CODENAME"; exit 1; }
        fi
        [[ "$(dpkg --print-architecture)" == "$2" ]] || ci_die "Container architecture is not $2"
    )
}

ci_package_version() {
    ci_check_distro "$1" || return
    [[ "$2" =~ ^[0-9]+\.[0-9]+\.[0-9]+-[0-9]+$ ]] || { ci_die "Unexpected source package version: $2"; return 1; }
    case "$1" in debian13) printf '%s+deb13\n' "$2" ;; devuan6) printf '%s+devuan6\n' "$2" ;; esac
}

ci_validate_release_version() {
    local tag="$1" upstream version distribution
    [[ "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]] || { ci_die "Invalid release tag: $tag"; return 1; }
    upstream=$(sed -nE 's/^[[:space:]]*VERSION ([0-9]+\.[0-9]+\.[0-9]+)[[:space:]]*$/\1/p' CMakeLists.txt)
    version=$(dpkg-parsechangelog --show-field Version)
    distribution=$(dpkg-parsechangelog --show-field Distribution)
    [[ "v$upstream" == "$tag" ]] || { ci_die "CMake version $upstream does not match $tag"; return 1; }
    [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+-[0-9]+$ && "${version%-*}" == "$upstream" ]] || { ci_die "Changelog version $version does not match $tag"; return 1; }
    [[ "$distribution" != UNRELEASED ]] || { ci_die 'Debian changelog is UNRELEASED'; return 1; }
    printf '%s\n' "$version"
}
