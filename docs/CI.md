# Continuous integration and Debian packages

The GitHub Actions workflow runs for pushes to `main`, pull requests, version
tags (`v*`) and manual dispatch.

The Debian 13 matrix contains two container architectures:

- `amd64` (`linux/amd64`)
- `arm64` (`linux/arm64`)

The ARM64 job uses QEMU user-mode emulation on the GitHub-hosted runner. Each job
installs the Debian build dependencies, runs the debhelper/CMake build and CTest
suite through `dpkg-buildpackage`, installs the resulting package in the
matching Debian container, verifies the executable, desktop entry, architecture
and dynamic-library dependencies, and uploads the `.deb` as a workflow artifact.
Artifacts are named `qaketerm-debian13-amd64` and `qaketerm-debian13-arm64`.

The package remains a standalone Qt 6 / QTermWidget application. Global shortcut registration uses XGrabKey on X11 and the XDG Desktop Portal
over Qt D-Bus on Wayland. Qt DBus is part of the Debian `qt6-base-dev` build
dependency; `libx11-dev` supplies the optional X11 build backend. No mandatory
KDE Frameworks dependency is introduced.

A successful local build does not prove that hosted amd64 and arm64 jobs have
passed. Verify the actual GitHub Actions run before publishing a release.
