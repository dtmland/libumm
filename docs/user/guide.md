# libumm user guide

libumm gives applications one standards-based API for reading, writing, and synchronizing
media metadata across photos and video. Canonical properties are the IPTC Photo Metadata
2025.1 and IPTC Video Metadata Hub 1.7 registry ids. EXIF, IPTC IIM, and QuickTime tags
are **representations** of those properties, not a second set of canonical names. The
Exiv2 and ExifTool backends do the low-level work.

## Reading and writing

Everything returns `umm::Result<T>` — no exceptions cross the public API.

```cpp
#include <umm/umm.hpp>

auto meta = umm::read("photo.jpg");            // reconciled canonical metadata
if (meta) {
  auto creator = meta->creator();              // typed accessor
  auto title   = meta->get("iptc.photo.title"); // or generic access by property id
}

umm::Metadata m = *meta;
m.setKeywords({"family", "vacation"});
auto report = umm::write("photo.jpg", m);      // atomic, write-synchronized
```

- `umm::read` reconciles all embedded representations (XMP, IPTC IIM, EXIF, QuickTime) and a
  paired `.xmp` sidecar into one canonical value per property, with provenance and conflict
  detection (see [docs/reconciliation-policy.md](../reconciliation-policy.md)). With an empty
  `ReadOptions::backend`, the type's `preferred_backend` is used when that backend is
  available (ExifTool for video and other Exiv2-weak types, Exiv2 for JPEG); otherwise the
  first available backend. An explicit `backend` is a hard pin with no fallback.
- `umm::write` keeps every synchronized representation up to date and replaces files
  atomically (temp file + rename). `WriteOptions::policy` selects embedded vs sidecar
  storage; `dry_run` previews the decision.
  BMP, MKV, AVI, WAV, and ASF preferred writes use paired XMP sidecars;
  embedded-only writes are unsupported.
- `umm::detectConflict` / `umm::merge` / `umm::synchronize` handle disagreeing sources and
  keep embedded and sidecar carriers in agreement.
- `umm::resolveConflict` persists one selected canonical value across its contributing
  carriers and verifies that a fresh read no longer reports that disagreement.
- `umm::capabilities` reports, per backend / file type / metadata category, what can be read
  or written. The supported-type list is the first table in
  [docs/supported-types.md](../supported-types.md).
