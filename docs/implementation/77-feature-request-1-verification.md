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
platform. In particular:

- U1, U4, U9, U10 and U12 have incomplete original acceptance evidence as
  detailed in that table. U2 lacks broad real HEIC/RAW field coverage; U3's
  without-ExifTool requirement is not met by the bundled Exiv2 build.
- U5 implements bytes, not incremental streams. U6 has per-type ExifTool
  sidecar tests, but backend and three-OS verification remains open. U13 has
  tests for MWG and Microsoft fixtures, but backend availability can skip
  them; both-backend and release-matrix verification remains open.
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
- The reconciliation policy's general read-upcast rule says existing
  representations are never changed, but `hierarchicalKeywords` and
  `regionsPeople` union names or keywords into existing values; the former is
  separately described later in the policy. Clarify the general rule and
  cover the people-region exception.
- The user guide's `personShown` description says it uses the WithDetails
  list, while its Face tagging section also describes the flat-name union.
  Align the cross-media description with that behavior.
- The user guide claims all malformed files return `format_corrupt` and that
  every supported write preserves the digest. The JPEG walker and
  `test_digest.cpp` allow a digest for truncated scan data; write invariance
  is only tested on representative JPEG title writes. Narrow these claims
  or add evidence before release.
- The packaging guide points to notice, source-manifest and reconfiguration
  tests; its complete prose and platform-specific deployment behavior are
  not independently established by the heading audit.

Release remains pending resolution or explicit disposition of these findings,
the remaining acceptance gaps, green CI (including TSan and Tier B), and the
[release checklist](../release-checklist.md).
