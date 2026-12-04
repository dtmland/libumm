# Canonical model

libumm’s public vocabulary is the IPTC Photo Metadata 2025.1 and IPTC Video
Metadata Hub 1.7 registry ids. File-stored tags are **base** metadata (C18).
This page is the developer map of layers, representation versus cast (C7), the
cast-rule schema, conversion heuristics, and how to add a rule. Design rationale
stays in
[2026-10-03-casting-and-canonical-model-decisions.md](../analysis/2026-10-03-casting-and-canonical-model-decisions.md).

## Layers (L0–L3)

| Layer | What it is | Who defines it | Behavior |
|---|---|---|---|
| L0 Base | Every backend entry (`Exif.Photo.DateTimeOriginal`, `QuickTime.Keys.CreationDate`, …) | The file | `dumpAll()` / `dumpUnmapped()` |
| L1 Representation | A base key a **standard** says stores a canonical property | IPTC TR, VMH, Mapping Guidelines, MWG, XMP of those EXIF tags | Automatic on every `umm::read` / `umm::write` |
| L2 Cast | A curated link that is not a representation (up/down) or between two canonical ids (side) | `registry/casts/` | Opt-in: `ReadOptions::report_casts`, `umm::cast`, `WriteOptions::downcast` |
| L3 Cross-media | Short names spanning a photo id and a video id | `registry/mappings/cross-media-accessors.json` | Naming only; never decides what is read |

**Base** means metadata as stored in a file (`BaseKey` / `BaseEntry`).
**Unmapped** means a base entry that no canonical property consumed as a
representation. **RAW** means camera image formats only.