- `umm::describe` returns the property map (representations, casts, cross-media partner);
  pass a file to fill values and cast statuses. See [Exploring a property](#exploring-a-property).

## Resolving a canonical conflict

Pass the chosen candidate's `value` from `detectConflict`, or a canonical override:

```cpp
auto resolved = umm::resolveConflict(
    "photo.jpg", "iptc.photo.title",
    umm::Value{umm::LangAlt{{"x-default", "Selected title"}}});
if (resolved.ok()) {
  // resolved.value().carriers lists written/removed keys per carrier.
  // resolved.value().metadata is a fresh merged read.
}
```

Only the selected property's representations change; unrelated conflicts and
legacy cast sources remain untouched. Existing contributing embedded and sidecar
carriers must be writable. No new sidecar is created. Success means the chosen
value survived read-back with no remaining disagreement for that property.

This is not a multi-file transaction. Embedded changes commit before sidecar
changes; a later error or crash does not roll them back. `Error::detail` lists
completed carriers, including when verification fails after both writes.
A failed post-rename durability flush may also leave the failing carrier changed.
Reread before retrying. Set `ResolveOptions::durable` for per-carrier flushing,
not pair-wide atomicity. See [conflict resolution policy](../reconciliation-policy.md#persisting-one-selected-value).

## Reading from memory

When the bytes are already in memory — a download buffer, a database blob, an archive
member — read them without staging a file first:

```cpp
std::vector<std::byte> buffer = fetch_bytes();            // your bytes
auto meta = umm::read(buffer);                            // type sniffed from magic
auto dng  = umm::read(buffer, {}, "DNG");                 // hint disambiguates TIFF-based types
```

- The media type is sniffed from the leading magic bytes. Pass `file_type_hint` (a canonical
  file type such as `"DNG"`, `"MP4"`, or `"MOV"`) to disambiguate container-ambiguous bytes;
  it is ignored when the magic alone is decisive.
- A byte buffer has no companion file, so no `.xmp` sidecar is paired. `ReadOptions` otherwise
  behaves as in `umm::read(path)`; setting `sidecar_required` returns `invalid_value`.
- The result matches a path read of the same bytes (minus the sidecar). The Exiv2 backend reads
  the buffer in memory; the ExifTool backend stages it in a private, owner-only temporary file
  and removes it before returning, including on error or cancellation.

## Fast scans

A library scan often needs only a few properties. Set `ReadOptions::properties`
to the registry ids to reconcile (`iptc.photo.dateCreated`,
`iptc.photo.locationCreated`, `iptc.photo.imageRating`, or the video ids
`iptc.video.dateCreated`, `iptc.video.locationShot`, `iptc.video.workflowRating`).
Those are the ids behind the `dateCreated`, `locationCreated`, and `rating`
accessors — the accessor names themselves are not property ids.

- Unknown ids fail with `unknown_property`. An empty list reconciles nothing.
- Values for the listed ids match a full read of the same file and options.
- `dumpAll()` and `dumpUnmapped()` are empty. A selective read does not return
  base entries it did not reconcile.
- Sidecar pairing is unchanged: `merge_sidecar` and `sidecar_required` still
  apply.
- ExifTool is asked for the tags those ids represent and the sources of any
  requested upcasts. With `report_casts`, it also reads upcast source tags for
  previews; those previews use only the selectively reconciled canonical values.
  Exiv2 still parses the file; the saving there is reconcile and dump work.
- `umm::readMany` streams one result per path, on the calling thread, in input
  order. Per-file errors go to the callback. The return fails only for
  cancellation, a deadline, or argument errors (empty callback, unknown
  property, unknown upcast group, unknown backend name). ExifTool sends up to
  32 paths per `-execute`; Exiv2 loops. Sidecar pairing matches `read`.

Measured with `read_bench` on this tree (N=8 copies, totals in ms, not per
file). Tier B HEIC (`heic/quicktime.heic`) was not present. Selective ExifTool
reads are faster. Batched `readMany` is faster than eight separate ExifTool
reads on both JPEG and MP4. Exiv2 does not batch; the JPEG gain is small.
Exiv2 cannot read `gps.mp4` in the bundled build (video support off), so that
row has no time.

| Backend | File | Full `read` | Selective `read` | `readMany` |
|---|---|---:|---:|---:|
| exiftool | exif-only.jpg | 115.3 | 28.6 | 21.3 |
| exiftool | gps.mp4 | 74.8 | 45.9 | 56.0 |
| exiv2 | exif-only.jpg | 0.9 | 0.4 | 0.6 |
| exiv2 | gps.mp4 | — | — | — |

## Canonical property names

Properties are addressed by stable registry ids:

- `iptc.photo.*` — IPTC Photo Metadata (Core + Extension)
- `iptc.video.*` — IPTC Video Metadata Hub

`umm::read` reconciles every registry id for the file's domain. The registry
(`umm::Registry`) is generated from the vendored IPTC Technical References in `registry/`;
ids, definitions, and XMP/IIM/EXIF/QuickTime mappings are queryable at runtime.
Typed convenience accessors cover the cross-media concepts (and photo `rating`);
generic `get`/`set` by id works for every property.

`dateCreated` is when the scene was captured. Digitized-time (`DateTimeDigitized` /
CreateDate) and file-modify time (`Exif.Image.DateTime` / ModifyDate) are different
moments and are not candidates for `dateCreated`.

## Location and GPS

Photo `locationCreated` and `locationShownInTheImage` are full IPTC **Location**
structures (cardinality many). Field names are the Technical Reference logical names:

`name`, `identifiers`, `sublocation`, `city`, `provinceState`, `countryName`,
`countryCode`, `worldRegion`, `gpsLatitude`, `gpsLongitude`, `gpsAltitude`,
`gpsAltitudeRef`.

GPS fields on the struct are numbers (decimal degrees, WGS 84; west/south negative).
Reads accept XMP `DDD,MM.mmmmmmH`, decimal, and hemisphere-suffixed strings; writes
use decimal with a hemisphere suffix so brace-encoded structs stay comma-safe.
Equivalence uses 1e-5° and 0.5 m. `gpsAltitudeRef` is 0 (above WGS 84) or 1
(below). Camera EXIF GPS IFD and top-level XMP-exif GPS are representations of
`locationCreated[0]` GPS on photos (EXIF > XMP-exif > struct). A city-only
Location Created merges GPS onto the same `[0]` entry. Video QuickTime GPS is
not a `locationShot` representation; upcast `capturePosition` to fill
`locationShot[0]` GPS, and default video writes downcast it back.

**Created versus Shown.** Location Created is where the camera was.
Location Shown is what the picture depicts. They are independent lists.

**`Iptc4xmpCore` versus `Iptc4xmpExt`.** These are XMP namespace prefixes, not
different standards. `Iptc4xmpCore` is IPTC Photo Metadata Core
(`http://iptc.org/std/Iptc4xmpCore/1.0/xmlns/`). `Iptc4xmpExt` is the Extension
schema (`http://iptc.org/std/Iptc4xmpExt/2008-02-29/`). Location Created and
Location Shown live in the Extension namespace.

**Legacy city/state/country.** `iptc.photo.cityLegacy`, `provinceOrStateLegacy`,
`countryLegacy`, `countryCodeLegacy`, and `sublocationLegacy` are their own
canonical properties (photoshop/IIM / Core `Location`). They no longer fill or
write `locationCreated`. Use `umm::cast(..., CastDirection::side)` group
`locationShownLegacy` to copy them to or from `locationShownInTheImage[0]`
(MWG maps those IIM/photoshop fields to Location Shown; both are typically
filled afterwards, unlike capture GPS).

## Face tagging

Write photo regions through `iptc.photo.imageRegion`, using role `Face` and
person identifiers where appropriate. To read person names from existing MWG
face regions or Microsoft people regions, opt in with
`ReadOptions::upcast = {"regionsPeople"}`. This unions names into
`iptc.photo.personShownInTheImage`, retaining existing names. `personShown()`
also exposes the cast names as name-only people alongside existing details.
The source regions are not rewritten or synchronized with IPTC regions; there
is no standard representation link. Video regions are not planned.

## Shifting capture times

`umm::shift` and `umm::withOffset` (`include/umm/value.hpp`) adjust a `DateTime`
without reading or writing a file. They are backend-free and safe to call from
any thread. An absent offset stays unknown; it is never treated as UTC.

`shift` keeps the input's precision. A date-only value accepts whole days, a
minute value accepts whole minutes, and a value with seconds accepts any whole
seconds (sub-seconds are unchanged). Year-only and year-month values accept
only a zero shift. The offset label, if any, is preserved.

`withOffset` takes an offset in minutes, within ±18:00. `OffsetMode::reinterpret`
keeps the wall-clock fields and assigns that label. `OffsetMode::convert` keeps
the same instant and fails when the offset is unknown or the value has no time
component.

```cpp
auto created = meta->dateCreated();
if (created) {
  auto shifted = umm::shift(*created, std::chrono::hours{1});
  if (shifted) {
    umm::Metadata photo = *meta;
    photo.setMediaDomain(umm::MediaDomain::photo);
    photo.setDateCreated(*shifted);          // iptc.photo.dateCreated
    umm::write("photo.jpg", photo);

    umm::Metadata clip = *meta;
    clip.setMediaDomain(umm::MediaDomain::video);
    clip.setDateCreated(*shifted);           // iptc.video.dateCreated
    umm::write("clip.mp4", clip);
  }
}
```

Writing the shifted value is a normal `umm::write`. The helpers themselves do
not touch the file.

## Casting

Casts are opt-in links that are **not** representations (C7). Preview with
`ReadOptions::report_casts` or `umm::cast` (`dry_run` default true). Apply with
`CastOptions::dry_run = false`. Statuses: `can_cast`, `equal`, `needs_force`
(requires `force`), `target_not_storable`, `ambiguous`. Empty sources are
omitted.

**Up** fills a canonical property from a non-canonical base key.
**Down** writes a non-canonical key from a canonical property.
**Side** keeps two canonical properties in step.

First groups: video `capturePosition` (QuickTime / EXIF GPS ↔
`locationShot[0]` GPS), `videoCreated` / `videoModified` (movie-header dates),
`recordingDevice`; photo `locationShownLegacy`, `personShown`,
`creatorImageCreator`.

Movie-header `CreateDate` is often UTC-without-offset or simply wrong (re-export
or unset camera clock). `videoCreated` is **approximate**: listed in previews,
applied only with `include_approximate`. Keys `CreationDate` remains the
automatic `dateCreated` representation.

`WriteOptions::downcast` defaults to `capturePosition` on video so players that
only read QuickTime GPS still see a written `locationShot` GPS. Pass an empty
vector to write none.

`ReadOptions::upcast` applies named **up** groups in memory only. `nullopt` and
an empty list apply none. Unknown group ids fail with `invalid_value`. Naming
`videoCreated` applies that approximate group; `umm::cast` still requires
`include_approximate`. `needs_force` and `ambiguous` never apply. A
representation always wins, so an existing `dateCreated` is not replaced.
Applied values record `cast:<group>` provenance (`preferred_source` is the
first source base key). For `videoTechnical`, each target records only its own
source key. `describe` does not apply upcasts. A later `umm::write`
of that `Metadata` writes the canonical representations; the read itself does
not modify the file. With `properties` set, only groups whose target id is
listed run, and the dumps stay empty. `technical.*` pseudo-ids are accepted in
that list and are read-only.

`videoTechnical` fills VMH duration, frame size, frame rate, coding, audio
facts, and orientation from QuickTime tags. It needs ExifTool. Rotation `0` is
orientation `1` (not rotated); `90` is `6`. The bundled Exiv2 build does not
read these values. The library never writes synthetic `Xmp.video.*` or
`Xmp.audio.*` keys.

`windowsXP` fills photo title, description, keywords, and creator from Windows
`XP*` tags. Keywords and authors split on `;`. `XPComment` wins over
`XPSubject` when they disagree. `exifUserComment` is approximate and fills
description only when that property is still empty. `pngText` fills the same
photo text properties, plus copyright, from PNG `tEXt` / `iTXt` keywords.
`quickTimeUserData` fills video title, creator, description, and date created
from QuickTime user-data atoms (`©nam`, `©ART`, `©des`, `©day`). A date
without an offset stays without an offset. These groups are up-only: writing
the canonical property does not update or remove the legacy or container text.
An existing canonical value is left unchanged. Exiv2 reads PNG Description
only, and does not read QuickTime user data in the bundled build.

`hierarchicalKeywords` fills photo keywords from Lightroom's
`lr:hierarchicalSubject`. The leaf term after the last `|` of each path
(`Places|France|Paris` → `Paris`) is unioned into `iptc.photo.keywords`:
existing keywords keep their order, missing leaves are appended, and duplicates
are dropped. It is up-only — a canonical keyword write never updates or removes
`lr:hierarchicalSubject`.

**Importing an existing library.** When you ingest files written by other tools,
enable the legacy up-cast groups together — `windowsXP`, `exifUserComment`,
`pngText`, `quickTimeUserData`, and `hierarchicalKeywords` — so established
Windows, PNG, QuickTime, and Lightroom carriers surface as canonical
properties. They are read-only: libumm never writes back to those carriers
(see the write-sync policy in
[reconciliation-policy.md](../reconciliation-policy.md)), so any disagreement
stays visible as a cast candidate rather than being silently rewritten.

Cast-rule sources appear in `dumpUnmapped()` with `BaseEntry::cast_source`.

## Exploring a property

`umm::describe` returns the full map for a registry id or a cross-media name:
definition and representations (L1), cast rules (L2), and the other domain's
layers (L3). Pass a file to fill values, consumed base entries, and cast-group
statuses (the same statuses as `umm::cast(..., dry_run)`).

```cpp
auto map = umm::describe("locationCreated");
if (map) {
  for (const auto& property : map->properties) {
    // photo locationCreated and video locationShot
    auto with_file = umm::describe(property.layers.id, "photo.jpg");
  }
}

auto creator = umm::describe("iptc.photo.creator");
// creator.properties[0].layers.representations  // XMP, IIM, EXIF
// creator.properties[0].cross_media->other.id   // iptc.video.creator
```

The map is built from the generated registry, overlay, cast, and accessor
tables. The [property reference](properties/README.md) renders the same data.

## Cross-media accessors

Convenience accessors exist only for concepts IPTC defines in **both** Photo Metadata and
the Video Metadata Hub. Setters take a photo-native value and write the domain-correct
property id. Getters probe `iptc.photo.*` then `iptc.video.*` and do not need
`mediaDomain()`.

- `MediaDomain::unknown` (the default) writes the photo id — Phase 1 setter behavior.
- `MediaDomain::photo` / `MediaDomain::video` select that domain on set.
- `umm::read` sets the domain from the sniffed file type (JPEG → photo, MP4/MOV → video).
- Full registry ids stay reachable via `get`/`set`. Camera GPS is
  `locationCreated()` / `locationShot` GPS fields, not a separate property.
- `objectShown` is **deferred**: ArtworkOrObject ↔ Entity would keep only `title`↔`name`.

### Domain and transposition

| Rule | Behavior |
|---|---|
| Unknown domain on set | Photo property ids |
| Getters | Probe photo ids, then video ids; apply defined inverse transpositions to video values (full-id `get()` keeps domain-native types) |
| Tier 1 | Same shape both sides (pass-through) |
| Tier 2 | Datatype transpose (string ↔ lang-alt, names ↔ Entity, URI ↔ CvTerm, list ↔ single) |
| Tier 3 | Same concept, different property names (`locationCreated` ↔ `locationShot`, and so on) |
| `shownEvent` | Photo `eventName` + `eventIdentifier` ↔ video Entity list; setter takes name + identifiers |
| Lossy transposes | Extra photo fields/entries stay only under full ids (licensor/supplier list→single; location drops `gpsAltitudeRef` on video) |

### Tier 1 — identical shape

| Accessor | Photo id | Video id |
|---|---|---|
| `title` | `iptc.photo.title` | `iptc.video.title` |
| `description` | `iptc.photo.description` | `iptc.video.description` |
| `copyrightNotice` | `iptc.photo.copyrightNotice` | `iptc.video.copyrightNotice` |
| `creditLine` | `iptc.photo.creditLine` | `iptc.video.creditLine` |
| `dateCreated` | `iptc.photo.dateCreated` | `iptc.video.dateCreated` |
| `rating` | `iptc.photo.imageRating` | `iptc.video.workflowRating` |
| `altTextAccessibility` | `iptc.photo.altTextAccessibility` | `iptc.video.altTextAccessibility` |
| `extendedDescriptionAccessibility` | `iptc.photo.extendedDescriptionAccessibility` | `iptc.video.extendedDescriptionAccessibility` |
| `rightsUsageTerms` | `iptc.photo.rightsUsageTerms` | `iptc.video.rightsUsageTerms` |
| `sourceSupplyChain` | `iptc.photo.sourceSupplyChain` | `iptc.video.sourceSupplyChain` |
| `dataMining` | `iptc.photo.dataMining` | `iptc.video.dataMining` |
| `contributor` | `iptc.photo.contributor` | `iptc.video.contributor` |
| `genre` | `iptc.photo.genre` | `iptc.video.genre` |
| `embeddedEncodedRightsExpression` | `iptc.photo.embeddedEncodedRightsExpression` | `iptc.video.embeddedEncodedRightsExpression` |
| `linkedEncodedRightsExpression` | `iptc.photo.linkedEncodedRightsExpression` | `iptc.video.linkedEncodedRightsExpression` |
| `aiPromptInformation` | `iptc.photo.aiPromptInformation` | `iptc.video.aiPromptInformation` |
| `aiPromptWriterName` | `iptc.photo.aiPromptWriterName` | `iptc.video.aiPromptWriterName` |
| `aiSystemUsed` | `iptc.photo.aiSystemUsed` | `iptc.video.aiSystemUsed` |
| `aiSystemVersionUsed` | `iptc.photo.aiSystemVersionUsed` | `iptc.video.aiSystemVersionUsed` |

### Tier 2 — transposing

| Accessor | Photo | Video | Transpose |
|---|---|---|---|
| `creator` | string list | Entity list | names ↔ Entity.name |
| `headline` | string | lang-alt | string ↔ x-default |
| `keywords` | string list | lang-alt | joined x-default |
| `otherConstraints` | lang-alt | string | x-default ↔ string |
| `digitalSourceType` | URI | CvTerm | URI ↔ cvId |
| `modelReleaseStatus` | URI | CvTerm | URI ↔ cvId |
| `propertyReleaseStatus` | URI | CvTerm | URI ↔ cvId |
| `copyrightOwner` | struct list | struct list | name/identifiers subset; role video-only |
| `licensor` | struct list | single Entity | extra photo entries stay on the full id |

### Tier 3 — renamed concepts

| Accessor | Photo id(s) | Video id |
|---|---|---|
| `locationCreated` | `iptc.photo.locationCreated` | `iptc.video.locationShot` |
| `locationShown` | `iptc.photo.locationShownInTheImage` | `iptc.video.locationShown` |
| `personShown` | `iptc.photo.personShownInTheImageWithDetails` | `iptc.video.personShown` |
| `productShown` | `iptc.photo.productShownInTheImage` | `iptc.video.productShown` |
| `shownEvent` | `iptc.photo.eventName` + `iptc.photo.eventIdentifier` | `iptc.video.shownEvent` |
| `registryEntry` | `iptc.photo.imageRegistryEntry` | `iptc.video.registryEntry` |
| `assetIdentifier` | `iptc.photo.digitalImageGuid` | `iptc.video.videoIdentifier` |
| `aboutCvTerms` | `iptc.photo.cvTermAboutImage` | `iptc.video.cvTermAboutTheContent` |
| `featuredOrganisation` | `iptc.photo.nameOfOrganisationFeaturedInTheImage` | `iptc.video.featuredOrganisation` |
| `supplier` | `iptc.photo.imageSupplier` | `iptc.video.supplier` |

Photo `locationCreated` / `locationShown` write the Extension Location structs, not
legacy photoshop/IIM city fields.
On photos, `personShown` uses the WithDetails struct list. If the flat
`iptc.photo.personShownInTheImage` names have `regionsPeople` cast provenance,
it also adds missing names as name-only entries, retaining existing details.

The map in `registry/mappings/cross-media-accessors.json` is the source of truth; a
contract test fails if a non-deferred row lacks a header accessor.

## Property reference

Every canonical property, its representations, cast rules, struct fields, and
cross-media accessor is in the generated
[property reference](properties/README.md). Those pages are built from the same
registry, overlay, cast, and accessor tables as `umm::describe` (C14a). Do not
edit them by hand.

- [Index](properties/README.md) — cross-media names, remaining canonical ids, cast-source keys
- [Photo properties](properties/photo.md)
- [Video properties](properties/video.md)
- [Base keys](properties/base-keys.md) — cast sources and frequent camera tags (`Make`, `Model`, exposure, lens)

## Technical information

`Metadata::technical()` is a read-only view of camera and frame facts that are
not IPTC canonical properties. `umm::write` ignores it: there is no setter, and
writes use canonical properties. A field that the file does not carry stays
absent (`std::nullopt`). Each present value names the base key it came from.

- Camera make, model, and lens come from EXIF `Make`, `Model`, and `LensModel`
  for photos. Video prefers QuickTime Keys make and model, then those EXIF tags
  when a still-image IFD is stored in the container.
- Photo orientation is EXIF 1–8. Video orientation is rotation degrees from the
  track display matrix; 0/90/180/270 map to EXIF 1/6/3/8.
- Pixel size prefers container dimensions (`PixelWidth` / `PixelHeight`). Those
  are not stored metadata and do not appear in `dumpAll()`. Photos then fall
  back to EXIF `PixelXDimension` / `PixelYDimension`, then IFD0 `ImageWidth` /
  `ImageLength`. Video falls back to the track image size.

Selective reads name `technical.cameraMake`, `technical.cameraModel`,
`technical.lensModel`, `technical.orientation`, or `technical.pixelSize` and
fill only those fields. Exposure, focal length, and other camera facts stay in
`dumpUnmapped()`.

## Base metadata

Entries as stored in a file are **base metadata** (a base key plus a base entry). Canonical
properties consume some of those entries as representations. An **unmapped** entry is one
that no canonical property consumed. RAW means camera image formats only, not this
vocabulary.

Not everything in a file maps to a canonical property — vendor MakerNotes, custom XMP
namespaces, niche container tags. libumm never invents a fake definition for these. Instead:

- `Metadata::dumpAll()` returns every base entry a read found, in source order, as
  `{family, key, value}` — for example `{"Exif", "Exif.Nikon3.LensType", …}` or
  `{"Xmp", "Xmp.vendor.SomeProperty", …}`. Values are textual; binary blobs are base64.
- `Metadata::dumpUnmapped()` returns only the base entries that no canonical property
  consumed. Until more ids are reconciled, this view still includes keys of properties
  that are not mapped yet.
- `Metadata::dumpValue(key)` looks up a single base entry.
- Writes preserve other base data: `umm::write` mutates only the representations of the
  properties you set and reports every representation it touched in
  `WriteReport::written`.
- Writing *new* base keys through libumm is intentionally not supported. If a property
  matters to your application, the right path is a registry mapping (it may already exist in
  a newer IPTC release), or use a backend tool such as ExifTool directly for one-off
  vendor-specific writes — libumm will still read the result and report it via
  `dumpAll()` / `dumpUnmapped()`.

## When a property will not write

Support is per backend, per file type, and per metadata category. If a write is not possible
for a file type (for example EXIF on PNG via Exiv2, or any embedded write on a read-only RAW
format), `umm::write` returns `unsupported_capability` — or, with
`StoragePolicy::preferred`, routes the data to an XMP sidecar when that is the recommended
storage. Check `umm::capabilities(media)` or
[docs/supported-types.md](../supported-types.md) first when scripting bulk writes.

## Threads

Backend-free calls (`umm::version()`, registry lookup, and value helpers that do not touch
a file) may run on any thread. `umm::read`, `umm::write`, `umm::synchronize`,
`umm::resolveConflict`, `umm::cast`,
`umm::describe` of a file, and track matching use backends.

ExifTool calls run in parallel up to `ExifToolConfig::max_processes` (default 1, one
stay-open process). Exiv2 calls are serialized: its XMP toolkit is process-global, so the
pool size for that backend is 1. Do not share one `Metadata` object across threads without
your own lock. `CancelToken` is safe to share.

`configureExifTool` applies to calls that start after it returns. An in-flight ExifTool
call finishes on the process it already leased; that process is then retired.

What to ship with a GUI, and how to locate ExifTool, is in
[Shipping an application that links libumm](../sysadmin/install.md#shipping-an-application-that-links-libumm).

## Cancellation

`ReadOptions`, `WriteOptions`, `SyncOptions`, `ResolveOptions`, and `CastOptions` take an optional
`CancelToken` and an optional deadline. Create a token with `CancelToken::create()`, share
it with the worker, and call `cancel()` from the UI thread. A cancelled call returns
`ErrorCode::cancelled`. A deadline that elapses first returns `ErrorCode::deadline_exceeded`.

Cancellation is checked before backend selection, between carriers, between read and
reconcile, and immediately before the atomic rename. A write that has already renamed the
temp file into place returns success. A cancel between an embedded write and its sidecar
returns `cancelled` with the message `embedded write succeeded; sidecar write failed`, and
the embedded file is already updated. Exiv2 calls are not interrupted mid-call. ExifTool
calls wake within 50 ms, kill that child, and the next call starts a new process.
`resolveConflict` also checks cancellation during its final read-back, so cancellation
can return an error after every carrier was updated; its error detail reports progress.

## Durable writes

`WriteOptions::durable`, `SyncOptions::durable`, and `ResolveOptions::durable`
(default `false`) ask `umm::write` / `umm::synchronize` / `umm::resolveConflict`
to flush the replacement before returning.
Sidecar writes and mixed embedded-plus-sidecar writes honor the flag on each
carrier. The default path is unchanged: temp file, then atomic rename.

- POSIX: `fsync` the temp file, rename, `fsync` the parent directory. On macOS
  the file flush is `fcntl(F_FULLFSYNC)`.
- Windows: `FlushFileBuffers` on the temp file, `ReplaceFileW`, then a flush of
  the destination. If `ReplaceFileW` fails, the fallback is `MoveFileExW` with
  `MOVEFILE_WRITE_THROUGH`.

A flush failure before the rename leaves the original byte-identical. A flush
failure after the rename returns `io_write_failed`; the new bytes are already
in place. Power loss is not tested in CI — the guarantee is this syscall
sequence (`src/core/atomic_write.cpp`).

## Duplicate detection

`umm::payloadDigest(path)` hashes selected encoded image or media-sample bytes,
excluding metadata carriers. It can help identify metadata-only edits, but is
not a decoded-pixel or perceptual comparison: an equal digest does not prove
identical rendering, and different encodings of the same image may differ.

```cpp
umm::Result<umm::PayloadDigest> digest = umm::payloadDigest("photo.jpg");
if (digest.ok()) {
  // digest.value().hex is a lowercase SHA-256; group files by it.
}
```

Supported containers are JPEG, PNG, WebP, and MP4/MOV. Other types return
`ErrorCode::unsupported_capability`; detected structural errors return
`ErrorCode::format_corrupt`. Detection is not exhaustive: a truncated JPEG scan
may still produce a digest of its available bytes. The call is backend-free and
thread-safe: it does not start ExifTool or take a metadata lock, and it never
changes the file.

`PayloadDigest::scheme` names both the hash and the exact byte-range definition.
For every supported type libumm hashes the same bytes as ExifTool's
`ImageDataHash`, so the scheme is `exiftool-imagedatahash-sha256` and the hex
equals `exiftool -api ImageHashType=SHA256 -ImageDataHash`. Thumbnails and
previews are excluded. Compare digests only within the same scheme: if a future
release changes which bytes are hashed, the scheme string changes too, so old
and new digests never silently compare as different content.

## Comparing files

`umm::compareFiles(a, b)` reads and reconciles both files, then reports whether
they differ in metadata, in essence, or both. It pairs the canonical diff with
the payload digest (see [Duplicate detection](#duplicate-detection)) so you can
tell a metadata-only edit from a content change.

```cpp
umm::Result<umm::FileComparison> cmp = umm::compareFiles("a.jpg", "b.jpg");
if (cmp.ok()) {
  switch (cmp.value().kind) {
    case umm::ComparisonKind::identical:       /* same metadata and essence */ break;
    case umm::ComparisonKind::metadata_only:   /* only metadata differs */ break;
    case umm::ComparisonKind::payload_only:    /* only essence differs */ break;
    case umm::ComparisonKind::both:            /* metadata and essence differ */ break;
    case umm::ComparisonKind::payload_unknown: /* a type has no digest */ break;
  }
}
```

When a write changes reconciled metadata without changing the hashed bytes,
comparing reports `metadata_only`. The tests cover representative writes, not
every property, backend and supported type. `payload_unknown` means at least
one file is a type with no payload digest (for example TIFF), or the two digests
use different schemes; the `metadata` diff is still filled in those cases. Pass
`CompareOptions::read` to apply specific `ReadOptions` to both reads.

For comparing two in-memory reads without touching the filesystem, call
`umm::diff(a, b)`. It is pure, backend-free, and thread-safe, and it reports
`added`, `removed`, and `changed` canonical properties. Differences that
reconciliation treats as equivalent — keyword set order, date-time offsets,
language-alternative formatting, GPS within epsilon — are not reported. Set
`DiffOptions::base_entries` to also diff base-metadata entries by `BaseKey`, with
entries that no canonical property consumed flagged as unmapped.

## Enabling editor controls

`umm::propertyAccess(path, id, policy)` dry-runs `umm::write` for one property and reports
whether an editor control should be enabled. `read_write` means that dry-run would write at
least one base key. `propertyAccessAll` returns one row per registry id. Reason strings from
`to_string(AccessReason)` are stable within a minor version; new reasons are appended.

| Reason | Meaning |
| --- | --- |
| `ok` | The dry-run would write the property. |
| `unknown_property` | The id is not in the registry. |
| `backend_unavailable` | The preferred backend that could write this type is not available. `backend` names it. |
| `container_read_only` | This container has no writable embedded metadata under `embedded_only`, or cannot write the property even via a sidecar. |
| `policy_forbids_sidecar` | The path is an XMP sidecar and the policy is `embedded_only`. |
| `policy_requires_sidecar` | Embedded storage cannot hold the property, but a sidecar write would. |
| `property_read_only` | The property is a one-way cast target (or, later, a technical field). |
| `no_mapping_for_type` | The type has no representation of the property under this policy. |
