# Managed scrcpy runtime

The optional `qaketerm-provider-scrcpy` Debian package does not bundle scrcpy.
It depends on the system `adb` package and can use a system, custom or
QakeTerm-managed scrcpy executable.

QakeTerm-managed runtimes are built by `.github/workflows/scrcpy-runtime.yml`
from an exact upstream Genymobile scrcpy release tag and commit. They are
QakeTerm-maintained builds, not official Genymobile binaries. The same build
recipe is used natively on amd64 and arm64.

Runtime releases use a separate tag namespace:

```
scrcpy-runtime-v<scrcpy-version>-<qaketerm-runtime-revision>
```

For example, `scrcpy-runtime-v5.1-1` builds:

```
qaketerm-scrcpy-runtime-5.1-1-linux-amd64.tar.gz
qaketerm-scrcpy-runtime-5.1-1-linux-arm64.tar.gz
```

Each archive contains the portable scrcpy client, the matching official
`scrcpy-server`, the scrcpy license, build provenance, source pins and
third-party license material. ADB is deliberately excluded and is resolved
from the host system.

The source pin lives in `packaging/scrcpy-runtime.conf`. Updating scrcpy is an
explicit source change: update the upstream version/tag/commit and server URL
and SHA-256 together, review the dependency versions pinned by upstream, then
create the corresponding runtime tag.

The runtime build uses upstream's pinned dependency build scripts for SDL,
dav1d, FFmpeg and libusb, but reproduces the Linux client build locally so it
does not copy the x86_64 Android platform-tools payload into the arm64 archive.
The resulting ELF architecture and shared-library resolution are checked before
an archive is published.

The QakeTerm provider UI should treat the managed runtime as one selectable
source. On amd64 it may additionally offer the official Genymobile Linux build;
on arm64 that choice remains unavailable until upstream publishes a matching
Linux arm64 artifact. Custom and system executable choices remain independent
of managed runtime releases.
