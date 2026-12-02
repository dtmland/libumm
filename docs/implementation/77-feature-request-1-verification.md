# Session 77 — v0.3.0 verification, doc audit, and release

## Goal

Close feature request 1: every acceptance criterion maps to a test, the docs claim nothing
untested, and the history and release notes are current.

## Depends on

Sessions 60–76 that the maintainer chose to ship. Session 59 (v0.2.0) is done.

## Governing decisions

F1–F16. C15 (prove claims per backend).

## Scope

**In:**
- Walk each U1–U14 acceptance criterion in
  [docs/feature-request-1.md](../feature-request-1.md) and map it to a test or a recorded
  gap (`tests/verification/ledger.json`, `doc-audit.json`).
- Doc audit of everything sessions 60–76 changed in `docs/user/`, `docs/sysadmin/`,
  `docs/reconciliation-policy.md`, and the generated references.
- `docs/developer/implementation-history.md`: stage row for sessions 60–77 and new
  standing constraints (F12 legacy write-sync rule).
- `docs/developer/release-notes.md` and version bump to 0.3.0 (`include/umm/version.hpp`, `CMakeLists.txt`,
  `SOVERSION` per `docs/abi-policy.md`).
- `docs/feature-request-1.md`: complete the status line per request (shipped / partial / not
  planned, with links).
- Decision record: mark each F decision implemented or amended.

**Out:**
- New features.

## Exit criteria

- CI green on all jobs (including `tsan` and `tier-b`); doc-audit test green.

## Audit status

