# Native release packages

The release workflow (`.github/workflows/ci.yml`) runs only for version tags
`vMAJOR.MINOR.PATCH`. A push to `main` does not duplicate the release build.
Run `bash tools/ci/check.sh` locally before committing or tagging.

QakeTerm has no init-system integration or mandatory systemd dependency.
Devuan 6 (Excalibur) is based on Debian 13 (Trixie). Build once per architecture,
and verify the *same* binary package on both distributions:

| Architecture | Native runner | Build system | Installation tests |
| --- | --- | --- | --- |
| amd64 | ubuntu-24.04 | Debian 13 | Debian 13, Devuan 6 |
| arm64 | ubuntu-24.04-arm | Debian 13 | Debian 13, Devuan 6 |

No QEMU, cross-compilation, separate Devuan package, distribution suffix,
or repeated compiler-environment installation is needed. Compatibility is
confirmed by installation and startup tests rather than assumed from the
shared distribution base.

## Prepare two build images once

After reviewing the changes and pushing them to `main`, explicitly start the
image preparation workflow:

```sh
gh workflow run build-images.yml --ref main
```

Wait for both image jobs to succeed before pushing a release tag. The workflow
reuses existing images and does not compile QakeTerm. Force a refresh with
`gh workflow run build-images.yml --ref main -f refresh=true` after security
updates or when needed. Images are stored in `ghcr.io/<owner>/qaketerm-build`,
keyed by architecture, Debian base, `packaging/Dockerfile.build` and
`debian/control`. A source-only change or new version tag does not invalidate
the image. A missing image fails the release build with preparation instructions.
GitHub Actions needs access to the GHCR package.

Each build uses a 512 MiB ccache isolated by architecture and actual image ID.
Caches are restored from artifacts of previous tag-triggered runs of this
workflow (30-day retention). Cache restoration or upload failure is non-fatal.

## Build and installation checks

The package job exports the exact tagged Git tree and validates the tag,
CMake version and Debian changelog. It runs `dpkg-buildpackage` with CTest
enabled and verifies the architecture, version and package name. There is no
rewrite of the source changelog to create distribution-specific variants.

Two separate clean runtime containers install the resulting identical `.deb`
with apt, check package metadata and dynamic dependencies, and launch the
installed program under Xvfb as a fresh non-root user. The Devuan test also
checks that the systemd init packages have not been installed. The `.deb`
is mounted read-only and its SHA256 checksum is checked in both containers
and again before upload. This tests installation and startup, not the
KWin-specific interaction of Quake mode. Only runtime dependencies and smoke
test tools are installed per release; compiler environments are reused.

The Devuan runtime smoke test uses the community multi-architecture
`arfshl/devuan:excalibur` image pinned in `packaging/ci-bases.txt`.
Debian uses `debian:trixie`. Distribution and architecture are checked at
runtime. Review the pinned image reference when refreshing it.

## Release assets

Both architecture jobs must pass before the `publish` job runs. It downloads
`qaketerm-amd64` and `qaketerm-arm64` from the same workflow run, checks the
package name, version, architecture and exact SHA256 manifest, and verifies
that the remote tag still points to the built commit. It automatically creates
the GitHub Release with generated release notes and these four assets:

- `qaketerm_<version>_amd64.deb` and `SHA256SUMS-amd64`
- `qaketerm_<version>_arm64.deb` and `SHA256SUMS-arm64`

Use the same architecture-specific package on Debian 13 or Devuan 6.
Install it with `sudo apt install ./qaketerm_....deb`.

Creating commits, pushing branches and tags, and dispatching image preparation
remain explicit maintainer actions. Pushing a version tag authorizes automatic
publication; no manual artifact download or release command is needed. Only
the publishing job receives `contents: write`. It uses the repository Actions
token and refuses to replace an existing release. If a failed upload leaves a
draft, review and remove only that unpublished draft before retrying the
publication job. Never delete or move an existing release tag.

This workflow applies to future tags containing it. Older tagged workflows and
already published releases are not modified.
