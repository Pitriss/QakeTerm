#!/usr/bin/env bash
# Prepare the exact recipe image on a native runner, reusing it when available.
set -euo pipefail
[[ $# == 2 ]] || { echo "Usage: $0 ARCH REFRESH" >&2; exit 2; }
ARCH=$1
REFRESH=$2
[[ "$REFRESH" == true || "$REFRESH" == false ]] || { echo "Invalid refresh flag" >&2; exit 2; }
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
source packaging/ci-common.sh
ci_check_arch "$ARCH"
image=$(ci_image_ref "$ARCH")
base=$(ci_base_image debian13)
printf '%s' "$GH_TOKEN" | docker login ghcr.io -u "$GITHUB_ACTOR" --password-stdin
publish=false
if [[ "$REFRESH" != true ]] && docker pull "$image"; then
  echo "Reusing $image"
else
  context=$(mktemp -d "$RUNNER_TEMP/qaketerm-image.XXXXXX")
  trap 'rm -rf -- "$context"' EXIT
  cp packaging/Dockerfile.build "$context/Dockerfile"
  cp packaging/libvncserver.conf "$context/libvncserver.conf"
  cp debian/control "$context/control"
  docker build --pull --no-cache --build-arg "BASE_IMAGE=$base" \
    --label "org.opencontainers.image.source=$GITHUB_SERVER_URL/$GITHUB_REPOSITORY" \
    --label "org.opencontainers.image.revision=$GITHUB_SHA" \
    --tag "$image" "$context"
  publish=true
fi
test "$(docker image inspect --format '{{.Architecture}}' "$image")" = "$ARCH"
docker run --rm -v "$PWD/packaging:/ci:ro" -v "$PWD/debian/control:/ci-control:ro" "$image" bash -euc '
  source /ci/ci-common.sh
  ci_check_platform "$1" "$2"
  command -v cmake
  command -v ccache
  command -v dpkg-buildpackage
  test -f /opt/qaketerm/libvncserver-src/CMakeLists.txt
  dpkg-checkbuilddeps /ci-control
' bash debian13 "$ARCH"
if [[ "$publish" == true ]]; then
  docker push "$image"
fi
printf 'Ready: `%s`\n' "$image" >> "$GITHUB_STEP_SUMMARY"