The [request status table](../feature-request-1.md#feature-requests-for-libumm)
maps U1–U14 to existing tests, accepted scope, or recorded gaps. It is an
evidence inventory, not a claim that the tests were run on every backend or
platform. The latest local verification strengthens U1 with mixed-fixture
concurrent reads and checked pool timeouts, U2 with camera-field assertions
for real CR3 and RW2 samples, U9 with an enforced in-flight 500 ms cancellation
bound, and U12 with backend candidate assertions for all five groups. Remaining
limits include U1 process-shutdown coverage; no real-camera HEIC sample for U2;
the U3 without-ExifTool request, which the bundled Exiv2 build does not meet;
and the U4/U9/U10/U12/U14 gaps detailed in the table.

- U5 implements bytes, not incremental streams. U6 has per-type ExifTool
  sidecar tests. U13 has MWG and Microsoft fixture tests for both backends.
  Their three-OS release verification is recorded below; tests outside
  required-backend CI can still omit coverage if a backend is unavailable.
- U14 tests representative payloads and writes, not all write operations or
  every type's changed samples. A truncated JPEG scan may still produce a
  digest; malformed-file detection is not exhaustive.
- U7, U8 and U11 have guidance or targeted tests linked in the status table;
  power-loss durability is not tested. Backend limitations are recorded in
  [the divergence ledger](../../tests/verification/ledger.json).

### Documentation audit findings

- The existing [doc-audit contract](../../tests/build/test_doc_audit.py)
  checks heading coverage and that referenced test files exist for the user
  guide, reconciliation policy and generated property index. It does not
  validate every prose claim or run the referenced tests. The sysadmin guide,
  supported-types page and individual generated property pages are outside
  that heading inventory; generated reference drift has separate contract
  tests.
- **Resolved in documentation:** the reconciliation policy now names the
  `hierarchicalKeywords` and `regionsPeople` union exceptions. The user
  guide's `personShown` description now matches the provenance-gated merge in
  `src/metadata.cpp`; see `test_upcast.cpp` and `test_cast.cpp`.
- **Resolved in documentation:** the public digest header, user guide and
  release notes now qualify malformed-file detection; the guide also qualifies
  digest write coverage. `test_digest.cpp` allows a digest for a truncated
  JPEG scan, and `test_digest_backend.cpp` checks representative JPEG title
  writes. Full write-invariance evidence remains an acceptance gap.
- The packaging guide points to notice, source-manifest and reconfiguration
  tests; its complete prose and platform-specific deployment behavior are
  not independently established by the heading audit.

### Release disposition — 2026-12-02

The owner approved releasing the implemented 0.3.0 scope with the limitations
disclosed in the [U1–U14 status table](../feature-request-1.md), rather than
expanding this release to close every original acceptance gap. This includes
the Exiv2-only video limitation, unavailable real-camera HEIC coverage,
non-exhaustive property-access and digest verification, and the other
explicitly recorded limitations above. These remain limitations, not claims
of completed verification or silently waived behavior.

The owner also confirmed S1d: Apache-2.0 for libumm's own source and GPL-3.0
for combined binaries containing Exiv2; see the
[license rationale](../analysis/2026-12-02-license-compatibility-rationale.md).
CI (including TSan and Tier B) and three-OS packaging verification passed
on the prepared candidate, as recorded below. Merge-to-main CI, tagging,
draft verification, publication and the post-release audit remain separate
[release checklist](../release-checklist.md) gates.

### Release verification evidence — 2026-12-02

Candidate `1e20a3a3594ee2b77cbebb23a9aad6612e72644d` passed
[CI with Tier B enabled](https://github.com/dtmland/libumm/actions/runs/46917741414):
54 CTests on each default OS, 54 under TSan, 54 with shared Exiv2, and 57
in the Tier B job. The three-OS jobs acquired both required backends.
`test_upcast` passed, exercising both people-region fixtures through
ExifTool and Exiv2; `test_sidecar` passed, exercising BMP/MKV/AVI/WAV/ASF
read/sidecar-edit/rejected-embedded-write behavior through ExifTool.
`test_track_match` passed on all three OSes. Tier B passed `test_heic`,
`test_heic_exiv2_defect` and `test_tier_b`.

The [release dry-run, attempt 2](https://github.com/dtmland/libumm/actions/runs/46917163890/attempts/2)
also passed. Its seven archives, checksums, required binary-package contents,
corresponding-source pins and generated licensing notes were inspected;
details and the initial transient Windows provisioning failure are recorded
in the checklist. Subsequent changes record scope and evidence in documentation
only. This evidence closes the session 70/76 release-matrix verification
items for the implemented scope; it does not prove every original U1–U14
criterion or remove the accepted limitations.

## HEIC containment and upstream report draft

### libumm contract

ExifTool remains the preferred HEIC/HEIF reader and embedded writer. Exiv2
0.28.9 can successfully return dimensions while omitting embedded EXIF and XMP
after an ExifTool rewrite of the pinned Tier B HEIC sample. Until a fix is
verified, libumm rejects **all identified HEIC/HEIF Exiv2 metadata reads** with
`unsupported_capability`, including explicit backend requests, byte buffers,
and per-file results from `readMany`. Default reads also fail honestly if
ExifTool is unavailable rather than returning an apparently complete Exiv2
result. Capabilities still identify these types, but advertise no Exiv2 metadata
categories.

This is conservative type-wide containment, **not an affected-layout detector**.
It also rejects layouts Exiv2 could read. The HEIF family is included as a
precaution, not a claim that every HEIF file or every BMFF type reproduces the
defect. AVIF, CR3, JXL and the rest of the cross-backend suite are unchanged.
HEIC/HEIF preferred writes still recommend sidecars; `embedded_only` explicitly
uses ExifTool to write the container.

`tests/backend/test_heic.cpp` registers two Tier B tests:

- `test_heic`: default-backend embedded EXIF/XMP write and canonical read,
  with `merge_sidecar=false`, plus path, byte, renamed-file and batch
  containment checks. This tests metadata, not just dimensions.
- `test_heic_exiv2_defect`: the same verified embedded write/read followed by a
  **direct native Exiv2 read**, bypassing the guarded adapter. Only successful
  parsing with the expected dimensions and empty EXIF **and** XMP is accepted
  as `EXPECTED_FAILURE`. Recovered metadata emits `UNEXPECTED_SUCCESS` and
  fails; unrelated errors, crashes, changed dimensions and partial recovery
  also fail. There is no generic `WILL_FAIL` inversion.

The existing Tier B cross-backend test retains ExifTool HEIC round-trip and
stability checks; only the now-rejected Exiv2 HEIC read moves to these focused
tests. The native defect expectation must be revisited alongside containment
when an upstream fix becomes available.

Earlier local Linux verification on 2026-12-02: the complete Tier B-enabled build
passed, all 57 CTests passed, and all 188 offline Python build-contract tests
passed with one skip. This includes the CR3 preferred-sidecar conflict check
and both HEIC tests. Those local results alone did not establish three-OS
verification; subsequent CI evidence is recorded above.

### Upstream report draft (not filed)

**Summary:** In libumm's canonical-write reproduction using ExifTool 13.59
and the small `QuickTime.heic` regression fixture, native Exiv2 0.28.9 misses
both embedded EXIF and XMP although dimensions are returned. The separate
XMP-only rewrite below isolates a layout change for upstream investigation.

**Input:** ExifTool 13.59's `t/images/QuickTime.heic`, downloaded by the existing
checksummed Tier B manifest as `.cache/corpus/heic/quicktime.heic`.
SHA-256: `4e1785e9924600d0274176f52609a2d514481877103b91c714bd2088ea803ae7`.
It is a 623-byte parser fixture with dummy image bytes, **not a real camera
image or a valid image-payload round-trip test**.

From the repository root, using the existing acquired tools:

```sh
mkdir -p .cache/heic-report
cp .cache/corpus/heic/quicktime.heic .cache/heic-report/rewritten.heic
perl .cache/exiftool/src/exiftool -overwrite_original \
  '-XMP-dc:Rights=libumm HEIC regression' .cache/heic-report/rewritten.heic
perl .cache/exiftool/src/exiftool -v3 .cache/corpus/heic/quicktime.heic \
  > .cache/heic-report/original-layout.txt
perl .cache/exiftool/src/exiftool -v3 .cache/heic-report/rewritten.heic \
  > .cache/heic-report/rewritten-layout.txt
perl .cache/exiftool/src/exiftool -G1 -s -XMP-dc:Rights \
  .cache/heic-report/rewritten.heic
# With a BMFF-enabled Exiv2 0.28.9 command-line build:
exiv2 -pa .cache/heic-report/rewritten.heic
# Native-library reproduction plus containment/default-read checks:
cmake --build build/default --target test_heic
ctest --test-dir build/default --output-on-failure -R '^test_heic'
```

The XMP-only ExifTool command and verbose layout comparison were inspected
independently of libumm's canonical write. The native omission is verified by
the native-library regression test, not a separate Exiv2 CLI run of the
XMP-only file. That test writes a larger canonical payload, so its offsets and
packet size need not match the following **XMP-only** comparison:

| Structure | Original | After the XMP-only rewrite |
|---|---|---|
| `iinf` | Version 2, count 2 | Version 2, count 3 |
| Item information | IDs 20002 and 20003, `hvc1` | Same image items plus ID 20004, `mime`, empty name, content type `application/rdf+xml` |
| `iloc` | Version 0, offset/length/base-offset sizes all 4 bytes, count 2 | Same version and field sizes, count 3 |
| Image-item locations | Two 18-byte records; base offsets `0x243`, `0x25d`; extent offsets 0, lengths `0x12` | Rewritten locations; the image-item offsets are not asserted here |
| Added metadata location | Absent | ID 20004, base offset 0, extent offset `0x28c`, length `0xb3c` |

Pinned `src/bmffimage.cpp` reads the `iinf` item count unconditionally as
`uint16_t`; the inspected version-2 box has a 32-bit count. The parser also
uses fixed 16-bit item IDs in `infe` and restricted `iloc` entry strides.
Those are source observations, not proof that each contributes to this
particular failure. In particular, the XMP-only item above has **base offset
zero**; it does not establish a nonzero-base/extent-offset defect.

**Upstream status checked 2026-12-01:** the latest stable release found was
v0.28.9. [Exiv2 issue #2162](https://github.com/Exiv2/exiv2/issues/2162)
is open; its 2026-09-03 comment describes similar missing EXIF/XMP from a
libheif-produced AVIF with Exiv2 0.28.8. Similar symptoms do not establish the
same root cause. The inspected
[main snapshot `95e9f03b7ffb95083900a0e19c9bfbb64d4ca29e`](https://github.com/Exiv2/exiv2/blob/95e9f03b7ffb95083900a0e19c9bfbb64d4ca29e/src/bmffimage.cpp#L320-L330)
still reads the `iinf` count as 16 bits without branching on its version.
Targeted searches found no recent merged fix, but this is not an exhaustive
claim that no fix exists. No dependency pin change or external issue is
included in this containment change.
