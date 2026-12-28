#!/usr/bin/env bash
set -euo pipefail
# Run from the checked-out release tree, after both architecture jobs pass.
source "$(dirname -- "${BASH_SOURCE[0]}")/ci-common.sh"
[[ $# == 2 ]] || { ci_die 'Usage: ci-publish-release.sh TAG ARTIFACT_DIRECTORY'; exit 2; }
tag=$1
artifact_root=$2
: "${GITHUB_REPOSITORY:?GITHUB_REPOSITORY must be set}"
: "${GH_TOKEN:?GH_TOKEN must be set}"
version=$(ci_validate_release_version "$tag")
packages=(qaketerm qaketerm-provider-rdp qaketerm-provider-vnc qaketerm-provider-scrcpy qaketerm-provider-vmrc qaketerm-provider-ssh)
assets=()

for arch in amd64 arm64; do
    sums="SHA256SUMS-$arch"
    expected=()
    for name in "${packages[@]}"; do
        expected+=("${name}_${version}_${arch}.deb")
    done
    (
        cd "$artifact_root/$arch"
        [[ -f "$sums" && ! -L "$sums" ]] || { ci_die "Missing checksum manifest for $arch"; exit 1; }
        for package in "${expected[@]}"; do
            [[ -f "$package" && ! -L "$package" ]] || { ci_die "Missing package $package"; exit 1; }
            name=$(dpkg-deb -f "$package" Package)
            [[ "$package" == "${name}_${version}_${arch}.deb" ]] || { ci_die "Unexpected package filename: $package"; exit 1; }
            [[ "$(dpkg-deb -f "$package" Version)" == "$version" ]]
            [[ "$(dpkg-deb -f "$package" Architecture)" == "$arch" ]]
        done
        generated=$(mktemp)
        sha256sum "${expected[@]}" > "$generated"
        cmp -s -- "$sums" "$generated" || { rm -f "$generated"; ci_die "Checksum mismatch or unexpected manifest for $arch"; exit 1; }
        rm -f "$generated"
        echo "PASS: ${#expected[@]} package files and SHA256 manifest for $arch"
    )
    for package in "${expected[@]}"; do
        assets+=("$artifact_root/$arch/$package")
    done
    assets+=("$artifact_root/$arch/$sums")
done

commit=$(git rev-parse HEAD)
remote_commit=$(gh api "repos/$GITHUB_REPOSITORY/commits/$tag" --jq '.sha')
[[ "$remote_commit" == "$commit" ]] || { ci_die "Remote $tag does not match the built commit"; exit 1; }
if gh release view "$tag" --repo "$GITHUB_REPOSITORY" >/dev/null 2>&1; then
    ci_die "Release $tag already exists; refusing to modify it"
    exit 1
fi

gh release create "$tag" "${assets[@]}" --repo "$GITHUB_REPOSITORY" \
    --verify-tag --title "QakeTerm $tag" --generate-notes \
    --notes 'Native amd64 and arm64 core and optional provider packages. Every package set was install-tested on Debian 13 and Devuan 6; each provider was loaded through the installed QakeTerm plugin registry. SHA256 manifests are included.'
