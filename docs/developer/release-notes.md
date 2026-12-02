# Unreleased notes

Pre-1.0 (`0.y.z`): the C++ ABI is not stable. See [docs/abi-policy.md](../abi-policy.md).

## v0.3.0 (in progress)

Not released. The version is prepared as `0.3.0`; pre-1.0 `SOVERSION`
changes from `0.2` to `0.3`, so consumers must rebuild and relink. The C++ ABI
is not stable. On 2026-12-02 the owner accepted release of the implemented
scope with the limitations in the
[request status table](../feature-request-1.md); this is not a claim that
every original acceptance criterion is complete. Release verification and
its remaining gates are recorded in
[session 77](../implementation/77-feature-request-1-verification.md#release-disposition--2026-12-02)
and the [release checklist](../release-checklist.md).

Source licensing is confirmed as Apache-2.0 (S1d, 2026-12-02); combined
binaries containing Exiv2 are conveyed under GPL-3.0 (P1/P2), with either
static or dynamic linkage.

### HEIC containment and location-role correctness

HEIC/HEIF metadata reads require ExifTool. The Exiv2 adapter rejects these
reads with `unsupported_capability` rather than returning potentially
incomplete metadata: the pinned parser can silently miss EXIF/XMP in some
item layouts. This is a conservative type-wide restriction, not a claim
that every HEIC file triggers the upstream defect. The default backend
remains ExifTool. Session 77 records the focused upstream reproducer and
the release disposition; the Exiv2 pin is unchanged.

ExifTool Composite GPS retains its derived identity and is not an EXIF GPS
source for `capturePosition`. Keys GPS is eligible only with role zero or
absent; other or malformed roles do not imply either Location Shot or
Location Shown. Independent stored GPS sources retain their own eligibility.
Writes preserve role-qualified Keys locations rather than relabeling them
as shooting coordinates. Explicit forced downcasts use the same atomic write
pipeline and still respect the destination's current Keys role.

### Session 60 — DateTime shift and offset helpers

`umm::shift` and `umm::withOffset` in `include/umm/value.hpp`. Backend-free.
Precision rules and the ±18:00 offset limit are in the header. An unknown
offset is not treated as UTC.

### Session 61 — Selective reads

`ReadOptions::properties` reconciles only the listed registry ids. Unknown ids
return `unknown_property`. `dumpAll()` and `dumpUnmapped()` are empty on a
selective read. Sidecar pairing is unchanged. ExifTool receives the
registry-derived tag list; Exiv2 ignores the hint. Listed-id values match a
full read.

### Session 62 — `readMany` and ExifTool batching

`umm::readMany` streams per-path results on the calling thread. Per-file
errors go to the callback. Cancellation, deadline, and argument errors are the
return value and stop further callbacks. ExifTool batches up to
`kExifToolReadBatch` (32) paths per `-execute`. Exiv2 loops. `read_bench` is
built with `-DUMM_BUILD_BENCHMARKS=ON` and is not part of CTest.

### Session 63 — Read-time upcasts

`ReadOptions::upcast` applies named up groups in memory only; by default no
groups are applied. Unknown groups fail with `invalid_value`. Representations
win over replacement casts; `hierarchicalKeywords` instead unions missing
leaves into existing keywords. `needs_force` and `ambiguous` never apply.
Naming `videoCreated` applies that approximate group. Provenance is
`cast:<group>`.

### Session 64 — Video technical upcasts

`videoTechnical` is a one-way up group for duration, frame size, frame rate,
coding, audio sample rate and channels, and orientation. ExifTool is required.
The Exiv2 0.28.9 video spike did not report rotation and misread a GPS fixture,
so `EXIV2_ENABLE_VIDEO` stays off. Synthetic `Xmp.video.*` / `Xmp.audio.*` keys
are never written.

### Session 65 — Technical view contract

`Metadata::technical()` and `TechnicalInfo` are in `include/umm/metadata.hpp`.
The view is empty until values are filled. `BaseDocument::intrinsics` holds
container pixel facts that are not stored metadata. Pseudo-ids `technical.*`
are `property_read_only`.

### Session 66 — Technical view values

`umm::read` fills `Metadata::technical()` for JPEG, HEIC, RAW, and MP4/MOV.
Each value carries its source key. Container pixel size is an intrinsic and is
not in `dumpAll()`. Selective `technical.*` reads request only those sources.
Exposure and focal length stay unmapped. ExifTool IFD0 `ImageHeight` is read
as `Exif.Image.ImageLength`. Bundled Exiv2 does not fill video technical
values (`exiv2-video-technical-view`).

### Sessions 67–68 — Legacy and container text upcasts

`windowsXP`, `exifUserComment`, `pngText`, and `quickTimeUserData` are up-only.
`XP*` UCS-2LE byte lists and `UserComment` charset prefixes are decoded in the
cast. Keyword and author lists split on `;`. An existing canonical value wins
and does not block other targets. `exifUserComment` is approximate and does
not replace a nonempty description. QuickTime user-data dates keep an offset
only when the source string has one. Exiv2 reads PNG Description only
(`Png.Text.Description`); Title, Author, and Copyright, and QuickTime user
data, stay ExifTool-only (`exiv2-png-text-keywords`,
`exiv2-quicktime-user-data`).

### Session 69 — Hierarchical keywords and legacy write-sync policy

`hierarchicalKeywords` is an up-only cast group that unions the leaf term
after the last `|` of each Lightroom `lr:hierarchicalSubject` path (H6) into
`iptc.photo.keywords` (H4 union: existing order kept, missing leaves appended,
duplicates dropped). A canonical write leaves `lr:hierarchicalSubject`, the
`XP*` tags, `UserComment`, PNG text, and QuickTime user data unchanged (F12),
so disagreement remains available for cast preview rather than being silently
rewritten. The base-key match is case-insensitive because the Exiv2 and
ExifTool adapters capitalize the `HierarchicalSubject` tag differently.

### Session 70 — People regions (verification pending)

The `regionsPeople` upcast reads MWG face and Microsoft people-region names
into photo person names. Existing names are unioned, not replaced. It does not
synchronize MWG and IPTC regions; video regions are not planned. Tests cover
fixtures and carrier provenance, but verification on both backends and across
the release CI matrix remains pending.

### Session 71 — Durable writes

`WriteOptions::durable` and `SyncOptions::durable` (default `false`). POSIX
`fsync` / macOS `F_FULLFSYNC` and Windows `FlushFileBuffers` run only when the
flag is set. Fault points `before_file_sync` and `after_rename_sync` cover the
flush steps. A post-rename flush failure reports `io_write_failed` even though
the replacement is already in place.

### Session 72 — Application packaging guide

The [sysadmin install guide](../sysadmin/install.md#shipping-an-application-that-links-libumm)
describes notices and corresponding source, ExifTool discovery and runtime
configuration, pool sizing, and reporting backend absence to application users.

### Session 73 — Payload digest

`umm::payloadDigest` in `include/umm/digest.hpp` returns a stable SHA-256 of the
media essence for JPEG, PNG, WebP, and MP4/MOV, ignoring metadata edits. The
`PayloadDigest::scheme` is `exiftool-imagedatahash-sha256`; libumm hashes the
same bytes as ExifTool's `ImageDataHash`, verified by a live cross-check.
Backend-free and thread-safe. Unsupported types return
`unsupported_capability`; detected structural errors return `format_corrupt`.
A truncated JPEG scan can still yield a digest of the available bytes.

### Session 74 — Metadata diff and file comparison

`umm::diff` in `include/umm/diff.hpp` compares two reconciled `Metadata` sets and
reports `added`, `removed`, and `changed` canonical properties. Pure,
backend-free, thread-safe. It reuses reconcile's normalization, so keyword set
order, date offsets, lang-alt formatting, and GPS within epsilon are not
reported. `DiffOptions::base_entries` also diffs base metadata by `BaseKey`,
flagging unmapped keys. `umm::compareFiles` reads both files and pairs the diff
with the payload digest, returning `identical`, `metadata_only`, `payload_only`,
`both`, or `payload_unknown` if a digest is unavailable or schemes differ.

### Session 75 — Read from bytes

`umm::read(std::span<const std::byte>, ReadOptions, std::string_view file_type_hint)`
in `include/umm/umm.hpp` reads metadata from an in-memory buffer. The media type
is sniffed from the leading magic bytes (shared with the path sniffer);
`file_type_hint` disambiguates container-ambiguous bytes such as TIFF-based DNG
and ISO-BMFF video. A byte buffer has no companion file, so no sidecar is paired
and `sidecar_required` returns `invalid_value`. `Backend::readBase` gains a bytes
overload: the Exiv2 backend reads the buffer in memory via `MemIo`, while the
ExifTool backend stages it in a private, owner-only temporary file and removes it
before returning, including on error or cancellation. This also fixes a latent
bug where `iptc.video.keywords` (a lang-alt value) was compared as a string
list, so two equivalent values were reported as differing.

### Session 76 — Additional type mappings (verification pending)

BMP, MKV, AVI, WAV, and ASF are routed for sidecar-based editing rather than
embedded writes. Tests exercise paired reads and writes for each type with
ExifTool, including embedded XMP in AVI, WAV and ASF. Per-type backend and
three-OS verification remains pending; container tags without a cited mapping
are not promised as canonical values.

## v0.2.0

Breaking / relink required. Pre-1.0 `SOVERSION` is `0.2`. `ErrorCode` gained
`cancelled` and `deadline_exceeded` (appended; earlier codes are unchanged).

### Sessions 52–54 — Thread safety and backend pool

Public headers state which calls are safe to run concurrently. ExifTool keeps a
process pool (`ExifToolConfig::max_processes`, default 1). Exiv2 stays serialized
because its XMP toolkit is process-global. `configureExifTool` applies to calls
that start after it returns; in-flight children are retired when they finish.
`tests/backend/test_parallel_read.cpp` and `test_exiftool_pool.cpp` cover the
contract. CI job `tsan (ubuntu-24.04)` configures `-DUMM_SANITIZE=thread`.

### Sessions 55–56 — Cancellation

`ReadOptions`, `WriteOptions`, `SyncOptions`, and `CastOptions` accept a shared
`CancelToken` and an optional deadline. Checkpoints run before backend selection,
between carriers, between read and reconcile, and before the atomic rename. A
write that has already renamed returns success. ExifTool's poll loop wakes within
50 ms, kills that child, and the next call starts clean.

### Sessions 57–58 — Per-property access

`umm::propertyAccess` and `propertyAccessAll` dry-run `umm::write` and report
`AccessReason` (`ok`, `unknown_property`, `backend_unavailable`,
`container_read_only`, `policy_forbids_sidecar`, `policy_requires_sidecar`,
`property_read_only`, `no_mapping_for_type`). Reason strings are stable within
this minor version.

### Session 59 — Verification

User guide sections Threads, Cancellation, and Enabling editor controls. Install
docs cover `UMM_SANITIZE`. U1, U4, and U9 ship in this version. U7's packaging
guide remains session 72.

## Unreleased

### Session 51 — Casting verification

Tier A fixtures reproduce the C19 real-device tag layouts with synthetic values
(`video/iphone-style.mov`, `jpeg/iphone-heic-layout.jpg`, `raw/pixel-style.dng`,
`jpeg/pixel-style.jpg`, `video/gopro-style.mp4`). The HEIC container stays Tier B.
`test_casting_verification` checks those layouts and the first cast-rule set on
each claiming backend. Gaps live in `tests/verification/ledger.json`; doc headings
in the user guide, reconciliation policy, and generated property index map to tests
in `tests/verification/doc-audit.json`.

### Session 50 — Generated property reference

`docs/user/properties/` replaces the hand-maintained full-property tables in the
user guide. Regenerated by `tools/registry/generate_property_reference.py` from
the registry, overlay, casts, and cross-media map (the same data as
`umm::describe`). Do not edit those pages by hand.

### Session 49 — Property map

`umm::describe(property_id)` and `umm::describe(property_id, path)` return
`Result<PropertyMap>`: definition and representations (L1), cast rules (L2),
and the cross-media partner with its own L1–L2 (L3). A cross-media name
(`locationCreated`) expands to both domain ids. File mode fills values,
consumed base entries, and cast-group statuses identical to
`umm::cast(..., dry_run)`. Types live in `umm/describe.hpp`.

### Session 48 — GPS as Location GPS

Removed the Phase 1 well-known id `exif.gps.position`, `Metadata::gps()` /
`setGps()`, and `Datatype::gps_coordinate`. `GpsCoordinate` remains in
`value.hpp` for track matching. Photo camera GPS (EXIF IFD and top-level
XMP-exif) is a representation of `iptc.photo.locationCreated[0]` GPS
(precedence EXIF > XMP-exif > struct). Video QuickTime GPS stays the
`capturePosition` cast, not `locationShot`. Geotag write-back merges GPS
into `locationCreated[0]` (photo) or `locationShot[0]` (video). Rebuild
consumers; this is a pre-1.0 source break.

### Session 47 — Cast engine

`umm::cast` evaluates or applies the first rule set (`registry/casts/`).
`ReadOptions::report_casts` fills `Metadata::castCandidates()`.
`WriteOptions::downcast` defaults to `capturePosition` on video.

Movie-header-only videos no longer get `dateCreated` from `QuickTime.CreateDate`
(C7). Enable `report_casts` to see the `videoCreated` candidate; apply with
`include_approximate`. QuickTime GPS is no longer read or write-synced as
`exif.gps.position`; upcast/downcast `capturePosition` instead. QuickTime Keys,
UserData, and ItemList stay in the base key (`QuickTime.Keys.CreationDate`,
`QuickTime.UserData.GPSCoordinates`, …).

### Session 46 — Full photo Location structs

Photo `locationCreated` and `locationShownInTheImage` are full IPTC Location
structures, including GPS fields (`gpsLatitude` / `gpsLongitude` / `gpsAltitude` /
`gpsAltitudeRef`) as numbers. Write-sync emits XMP `LocationCreated` /
`LocationShown`, not photoshop/IIM city. Legacy `cityLegacy` /
`provinceOrStateLegacy` / `countryLegacy` no longer read or write as
`locationCreated` (C4b). Camera EXIF GPS is session 48 (`locationCreated[0]`).
A side cast from legacy fields to Location Shown is session 47.

### Session 44 — Full read coverage

`umm::read` reconciles every IPTC Photo or Video registry id for the file's domain, not
only the cross-media accessor map. `dumpUnmapped()` shrinks as those representations are
consumed. `rating()` / `setRating()` are Tier 1 (`iptc.photo.imageRating` ↔
`iptc.video.workflowRating`). Photo `dateCreated` no longer treats `Exif.Image.DateTime`
(ModifyDate) as a candidate; IFD0 `DateTimeOriginal` is accepted (DNG).

### Session 43 — Base metadata and dump views

Public backend vocabulary is renamed from unmapped/raw to **base** (C18). `Metadata::unmapped()`
is replaced by `dumpAll()`, `dumpUnmapped()`, and `dumpValue()` (C13).

| Before | After |
|---|---|
| `UnmappedKey` / `UnmappedEntry` | `BaseKey` / `BaseEntry` |
| `UnmappedDocument` / `UnmappedChanges` | `BaseDocument` / `BaseChanges` |
| `readUnmapped` / `writeUnmapped` | `readBase` / `writeBase` |
| `SourceRef::raw_key` | `SourceRef::base_key` |
| `Metadata::unmapped()` | `Metadata::dumpAll()` |
| `Metadata::unmapped(key)` | `Metadata::dumpValue(key)` |
| — | `Metadata::dumpUnmapped()` |

`dumpAll()` is every base entry in source order. `dumpUnmapped()` is computed during
reconcile: entries whose base key was not consumed as a representation. Session 44
reconciles every domain registry id, so dumpUnmapped shrinks to leftover companions
and tags no canonical property consumed. This is a pre-1.0 source break; rebuild
consumers.

### Session 45 — Struct-field backend names

Photo registry struct fields keep TR `etTag` (`et_tag` plus `representations.exiftool`).
The EXIF overlay GPS rows now name `struct_property: locationCreated`. ExifTool
struct-field and iptcExt XMP tag aliases are generated from those names; ShownEvent
stays a cited hand-written exception because it is not in the Technical Reference.

### Session 36 — `Metadata` layout

`umm::Metadata` gained a `MediaDomain` member (`photo` / `video` / `unknown`) with
`mediaDomain()` / `setMediaDomain()`. That changes the object layout. Consumers must
rebuild against this library version; there is no C++ ABI promise in any linkage mode.
Default `unknown` keeps Phase 1 setter semantics (photo property ids).
