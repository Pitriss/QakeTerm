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
assets=()

for arch in amd64 arm64; do
    package="qaketerm_${version}_${arch}.deb"
    sums="SHA256SUMS-$arch"
    (
        cd "$artifact_root/$arch"
        [[ -f "$package" && ! -L "$package" && -f "$sums" && ! -L "$sums" ]] || {
            ci_die "Missing or invalid artifact files for $arch"
            exit 1
        }
        # Require exactly the expected checksum entry. Never follow paths
        # supplied by a checksum manifest or upload arbitrary artifact files.
        cmp -s -- "$sums" <(sha256sum "$package") || {
            ci_die "Checksum mismatch or unexpected manifest for $arch"
            exit 1
        }
        [[ "$(dpkg-deb -f "$package" Package)" == qaketerm ]]
        [[ "$(dpkg-deb -f "$package" Version)" == "$version" ]]
        [[ "$(dpkg-deb -f "$package" Architecture)" == "$arch" ]]
        echo "PASS: $package metadata and SHA256"
    )
    assets+=("$artifact_root/$arch/$package" "$artifact_root/$arch/$sums")
done

# Refuse to publish binaries for a deleted or moved tag.
commit=$(git rev-parse HEAD)
remote_commit=$(gh api "repos/$GITHUB_REPOSITORY/commits/$tag" --jq '.sha')
[[ "$remote_commit" == "$commit" ]] || { ci_die "Remote $tag does not match the built commit"; exit 1; }

# Never overwrite an existing release or its assets. In particular, do not
# turn a manually maintained draft into a published release on a rerun.
if gh release view "$tag" --repo "$GITHUB_REPOSITORY" >/dev/null 2>&1; then
    ci_die "Release $tag already exists; refusing to modify it"
    exit 1
fi

# gh creates a draft, uploads the supplied assets and only then publishes it.
# --verify-tag prevents creation of a new tag by the publishing job.
gh release create "$tag" "${assets[@]}" --repo "$GITHUB_REPOSITORY" \
    --verify-tag --title "QakeTerm $tag" --generate-notes \
    --notes 'Native amd64 and arm64 packages. The same package bytes were install-tested on Debian 13 and Devuan 6. SHA256 manifests are included.'