`resolveConflict(path, property_id, value)` persists one canonical choice through
L1 mappings across its contributing carriers, removing superseded
representations when necessary. It does not apply L2 casts. Its report contains
per-carrier changes and fresh read-back metadata; unresolved or policy-reconciled
disagreement for the chosen property prevents success. See the
[resolution and failure contract](../reconciliation-policy.md#persisting-one-selected-value).

## Representation versus cast (C7)

A base key is a representation only when one of these sources defines the link:

1. IPTC Photo Metadata Technical Reference
2. IPTC Video Metadata Hub 1.7 mapping tables (including Apple QuickTime)
3. IPTC Photo Metadata Mapping Guidelines (`registry/mappings/iptc-exif-overlay.json`)
4. MWG as implemented by ExifTool `MWG.pm` (S4b)
5. The XMP projection of those EXIF tags

Every other link is a **cast**. Representation always wins.

Consequences already in the engine:

- Keys `CreationDate` (`QuickTime.Keys.CreationDate`) is video `dateCreated`.
- Movie-header `QuickTime.CreateDate` is **not** `dateCreated`; it is the
  `videoCreated` upcast (`approximate`, C19). Many phones write only the movie
  header.
- QuickTime Keys `location.ISO6709` and UserData `GPSCoordinates` are **not**
  video GPS representations; they are the `capturePosition` group.
- ExifTool Keys / UserData / ItemList stay in the base key
  (`QuickTime.Keys.…`) so those sources are distinguishable.
- There is no EXIF canonical domain (C17). Camera EXIF GPS is a
  representation of `locationCreated[0]` GPS on photos.

## Cast API (C9–C12a)

`umm::cast(path, direction, CastOptions)` returns `Result<CastReport>`.
`CastOptions::dry_run` defaults to true (preview, no write). Apply with
`dry_run = false`, then `umm::write`. `include_approximate` is required to
apply H15/H16-style rules (`videoCreated` in the first set). `force` overwrites
a different target (`needs_force`). `groups` empty means every group for that
direction.

Statuses per group: `can_cast`, `equal`, `needs_force`, `source_empty`
(omitted from reports), `target_not_storable`, `ambiguous`.

`ReadOptions::report_casts` (default off) fills `Metadata::castCandidates()`.
`ReadOptions::upcast` (`nullopt` or empty = none) applies named up groups after
reconcile, in memory only. Only `can_cast` rows apply. Naming an approximate
group is the opt-in (`videoCreated`). Provenance uses container `cast:<group>`
and the source base key. `describe` stays opt-in and does not apply upcasts.
`WriteOptions::downcast`: `nullopt` = library default (`capturePosition` on
video); empty vector = none.

`capturePosition` reads Keys only for absent/zero `location.role`; invalid
qualifiers fail closed. UserData ©xyz, UserData loci (own shooting role), and
actual EXIF GPS remain independent sources. Derived Composite GPS retains
`ExifTool.Composite.*` identity and never supplies shooting GPS. Downcasts
preserve nonshooting/invalid-role Keys even with force; an independent ©xyz
destination remains eligible. Writes check the live destination role.

Cast-rule sources are flagged on `dumpAll()` / `dumpUnmapped()`
(`BaseEntry::cast_source`).
For `regionsPeople`, embedded and sidecar regions are matched separately.
Provenance records the accepted name keys (and MWG type keys); structured
backend values use their containing key. When the same key occurs in both
carriers, cast provenance does not identify which carrier supplied it.

`videoTechnical` is one-way and multi-target. Evaluation follows
`source_priority`, not file order. Frame size is emitted only when both
dimensions are present. Rotation `0` is orientation `1`. Movie-level
`QuickTime.MatrixStructure` is not a source (it stays identity when the track
is rotated). Synthetic `Xmp.video.*` / `Xmp.audio.*` keys are cast sources
only and are never written.

## Technical view (C17, F11)

`Metadata::technical()` is a read-only, non-canonical view. It is not a
registry domain and is not written. Session 65 defines the types and the
generated source table (`registry/technical/sources.json` →
`src/generated/technical_sources.hpp`). `umm::read` fills the view from that
table after reconcile. Video make, model, lens, orientation, and pixel size
use the table even when `ReadOptions::upcast` does not name `recordingDevice`
or `videoTechnical`; canonical video values are a fallback only when the table
misses a field. Selective reads accept the pseudo-ids `technical.cameraMake`,
`technical.cameraModel`, `technical.lensModel`, `technical.orientation`, and
`technical.pixelSize`. `propertyAccess` reports them as `property_read_only`.
Container pixel facts that are not stored metadata travel in
`BaseDocument::intrinsics`; `dumpAll()` is unchanged. `assignTechnical` is a
read-pipeline hook, not a write API.

## First rule set

| Group | Direction | Notes |
|---|---|---|
| `capturePosition` | up | Keys ISO6709 → UserData GPS → EXIF GPS → `locationShot[0].gps*` (H1–H3, H9–H11, H17, H18, H20) |
| `capturePosition` | down | `locationShot[0]` GPS → Keys `location.ISO6709` and UserData `GPSCoordinates` as ISO 6709 |
| `videoCreated` | up | Movie-header `CreateDate` → `iptc.video.dateCreated`; `approximate` (H12, H16) |
| `videoModified` | up | Movie-header `ModifyDate` → `iptc.video.dateModified` (H12) |
| `recordingDevice` | up | Keys Make/Model, EXIF Make/Model/serial/lens, GoPro tags → Device struct (H8) |
| `videoTechnical` | up | One-way QuickTime duration, frame size, rate, coding, audio, rotation → VMH technical ids (H11). Multi-target; provenance is the target's own source key |
| `locationShownLegacy` | side | Legacy city/state/country/countryCode/sublocation ↔ `locationShownInTheImage[0]` (H3, H14; MWG Location Shown) |
| `personShown` | side | `personShownInTheImage` ↔ details `name` (H4 union) |
| `regionsPeople` | up | MWG Face names and Microsoft people names → `personShownInTheImage` (F13, H4); no region synchronization |
| `creatorImageCreator` | side | `creator` ↔ `imageCreator[*].imageCreatorName` (H4 union) |
| `windowsXP` | up | `XPTitle` / `XPComment` / `XPSubject` / `XPKeywords` / `XPAuthor` → photo title, description, keywords, creator (H5, H7, H17). One candidate per target |
| `exifUserComment` | up | `UserComment` → photo description; `approximate` (H16). Does not replace a nonempty description |
| `pngText` | up | PNG Title/Author/Description/Copyright → photo title, creator, description, copyrightNotice (H5, H7) |
| `quickTimeUserData` | up | UserData ©nam/©ART/©des/©day → video title, creator, description, dateCreated (H7, H8, H12). Exact UserData keys; no invented offset |

H3 never appends a second location entry. H15/H16 apply only with
`include_approximate`. H19 and H21 are not implemented. Legacy and container
text casts are up-only (F12): a canonical write does not update or remove
`XP*`, `UserComment`, PNG text, or QuickTime user-data text. An existing
canonical value wins (`equal` / `needs_force`) and does not block other
targets in the same group. `XP*` UCS-2LE byte lists and `UserComment` charset
prefixes are decoded in the cast. JIS `UserComment` is `ambiguous`. Keyword
and author lists split on `;` (H5; the cast schema has no separator field).

## Cast-rule schema (`registry/casts/`)

One JSON object per group file. Curated, not IPTC-imported. UTF-8, LF, 2-space
indent, trailing newline. Codegen: `tools/registry/generate_cpp.py --casts-dir`
→ `src/generated/cast_rules.hpp`.

**Group**

| Field | Type | Meaning |
|---|---|---|
| `id` | string | Group id (`capturePosition`, `videoCreated`, …) |
| `direction` | `up` \| `down` \| `side` | Cast direction |
| `partial` | bool | Curated / incomplete |
| `approximate` | bool | Apply only with `include_approximate` |
| `one_way` | bool | No reverse group |
| `citation` | string | Why this is a cast, not a representation |
| `source_priority` | string[] | Rule ids in evaluation order |
| `rules` | object[] | Member rules |

**Rule**

| Field | Type | Meaning |
|---|---|---|
| `id` | string | Unique within the group |
| `source` / `target` | endpoint | See below |
| `heuristic` | `H1`…`H21` | Named conversion |
| `citation` | string | Per-rule evidence |

**Endpoint:** `kind` is `base_key`, `property`, or `property_field`; `key` is
the base key or property id; `field` / `index` optional for struct fields.

## Heuristics H1–H21

| # | Case | Default |
|---|---|---|
| H1 | List → single | First entry |
| H2 | Single → empty list | Create `[0]` |
| H3 | Single → non-empty list | Merge into `[0]`; never append |
| H4 | List ↔ list, same concept | Union by display value |
| H5 | Joined string ↔ list | Split/join on the declared separator |
| H6 | Hierarchical ↔ flat | Leaf term, then H4 (later) |
| H7 | lang-alt ↔ string | `x-default`, else only language, else `ambiguous` |
| H8 | Struct ↔ scalar | Field-level merge (as H3) |
| H9 | Fan-out | Parse one encoding into several fields |
| H10 | Fan-in | Combine per rule (GPS refs) |
| H11 | Units / encodings | Canonical datatype; 1e-5° / 0.5 m |
| H12 | Dates / offsets | Never invent an offset |
| H13 | Split ↔ combined | Date + time; missing time stays date-only |
| H14 | Length limits | Truncate only with `force` |
| H15 | Code ↔ CV term | Pattern match only; else `ambiguous` (not in first set) |
| H16 | Semantic near-miss | `approximate`; `include_approximate` |
| H17 | Sources disagree | First non-empty in group priority; report |
| H18 | Role filter | Keys location only when `location.role` is 0 or absent |
| H19 | Paired parallel lists | Not implemented |
| H20 | Lost fields | Partial; extras stay unmapped |
| H21 | Capture-time sanity | Deferred; never auto-correct |

## How to add a rule

1. Classify the link with C7. If a listed standard already defines it, add a
   representation (registry / overlay), not a cast.
2. Add `registry/casts/<group>.json` with the group/rule schema and a citation.
3. Regenerate `src/generated/cast_rules.hpp` (`generate_cpp.py --casts-dir`).
4. If the conversion is not already handled in `src/core/cast.cpp`
   (`evaluate_group` / apply helpers), add the heuristic there. Do not put
   `ns:prop` strings in `src/` outside `src/generated/`.
5. Add dry-run and apply tests (unit; backend on each backend that claims the
   target). Update this page and the user guide if the group is user-visible.
