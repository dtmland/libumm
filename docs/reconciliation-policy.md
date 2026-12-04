# Reconciliation policy (Phase 1)

Status: **normative** for JPEG embedded read (session 12), write-synchronization
(session 13), XMP sidecar pairing (session 14), MP4/MOV video read
(session 21), ExifTool-only MP4/MOV write (session 22), the conflict
resolution API (session 23), `synchronize()` / mixed storage (session 24),
and the session 28 cross-backend comparison suite.

This is the written, testable policy required by decision **S4a**. Classification
and provenance shapes are those in `include/umm/provenance.hpp` (concept.md §15,
§17).

## Sources of the rules

| Tag | Document | Role |
| --- | --- | --- |
| IPTC-MG | [IPTC Photo Metadata Mapping Guidelines](https://www.iptc.org/std/photometadata/documentation/mappingguidelines/) 2025.1 | Which EXIF / IIM / XMP tags represent the same IPTC property. |
| IPTC-TR | IPTC Photo Metadata Technical Reference 2025.1 (`registry/iptc-photo/iptc-photo.json`) | Datatype, cardinality, and representation fields used to group base keys. |
| MWG | Metadata Working Group *Guidelines for Handling Image Metadata* 2.0 (2010) | Frozen historical input (decision **S4b**). Defunct; not a living authority. |
| ExifTool-MWG | ExifTool `MWG` composite tags | Compatibility reference for MWG read precedence (decision **S4b**). Not invoked as a backend. |
| M3 | Analysis decision M3 | UTF-8 values; no charset guessing on read. |

libumm does not invent property semantics. Grouping starts from registry
representations. Extra base keys listed below are only the well-known companion
tags the standards already treat as one value (EXIF sub-second/offset, IIM time,
legacy named-place IIM/photoshop fields).

## Classification

After grouping and normalization, each present canonical property is classified:

| `Resolution` | Meaning |
| --- | --- |
| `single` | Exactly one source group held a parseable value. |
| `equivalent` | Two or more groups agree after normalization. The stored value is the **most complete** agreed form (union of present components that do not disagree). `preferred_source` is empty. |
| `reconciled` | Groups disagree; this policy selects a winner. `value` is the winner; `preferred_source` is that group's primary base key; **every** contributing base origin remains in `sources`. |
| `conflict` | Groups disagree and this policy refuses to auto-resolve (unranked same-tier disagreement). `value` is still the first group in document order so applications have a candidate; `preferred_source` is that group's primary key. |

`Metadata::conflictedPropertyIds()` lists `conflict` only. `ReadOptions::conflicts_as_errors`
turns any `conflict` into `ErrorCode::conflict_unresolved`; `reconciled` is not an error.

No source is dropped: `PropertyValue::sources` lists every base entry that contributed.

## Normalization (all properties)

- Compare UTF-8 text after trimming leading/trailing ASCII whitespace. IIM
  `CodedCharacterSet` is not a semantic property; backends already emit UTF-8
  (M3). A missing charset marker does not change equivalence.
- Indexed base keys (`Xmp.dc.creator[1]`, `Iptc.Application2.Keywords[2]`) belong
  to the same group as the unindexed key. An XMP Bag/Seq container whose
  `type_hint` is `XmpBag`/`XmpSeq` (Exiv2 joins items with `", "`) is not itself
  a list item; use indexed children, or those joined components, instead.
- Empty values are ignored.
- Partial values never invent missing fields (unknown EXIF offset is not UTC).

## Read precedence (default)

`umm::read` classifies **every registry id for the file's domain** (C5). Properties
without a dedicated table below use this default:

**XMP > IPTC IIM > EXIF**

This matches MWG's "XMP is the current specification" reading and ExifTool-MWG
composites that prefer the XMP encoding when values disagree (S4b). GPS is
EXIF-native and inverts the last two steps (see below). Video QuickTime scalars
rank after XMP when a registry overlay names a QuickTime key.

Same-tier means the same metadata family after mapping (XMP vs XMP, IIM vs IIM,
EXIF vs EXIF). Two unequal XMP encodings of one property are `conflict`.
Cross-family disagreement is `reconciled` using the precedence row.

Replacement read-time upcasts do not overwrite a canonical value produced by
reconcile. `hierarchicalKeywords` and `regionsPeople` instead union missing
keywords or names into their respective existing canonical lists, retaining
existing values. `ReadOptions::upcast` applies named groups in memory only; it
does not write the file.

## Phase 1 properties

Base keys below are the Exiv2-syntax vocabulary (`Exif.*` / `Iptc.*` / `Xmp.*`).
Registry `exif_tag` / `xmp_property` / `iim_dataset` fields are translated into
that vocabulary at read time (session 07 tables + IPTC-MG overlay).

### `iptc.photo.creator` (text list)

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.dc.creator` (seq) | IPTC-TR `dc:creator` |
| IIM | `Iptc.Application2.Byline` (repeatable) | IPTC-TR `2:80` |
| EXIF | `Exif.Image.Artist` | IPTC-MG `IFD0:Artist` |

- EXIF Artist is one name (do not split on commas). IIM/XMP may hold several.
- Equivalence: ordered lists of trimmed names. A single EXIF/IIM string equals
  an XMP seq of one matching name.
- Disagreement: `reconciled`, prefer XMP then IIM then EXIF (MWG Creator /
  ExifTool-MWG `Creator`).
- **Write-sync (session 13):** write all three; XMP seq and repeated IIM By-line
  get the full list; EXIF Artist gets the list joined with `"; "` (MWG write).

### `iptc.photo.description` (lang-alt)

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.dc.description` | IPTC-TR `dc:description` |
| IIM | `Iptc.Application2.Caption` | IPTC-TR `2:120` |
| EXIF | `Exif.Image.ImageDescription` | IPTC-MG `IFD0:ImageDescription` |

- IIM/EXIF plain text become `{x-default: text}`.
- Equivalence: `x-default` matches, and every language present on both sides
  matches. Extra languages on one side are not equivalent.
- Disagreement: `reconciled`, XMP > IIM > EXIF (MWG Description).
- **Write-sync:** write all three; IIM/EXIF receive `x-default` (or the sole
  language if `x-default` is absent).

### `iptc.photo.copyrightNotice` (lang-alt)

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.dc.rights` | IPTC-TR `dc:rights` |
| IIM | `Iptc.Application2.Copyright` | IPTC-TR `2:116` |
| EXIF | `Exif.Image.Copyright` | IPTC-MG `IFD0:Copyright` |

Same normalization, precedence, classification, and write-sync as description
(MWG Copyright / IPTC-MG).

### `iptc.photo.headline` (text)

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.photoshop.Headline` | IPTC-TR `photoshop:Headline` |
| IIM | `Iptc.Application2.Headline` | IPTC-TR `2:105` |

Not `dc:title` / IIM ObjectName (`2:05`) — that is `iptc.photo.title` if present.
Equivalence: trimmed UTF-8. Disagreement: `reconciled`, XMP > IIM.
**Write-sync:** both representations.

### `iptc.photo.creditLine` (text)

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.photoshop.Credit` | IPTC-TR `photoshop:Credit` |
| IIM | `Iptc.Application2.Credit` | IPTC-TR `2:110` |

Equivalence: trimmed UTF-8. Disagreement: `reconciled`, XMP > IIM.
**Write-sync:** both representations.

### `iptc.photo.dateCreated` (date-time) — heart of Phase 1

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.photoshop.DateCreated` | IPTC-TR `photoshop:DateCreated` |
| EXIF | `Exif.Photo.DateTimeOriginal` plus companion `Exif.Photo.SubSecTimeOriginal` and `Exif.Photo.OffsetTimeOriginal` when present | IPTC-MG `ExifIFD:DateTimeOriginal+SubSecTimeOriginal+OffsetTimeOriginal` |
| EXIF | `Exif.Image.DateTimeOriginal` plus companion `Exif.Image.SubSecTimeOriginal` and `Exif.Image.OffsetTimeOriginal` when present | C16/C19: IFD0 copy as DNG writes it; same EXIF family/rank as ExifIFD |
| IIM | `Iptc.Application2.DateCreated` (`2:55`) plus `Iptc.Application2.TimeCreated` (`2:60`) | IPTC-TR “Date Created + Time Created” |
| XMP (same-tier) | `Xmp.exif.DateTimeOriginal` | MWG / ExifTool-MWG additional XMP encoding |

Parse into `umm::DateTime` without guessing absent components:

- EXIF civil time `YYYY:MM:DD HH:MM:SS`; sub-second digits; offset `±HH:MM` or `Z`.
- IIM date `YYYYMMDD` / `YYYY:MM:DD` / `YYYY-MM-DD` and time `HHMMSS` / `HH:MM:SS` with optional zone.
- XMP ISO-8601 / Photoshop forms (`YYYY-MM-DDTHH:MM:SS` with optional fraction and offset).

**Equivalence:** every component present on both values is equal. A date-only IIM
value is equivalent to a date-time whose date matches (extra time is more
complete, not a conflict). An absent offset is not equal to `Z` and is not
conflicted with another absent offset.

**Most complete merge** (equivalent path): union of present components.

**Disagreement:**

- Cross-family (XMP photoshop vs EXIF vs IIM): `reconciled`. Precedence:
  `Xmp.photoshop.DateCreated` > EXIF DateTimeOriginal family > IIM date+time
  (ExifTool-MWG `DateTimeOriginal` compatibility: XMP-photoshop first).
- Same-tier XMP (`photoshop:DateCreated` vs `exif:DateTimeOriginal`) with
  unequal normalized values: `conflict` (unranked).

`Exif.Image.DateTime` / `Exif.Photo.DateTimeDigitized` are **not** Date Created
(MWG distinguishes ModifyDate / CreateDate). They stay in `Metadata::dumpUnmapped()`.

**Write-sync:** write photoshop DateCreated, EXIF DateTimeOriginal (+ subsec +
offset when known), and IIM DateCreated+TimeCreated. Do not invent an offset.

### `iptc.photo.keywords` (text list)

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.dc.subject` | IPTC-TR `dc:subject` |
| IIM | `Iptc.Application2.Keywords` | IPTC-TR `2:25` |

- Equivalence: set equality (order ignored). Stored order is the preferred
  group's order.
- Disagreement: `reconciled`, XMP > IIM (MWG Keywords; libumm does **not**
  silently union unequal sets — that would hide a source's extra terms).
- **Write-sync:** both representations; full canonical list.

### `iptc.photo.imageRating` (real)

| Family | Base keys | Origin |
| --- | --- | --- |
| XMP | `Xmp.xmp.Rating` | IPTC-TR `xmp:Rating` |

Single representation in Phase 1. Other rating tags remain unmapped.
**Write-sync:** `Xmp.xmp.Rating` only.

### `iptc.photo.locationCreated` (structure list)

| Family | Rank | Base keys | Origin |
| --- | --- | --- | --- |
| EXIF | 0 | `Exif.GPSInfo.GPSLatitude` + `GPSLatitudeRef` + `GPSLongitude` + `GPSLongitudeRef`; optional `GPSAltitude` + `GPSAltitudeRef` | IPTC-MG GPS tags; EXIF 2.32 GPS IFD; C8 representation of `[0]` GPS |
| XMP-exif | 1 | `Xmp.exif.GPSLatitude` / `GPSLongitude` / optional `GPSAltitude` | IPTC-MG / EXIF XMP; C8 |
| XMP-ext | 2 | `Xmp.Iptc4xmpExt.LocationCreated` | IPTC-TR Extension LocationCreated |

The value is a list of IPTC `Location` structures with TR fields `name`,
`identifiers`, `sublocation`, `city`, `provinceState`, `countryName`,
`countryCode`, `worldRegion`, `gpsLatitude`, `gpsLongitude`, `gpsAltitude`,
and `gpsAltitudeRef`. GPS strings (`DDD,MM.mmmmmmH`, decimal, or decimal plus
hemisphere) are stored as numbers; write-sync emits decimal plus hemisphere.
Equivalence for GPS fields uses 1e-5° and 0.5 m; other shared fields
compare after trim; extra fields on one side are more complete, not a conflict.

Camera EXIF GPS IFD and top-level XMP-exif GPS wrap as a one-entry list whose
only fields are GPS (signed lat/lon; altitude as magnitude plus `gpsAltitudeRef`
0/1). They merge onto `locationCreated[0]` when that entry has no overlapping
fields (H3: never append a second entry for GPS-only). Disagreement on GPS
fields is `reconciled` with **EXIF > XMP-exif > struct** (GPS is native EXIF;
XMP-exif vs struct is cross-family, not same-tier `conflict`). GPS date/time
and `GPSImgDirection` stay unmapped (H20).

`photoshop:City` / `State` / `Country` and IIM `2:90` / `2:95` / `2:101` are
**not** representations of this property. They belong to `cityLegacy`,
`provinceOrStateLegacy`, and `countryLegacy` (C4b). A side cast onto Location
Shown is `umm::cast` group `locationShownLegacy`.

- **Write-sync:** XMP LocationCreated (table-driven struct encoding) plus EXIF
  GPS IFD and XMP-exif GPS when `[0]` has GPS fields. Does not write photoshop
  or IIM city/state/country.

### `iptc.photo.locationShownInTheImage` (structure list)

Same `Location` struct and GPS codec as Location Created. Base key
`Xmp.Iptc4xmpExt.LocationShown`. Independent of Location Created and of the
legacy city ids.

### Table-driven photo properties (session 39)

Mapped `iptc.photo.*` ids beyond the Phase 1 specials (for example title,
contributor, shownEvent, genre, dataMining, aiSystemUsed) are collected from
XMP using the same datatype dispatch as video. Write-sync for those extras is
XMP-only; IIM/EXIF families remain the Phase 1 specials listed above.

## Accessor transposition (session 40)

Convenience accessors store the **domain-native** shape. Setters take the
photo-native convenience type and transpose when `mediaDomain()` is `video`.
Getters apply the inverse transposition when selecting a video property:
keywords become string lists, creators become name lists (without roles), and
other reversible mappings use the helpers below. This changes only the returned
value; full-id `get()` retains registered types and all stored fields. Provenance
and resolution are unchanged. A CvTerm without a URI yields no convenience value.

| Kind | Photo → video | Lossy notes |
| --- | --- | --- |
| `string_to_lang_alt` (headline) | string → `x-default` lang-alt | Reverse keeps `x-default` (or the sole language); extra languages drop |
| `string_list_to_lang_alt` (keywords) | bag joined with `", "` into `x-default` | Reverse splits on `", "` (same rule as video keyword reconcile) |
| `lang_alt_to_string` (otherConstraints) | `x-default` (or sole language) → string | Extra languages drop |
| `names_to_entity_list` (creator) | name strings → EntityWRole `{name}` lang-alt | Reverse reads `name`; role is not reconstructed |
| `uri_to_cv_term` (digitalSourceType, model/propertyReleaseStatus) | URI → `{cvId}` | Reverse reads `cvId` (and URI-like aliases) |
| `struct_field_subset` (copyrightOwner) | keep `name`/`identifiers` (PLUS aliases mapped) | Video-only `role` and other PLUS fields drop |
| `list_to_single` (licensor) | one Licensor/Entity → single Entity | Setter with 0 or >1 entries on video is `invalid_value`; extras stay only under the full property id |

## Legacy carriers and write-sync (F12)

Some file formats carry metadata in **legacy** containers that are not canonical
representations of any IPTC property: Windows `XP*` tags (`Exif.Image.XPTitle`,
`XPComment`, `XPKeywords`, `XPAuthor`, `XPSubject`), PNG `tEXt`/`iTXt` keywords,
QuickTime user-data atoms, and Lightroom's `Xmp.lr.hierarchicalSubject`. libumm
reads these only through opt-in `umm::cast` up-cast groups (`windowsXP`,
`exifUserComment`, `pngText`, `quickTimeUserData`, `hierarchicalKeywords`); by
default they stay as base entries so nothing is invented from a non-standard
carrier.

**Write-sync policy:** a canonical write never updates or removes a legacy
carrier. Writing `iptc.photo.keywords`, `title`, or any other canonical property
leaves `lr:hierarchicalSubject`, the `XP*` tags, PNG text chunks, and QuickTime
user data byte-for-byte unchanged. The library does not keep legacy copies in
sync, because doing so would either silently rewrite a user's established
carrier or guess a mapping the standards do not define. Any disagreement between
a canonical property and its legacy carrier stays visible through the cast
candidates (`report_casts` / `castCandidates()`), where the user can choose to
up-cast.

- **hierarchicalKeywords (H6, H4):** the leaf term after the last `|` of each
  `lr:hierarchicalSubject` path (`Places|France|Paris` → `Paris`) is unioned into
  `iptc.photo.keywords` — existing keywords keep their order, missing leaves are
  appended, and duplicates are dropped. Up only; one-way.

## Video (MP4/MOV/AVI/MKV/WAV/ASF)

Sniffed file types `MP4`, `MOV`, `AVI`, `MKV`, `WAV`, and `ASF` select the
`iptc.video.*` domain instead of `iptc.photo.*`; BMP selects photo. Shared XMP
encodings (`dc:description`, `photoshop:DateCreated`) must not populate photo
properties on a video file. AVI and WAV can contain XMP in RIFF `_PMX`, and ASF
can contain XMP in its XMP object; these use the same registry mappings as other
XMP. RIFF INFO and Matroska tags do not become representations merely because
their names resemble canonical properties. WAV uses VMH audio properties.
BMP, AVI, MKV, WAV, and ASF are sidecar-only for writes.
For these containers, `propertyAccess` under `embedded_only` reports
`container_read_only`; with a sidecar-enabled policy it reports the outcome of
the sidecar write instead.

### Read precedence (video)

**XMP > QuickTime Keys / UserData / ItemList**

Cross-family disagreement is `reconciled` with that ranking. Same-tier
disagreement remains `conflict`. Movie-header `QuickTime.CreateDate` is **not**
a `dateCreated` representation (C7); it is the `videoCreated` upcast
(`approximate`). QuickTime GPS is **not** a GPS representation (C7); it is the
`capturePosition` cast.

Movie-header `QuickTime.CreateDate` is often stored as UTC with **no offset
field**. libumm does **not** invent UTC (`+00:00`) for a naive header date.
`QuickTime.Keys.CreationDate` (`com.apple.quicktime.creationdate`) may include an
offset; missing vs present offset stays equivalent (`opt_equal`).

### Table-driven video properties (session 38)

Every non-deferred video id in the generated cross-media map is reconciled and
write-synced from registry `PropertyDef` rows (XMP namespace+property, datatype,
and real `com.apple.quicktime.*` keys). See
[2026-09-30-table-driven-video-pipeline.md](analysis/2026-09-30-table-driven-video-pipeline.md).

| Shape | Read | Write |
| --- | --- | --- |
| lang-alt | XMP; QT plain text as `x-default` when mapped | XMP LangAlt + QT plain text |
| text / uri | XMP (and QT when mapped) | XMP string (+ QT when mapped) |
| date-time | XMP rank 0; QT Keys `CreationDate` rank 1 | XMP + Keys `CreationDate` |
| structure | JSON / ExifTool struct; a plain URI wraps as `{cvId}` | ExifTool struct, or the URI string when URI-like |
| structure list | JSON array / repeated structs; a name bag wraps as Entity `name` | structs, name bag, or URI strings |

Phase-1 specials stay behavior-identical:

| Family | Base keys |
| --- | --- |
| XMP | Registry `xmp_property` (plus `Xmp.dc.creator` names flattened to EntityWRole `name`) |
| QuickTime | `QuickTime.Keys.Title`, `Keys.Description`, `ItemList.Artist` / `Keys` Author/Director, `Keys.Copyright`, `Keys.Keywords`, `Keys.CreationDate` |
| Movie header | `QuickTime.CreateDate` / `ModifyDate` stay base entries (casts `videoCreated` / `videoModified`, not representations) |

`iptc.video.title` / `description` / `copyrightNotice` / `keywords` are lang-alt.
`iptc.video.creator` is a structure list (`name` only for Phase 1 string sources).
`iptc.video.keywords` joins bag values into `x-default` (VMH types the property as lang-alt).
Creator write emits `Xmp.dc.creator` + `QuickTime.Artist` only (not a second same-tier XMP Creator group).

**Write-sync:** each property expands to its XMP encoding plus a QuickTime key
when the registry names a real apple key (scalar types only, plus creator).
`umm::write` then keeps the families named by `StorageDecision::formats`.
MP4/MOV ExifTool rows expose XMP plus `container_gps` (QuickTime); requesting
`backend: "exiv2"` is `unsupported_capability`. Sidecar-only writes keep XMP
only, as for stills.

### `iptc.video.locationShot` GPS

`locationShot` is the video Location list. Its GPS fields come from the XMP
LocationCreated struct (same codec as photo). Top-level `Xmp.exif.GPS*` on a
video file is **not** a representation (C8). QuickTime Keys `location.ISO6709`
and UserData `GPSCoordinates` are **not** representations of `locationShot`
GPS (C7); they are the `capturePosition` cast group. Upcast to fill
`locationShot[0]` GPS; default `umm::write` on video downcasts
`capturePosition` when `[0]` has GPS.
Keys location is eligible only when `location.role` is zero or absent (H18);
invalid, empty, nonzero, or ambiguous roles fail closed. ExifTool's
`Keys:GPSCoordinates` is normalized to `QuickTime.Keys.location.ISO6709`;
`dumpValue` retains the historical `QuickTime.Keys.GPSCoordinates` lookup alias.
Source priority is Keys, UserData `GPSCoordinates` (©xyz), UserData
`LocationInformation` (loci), then actual EXIF GPS. The loci source uses its own
shooting role, independent of Keys; malformed or ambiguous loci fields and
explicit non-Earth bodies are rejected.
No coordinate-equality inference is used to identify a Composite source.
Composite GPS stays under `ExifTool.Composite.*` as read-only derived
diagnostics, never actual EXIF GPS or a capture-position source. Full and
selective reads request actual GPS entries independently.

Downcasting preserves Keys when its role is nonzero or invalid, even with
`force`, and never changes the role. An independent UserData ©xyz write remains
eligible. Existing differing eligible destinations require `force`; an equal
Keys value does not suppress creation or conflict checking of UserData.
Explicit `umm::cast(..., down, ...)` carries `CastOptions::force` through the
normal atomic write pipeline; ordinary `umm::write` never implicitly forces.
`umm::write` checks the destination's current base metadata, not a possibly
absent or stale payload snapshot, before applying this protection. It does not
rewrite loci.

**Write-sync:** XMP LocationCreated struct only. QuickTime GPS is written only
by the `capturePosition` downcast.

### R3 (per-property dispatch)

Session 38 replaced the closed Phase-1-sized video `if` chains with a
table-driven engine over generated `PropertyDef` rows and the cross-media map.
Session 39 feeds the same engine the remaining mapped `iptc.photo.*` ids
(XMP-only write-sync for those extras). The original R3 deferral is superseded
by
[2026-09-30-table-driven-video-pipeline.md](analysis/2026-09-30-table-driven-video-pipeline.md).

## Sidecars

A media file and an XMP sidecar with the **same stem** in the **same directory**
are one asset (concept.md §28). Pairing uses the `.xmp` extension. On
all platforms `.xmp` is tried first, then `.XMP` (including case-sensitive
Windows directories). On case-insensitive filesystems the OS resolves the name.
A path that is itself
`.xmp` is a standalone sidecar and is not paired with another sidecar.

`ReadOptions::merge_sidecar` (default true) reads the paired sidecar when it
exists and feeds it to reconciliation as an additional source. Sidecar files
are XMP carriers: only `Xmp.*` base entries are used even if a backend also
projects EXIF/IIM copies. `false` reads embedded metadata only. A missing
sidecar is not an error unless `ReadOptions::sidecar_required` is true, in
which case the read fails with `ErrorCode::io_not_found`. A sidecar that
exists but cannot be parsed fails the read.

`SourceRef::container` is `"embedded"` or `"sidecar"`. No source is dropped.

### Sidecar vs embedded precedence

Sidecar XMP and embedded XMP are **same-tier XMP**. They are grouped separately
so a sidecar `Xmp.dc.creator` is never concatenated with the embedded XMP list.
Read-only RAW types with `sidecar_recommended` (session 19) use this same
pairing: sidecar XMP is still same-tier as any embedded XMP; writes under
`StoragePolicy::preferred` go to the sidecar without a format-specific path.

- Equal after normalization: `equivalent` (or `reconciled` against IIM/EXIF if
  those disagree).
- Unequal: `conflict`. libumm does **not** pick a winner by mtime. The
  sidecar-newer vs embedded-newer situation is this conflict class (the
  `sidecar/paired.*` fixtures). `value` is the first group in document order
  (embedded XMP, then sidecar XMP, then IIM, then EXIF for default-ranked
  properties). `preferred_source` is that group's primary key. Every origin
  remains in `sources`.
- For sidecar-only BMP, MKV, AVI, WAV and ASF, sidecar XMP comes first among
  same-tier candidates, so a sidecar edit is visible on the next merged read.
  Disagreement is still an unresolved `conflict`, and both candidates and
  sources remain available. Family precedence (including GPS) is unchanged.
  Other formats, including read-only RAW, retain embedded-first ordering.
- Sidecar XMP present and embedded XMP absent: sidecar XMP is the XMP group
  and still outranks IIM/EXIF (`reconciled` / `single` as usual).

`conflicts_as_errors` treats sidecar-vs-embedded `conflict` like any other.

### Sidecar write

`StoragePolicy::sidecar_only` writes **only** the XMP representations of
write-sync to the existing paired sidecar, or the `.xmp` path if none exists,
through the same
temp + atomic rename path (M3). The media file is not modified.

`StoragePolicy::sidecar_required` always writes the sidecar. If embedded
writes are also available and the type is not `sidecar_recommended`,
`evaluateStorage` returns `Method::mixed` and `umm::write` updates embedded
formats and the XMP sidecar in one call (embedded first, then sidecar). Types
with `sidecar_recommended` (read-only RAW) stay sidecar-only. A mixed write
that fails to produce the sidecar is an error even if the embedded file was
already replaced; there is no multi-file rollback.

### Synchronization

`synchronize(path, options)` reads (or uses `SyncOptions::metadata` from
`merge`), then writes the canonical state so the selected carriers agree.

| `SyncDirection` | Read | Write |
| --- | --- | --- |
| `both` (default) | merged embedded + sidecar | embedded (when writable) and sidecar |
| `embedded_to_sidecar` | embedded only | sidecar only (media bytes unchanged) |
| `sidecar_to_embedded` | sidecar only | embedded only |

`both` fails with `conflict_unresolved` when any property is still
`Resolution::conflict`; call `merge` first. Each carrier write uses
`mutate_file_atomically`. If the embedded write succeeds and the sidecar
write fails, the error message reports that partial state and the embedded
file is left updated.

## Conflict resolution API

`detectConflict(path, options)` runs the same read pipeline as `umm::read`
(backends, sidecar pairing, grouping, classification). It does **not** add a
second reconciliation engine. The report contains:

- `metadata` — the same canonical `Metadata` `read()` would return (when the
  call succeeds).
- `entries` — one `ConflictEntry` per canonical property whose groups
  **disagreed**. That is both `Resolution::conflict` (unranked same-tier, e.g.
  embedded XMP vs sidecar XMP) and `Resolution::reconciled` (policy already
  picked a winner, e.g. XMP vs IIM vs EXIF on `full-conflicting`, or XMP vs
  QuickTime on `video/conflicting.mp4`). `single` and `equivalent` are omitted.

Each entry lists every group's parsed `Value` with its `SourceRef`s (`base_key`,
`backend`, `container`) and grouping `family`, plus the policy's
`preferred_source` (the winning group's primary base key). Same-family embedded
disagreement, embedded-vs-sidecar disagreement, and video container-vs-XMP
disagreement share this one enumeration path.

`ReadOptions::conflicts_as_errors` has the same meaning as for `read`: if any
property is `conflict`, the call fails with `ErrorCode::conflict_unresolved`.
`reconciled` disagreements are not errors; they still appear in `entries` when
the call succeeds.

`merge(metadata, entry, source, container = {})` resolves one disagreed
property by choosing a candidate already listed in `entry`. `source` matches a
`SourceRef::base_key` on that entry. When the same base key exists in more than
one candidate (embedded XMP vs sidecar XMP), `container` must be `"embedded"`
or `"sidecar"`. The property's `value` becomes that candidate's value;
`resolution` becomes `reconciled`; `preferred_source` is `source`. **Every**
source already recorded on the property remains listed — losing candidates are
never dropped. This does not write files (session 24).

`merge(metadata, property_id, value)` is a user-supplied override. `resolution`
becomes `reconciled`; `preferred_source` is **empty** (empty means user-supplied,
not a base key); existing sources are retained. This is the documented equivalent
of a preferred-source choice when the application supplies a new value.

`Metadata::set(property_id, Value)` still replaces provenance with
`Resolution::single` and empty sources. Applications that need to keep
candidates must use `merge`.

### Persisting one selected value

`resolveConflict(path, property_id, value, ResolveOptions)` explicitly persists
one canonical value across **all currently contributing carriers**. Pass a full
registry id and a `ConflictCandidate::value`, or supply a canonical override.
Unlike `merge`, this writes files. Unlike `synchronize`, it targets only one
property and does not require resolving unrelated conflicts first.

The resolver reads the current asset, validates the value's datatype, and
preflights storage capabilities for every contributing carrier. It uses the
normal write-sync mappings, updates writable representations, and removes
contributing representations that those mappings cannot express for the chosen
value (for example, EXIF dates when selecting a year-only date). Legacy cast
sources and unrelated properties are not synchronized or removed. It does not
create a carrier that did not contribute. A property without contributing
representations fails with `invalid_value`; an unwritable contributor or a value
with no writable representation fails with `unsupported_capability`.

`ResolveReport::carriers` identifies each changed container (`embedded` or
`sidecar`) with its `written` and `removed` base keys. `metadata` is a fresh
merged read. Success requires that read to contain the chosen value and **no
disagreement for that property**, including policy-reconciled disagreement.
Unrelated conflicts may remain. Failed verification returns `conflict_unresolved`
(or the read error), never successful resolution. Lossy mappings may therefore
write successfully but fail verification.

Each carrier uses temp-file + atomic replacement, embedded first, with no
multi-file transaction or rollback. `ResolveOptions::durable` defaults to false;
when true it uses the same per-platform flush sequence as `WriteOptions::durable`
on each carrier. This does not make the pair crash-atomic: a crash or failure
between replacements can leave a partially resolved asset. A pre-rename failure
leaves that carrier unchanged; a post-rename flush failure can leave it updated
despite returning an error. For write, cancellation, and verification failures,
`Error::detail` identifies completed carriers and the failing phase. Read the
asset again before retrying; completed writes are not undone. Other writers are
not excluded for the duration of the operation, so callers needing asset-wide
isolation must serialize mutations themselves.

## Accessor transposition

Convenience accessors store the **domain-native** property (no shadow
storage). Transposition runs only inside the accessor; `get`/`set` with a
full registry id is unchanged. Getters apply defined inverse transpositions to
video values; `shownEvent()` always returns an Entity list.

| Accessor | Photo storage | Video storage | Lossy direction |
| --- | --- | --- | --- |
| `locationCreated` | `iptc.photo.locationCreated` Location list, including `gpsAltitudeRef` | `iptc.video.locationShot`; `gpsAltitudeRef` is dropped on set | Photo → video drops `gpsAltitudeRef` (absent from the VMH Location struct). |
| `shownEvent` | `eventName` (lang-alt) + `eventIdentifier` (uri list) | one Entity in `iptc.video.shownEvent` | Photo can represent one name; extra video entities stay reachable only via the full id. |
| `featuredOrganisation` | string list | Entity list (`name` only) | Video roles/identifiers are not representable on the photo accessor. |
| `supplier` | ImageSupplier list | single Entity (`name`/`identifiers`) | Setter with more than one entry on video returns `invalid_value`. |

`objectShown` remains deferred: ArtworkOrObject → Entity would keep only
`title`↔`name`.

## Cross-backend identity

Exiv2 and ExifTool must produce the same canonical **values** and
**classifications** for agreeing fixtures. `SourceRef::backend` differs by
adapter. Source key sets may differ when a backend omits an empty companion tag
(no `SubSecTimeOriginal` written). Documented GPS tolerance is `1e-5` degrees;
altitude within `0.5 m` when both present; missing vs present offset or altitude
stays equivalent (`opt_equal` / prefix rule).

Session 28 turns this into a maintained suite: write with one backend, read with
the other, and compare canonical `Metadata` (values, families the reader can see,
provenance classification). Byte-equality is not the goal. Capability data skips
pairs where a backend does not claim access. Accepted mismatches are listed in
`tests/verification/ledger.json` with a reason; unexplained divergence fails CI.
