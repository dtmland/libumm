# Release checklist

Use this before tagging a libumm release. The tag-triggered workflow is
`.github/workflows/release.yml` (session 34, decision **P1**).

## 0.3.0 preparation evidence — 2026-12-02

The release candidate at `1e20a3a3594ee2b77cbebb23a9aad6612e72644d` passed
the following checks; subsequent preparation changes are documentation-only:

- S1d is owner-confirmed as recorded below. Header macros, CMake and runtime
  version agree on `0.3.0`; pre-1.0 `SOVERSION` is `0.3`.
- [CI with Tier B enabled](https://github.com/dtmland/libumm/actions/runs/46917741414)
  passed all six jobs: the three-OS default matrix, TSan, shared Exiv2 and
  Tier B. Default jobs passed all 54 CTests; Tier B passed all 57.
- [Release dry-run](https://github.com/dtmland/libumm/actions/runs/46917163890/attempts/2)
  passed the static three-OS builds, corresponding-source job and checksum
  assembly. The initial Windows attempt failed after a Chocolatey HTTP 503
  left ffmpeg unavailable; retry succeeded without changing dependency pins.
- The downloaded `release-dist` contains all seven required archives plus
  `SHA256SUMS`. `sha256sum -c SHA256SUMS` passed for every archive. All three
  binary archives were inspected for headers, static library, CMake package,
  notices, license texts, acquisition helpers and documentation. Corresponding
  source hashes match the manifest; contract tests establish that the manifest
  and third-party notices match the pins. The source archive and generated
  release notes were also checked, including the confirmed S1d statement.
- The owner accepted the implemented scope with disclosed limitations; see
  [session 77](implementation/77-feature-request-1-verification.md#release-disposition--2026-12-02).

**Handoff:** merge the preparation PR into `main` and wait for CI on that
merged commit to pass **before** creating and pushing `v0.3.0`. No tag or
GitHub release is created by this preparation. The tag workflow will build
fresh assets; verify those actual draft assets again under sections 4–5
before publishing, then perform section 6's audit within a day.

## 1. Owner license confirmation (S1d)

Decision **S1d** is **confirmed by the owner on 2026-12-02**: libumm's own
source is Apache-2.0, and combined binaries containing Exiv2 are conveyed
under GPL-3.0 (P1/P2). The existing Apache-2.0 `LICENSE` remains unchanged;
`NOTICE.md` records the confirmation. The owner-confirmation gate is settled.

Binary artifacts that include the Exiv2 backend are conveyed under **GPL-3.0**
with either static or dynamic linkage; libumm's own source remains
Apache-2.0. See
[docs/analysis/2026-09-29-stage-10-review-release-and-licensing.md](analysis/2026-09-29-stage-10-review-release-and-licensing.md)
decision **P1**.
The [license compatibility rationale](analysis/2026-12-02-license-compatibility-rationale.md)
records the owner's S1d confirmation and explains the Apache/GPLv3 basis
and AGPL/process-boundary qualifications.

## 2. Version bump (session 30 / `docs/abi-policy.md`)

Keep these identical; contract tests fail if they drift:

1. `UMM_VERSION_MAJOR` / `MINOR` / `PATCH` in `include/umm/version.hpp`
   (normative).
2. `project(libumm VERSION x.y.z)` in `CMakeLists.txt`.
3. Runtime `umm::version()` (reads the header macros).

Pre-1.0, a source-API break bumps **minor**. Patch is fixes only. Library
semver does not encode IPTC/ExifTool/Exiv2 versions (`Registry::standards()`).
`SOVERSION` follows `docs/abi-policy.md`.

After the bump, configure and build the default preset with both backends
required, then run:

```sh
ctest --preset default -R '^consumer_install$' --output-on-failure
```

This checks that the installed CMake package accepts a compatible consumer and
rejects an incompatible version series and a newer patch; the incompatible
versions are derived from the project version. The regular CI matrix runs the
same test and must pass before tagging.

## 3. Tag procedure

1. Complete the bump on `main` with green CI (`.github/workflows/ci.yml`).
2. Confirm S1d and that `THIRD-PARTY-NOTICES.md` / `tools/build/corresponding-source.json`
   still match `tools/build/backends.env`.
3. Tag `vX.Y.Z` matching `UMM_VERSION_*` exactly (example: version `0.1.0` →
   `v0.1.0`). The release workflow fails if they disagree.
4. Push the tag **without** creating a GitHub Release in the UI first. A UI
   release binds the tag and GitHub only shows auto-generated source archives
   until artifacts are uploaded. The workflow now uploads onto an existing tag
   release when one is already there; if none exists it opens a **draft** with
   the three-OS binaries, corresponding source, and `SHA256SUMS`. Do not use
   `*-latest` runners or a shared-Exiv2 (`UMM_EXIV2_SHARED`) artifact; default
   static three-OS builds only.

A `workflow_dispatch` run is a **dry-run**: it builds artifacts and
`SHA256SUMS` but does **not** create a GitHub release.

## 4. Artifact verification

The draft release (or the dry-run `release-dist` artifact) must contain:

- Per-OS binary archives `libumm-<version>-<os>.tar.gz` for `ubuntu-24.04`,
  `windows-2025`, and `macos-15`. Each archive includes headers, the library,
  CMake package files, `LICENSE`, `NOTICE.md`, `THIRD-PARTY-NOTICES.md`,
  `licenses/`, `tools/get-exiftool/` (`install.sh`, `install.ps1`,
  `backends.env`), `docs/abi-policy.md`, and `README.md`.
- Corresponding-source tarballs for Exiv2, Expat, and zlib (pinned URLs and
  SHA-256 from `tools/build/corresponding-source.json`).
- `libumm-<version>-src.tar.gz` (Apache-2.0 source).
- `SHA256SUMS` covering every other asset.

Spot-check:

```sh
sha256sum -c SHA256SUMS
tar -tzf libumm-*-ubuntu-24.04.tar.gz | grep tools/get-exiftool/install.sh
```

Corresponding-source SHA-256 values must match `backends.env` /
`cmake/LibummExiv2.cmake` byte-for-byte. The workflow never uploads release
archives if tests fail (`needs` on the green matrix; no `if: always()` on
asset uploads).

`test_track_match` in the default matrix covers `matchTrack` + `umm::write`
location write-back on JPEG, MP4, and MOV (session 26 cut line, closed here).

## 5. Publish the draft

1. Read the generated notes: libumm version, standards versions, backend pins,
   and the P1 GPL-3.0 / Apache-2.0 statement. Confirm the three-OS binary
   archives, corresponding source, `libumm-*-src.tar.gz`, and `SHA256SUMS` are
   attached as release assets (not only GitHub's auto-generated Source code
   zip/tarball).
2. Confirm S1d is settled.
3. If the workflow created a draft, mark the GitHub release as published. If
   artifacts were uploaded onto an already-published tag release, verify the
   assets on that release instead.

## 6. Post-release pin audit

Within a day of publishing, re-hash the attached corresponding-source archives
against `tools/build/corresponding-source.json`. If a pin is bumped later,
regenerate that manifest with `tools/build/generate_corresponding_source.py`
**before** the next tag; do not edit the JSON by hand.

Package-manager publication (vcpkg/Conan/Homebrew), code signing, and an
Exiv2-free "core" artifact are out of scope (P1 option 3, unscheduled).
