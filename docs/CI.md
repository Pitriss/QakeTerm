# Native release packages

The release workflow (`.github/workflows/ci.yml`) runs only for version tags
`vMAJOR.MINOR.PATCH`. A push to `main` does not duplicate the release build.
Run `bash tools/ci/check.sh` locally before committing or tagging.

All four builds are required for publication:

| Distribution | Architecture | Native runner | Package revision suffix |
| --- | --- | --- | --- |
| Debian 13 (Trixie) | amd64 | ubuntu-24.04 | +deb13 |
| Debian 13 (Trixie) | arm64 | ubuntu-24.04-arm | +deb13 |
| Devuan 6 (Excalibur) | amd64 | ubuntu-24.04 | +devuan6 |
| Devuan 6 (Excalibur) | arm64 | ubuntu-24.04-arm | +devuan6 |

## Prepare build images once

On `main`, run `gh workflow run build-images.yml --ref main` and wait for its
four jobs to succeed before pushing a new release tag. The workflow reuses
existing images if present. It does not compile QakeTerm. Force a refresh with
`gh workflow run build-images.yml --ref main -f refresh=true` after security
updates, or when a new set of build dependencies is needed.

Images are stored in `ghcr.io/<owner>/qaketerm-build`, separately by distro,
architecture and SHA256 of `packaging/Dockerfile.build`, `packaging/ci-bases.txt`
and `debian/control`. A source-only change or new version tag does not change
the recipe key. Changes to dependencies require a corresponding Dockerfile
update and preparation of the new images. The release workflow only pulls
prepared images; it never installs the compiler environment on each tag.
A missing image is a hard failure with instructions to prepare it.

The Devuan base is the community multi-architecture `arfshl/devuan:excalibur`
image pinned to the index digest in `packaging/ci-bases.txt`. Update the pinned
reference deliberately when refreshing the base. Debian uses `debian:trixie`.
Distribution and architecture are checked inside the build and smoke-test
containers. Images are linked to this repository by an OCI source label; GitHub
Actions must have access to the GHCR package. Native ARM64 jobs use public
GitHub-hosted arm64 runners and do not install QEMU.

Each build uses a 512 MiB ccache, isolated by distro, architecture and actual
build image ID. Since GitHub Actions cache scope does not reliably span distinct
release tags, cache directories are saved as workflow artifacts for 30 days and
restored from previous tag-triggered runs of this workflow. Cache restoration
or upload failure does not invalidate a correct build.

## Build and installation checks

The release workflow verifies the tag, CMake version and Debian changelog agree.
It exports the exact tagged Git tree, then runs `dpkg-buildpackage` with
CMake/CTest enabled. The distribution-specific suffix and suite are applied to
the changelog only in the temporary build copy; the source revision is not
modified. Package metadata and SHA256 checksums are checked before upload.

A clean container of the matching distribution installs the produced package
and its runtime dependencies with apt. It checks dpkg metadata, the executable,
the desktop file and `ldd`, and starts the installed QakeTerm under Xvfb with a
fresh non-root account and D-Bus session. The smoke test requires a visible main
window and a running process. This tests installation and startup, not the
KWin-specific interaction of Quake mode or the correctness of every desktop
feature. Only this runtime smoke environment is provisioned on every release.

Artifacts are named `qaketerm-debian13-amd64`, `qaketerm-debian13-arm64`,
`qaketerm-devuan6-amd64`, and `qaketerm-devuan6-arm64`. The final job verifies all
four packages again and publishes them with separate SHA256SUMS files as GitHub
release assets. For example, the first release has these package names:

- `qaketerm_0.1.0-1+deb13_amd64.deb`
- `qaketerm_0.1.0-1+deb13_arm64.deb`
- `qaketerm_0.1.0-1+devuan6_amd64.deb`
- `qaketerm_0.1.0-1+devuan6_arm64.deb`

Install the matching file with `sudo apt install ./qaketerm_....deb`. No systemd
or mandatory KDE Frameworks dependency is introduced. Qt DBus is supplied by
`qt6-base-dev`, and `libx11-dev` and `libxcb1-dev` enable the X11 backend and
per-monitor work-area calculation.

A successful local build or tag push is not proof of a successful hosted
release. Check the actual four package jobs and final publication job.
