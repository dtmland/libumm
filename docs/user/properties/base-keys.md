# Base keys

> **GENERATED** from the IPTC registries, `registry/mappings/`, and `registry/casts/` by `tools/registry/generate_property_reference.py`.
> Do not edit by hand. Decision **C14a**: this is the `umm::describe` / `PropertyMap` data rendered as text. Definitions are copied from the imported Technical References.

File-stored tags that are **not** canonical properties. Cast sources are opt-in links (C7). A short curated list of frequent camera keys stays non-canonical: libumm does not create an EXIF domain (C17).

Listing every ExifTool tag would run to thousands of rows. See [ExifTool tag names](https://exiftool.org/TagNames/), [EXIF tags](https://exiftool.org/TagNames/EXIF.html), and [QuickTime tags](https://exiftool.org/TagNames/QuickTime.html).

Index: [property reference](README.md).

## Cast sources

<a id="Exif.GPSInfo.GPSLatitude"></a>

## `Exif.GPSInfo.GPSLatitude`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLatitude` | H10 — Fan-in: combine per rule (GPS refs) | EXIF GPS IFD combined with latitude/longitude refs (H10); extra GPS tags remain unmapped (H20) |

<a id="Exif.GPSInfo.GPSLongitude"></a>

## `Exif.GPSInfo.GPSLongitude`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLongitude` | H10 — Fan-in: combine per rule (GPS refs) | EXIF GPS IFD combined with latitude/longitude refs (H10); extra GPS tags remain unmapped (H20) |

<a id="Exif.Image.Make"></a>

## `Exif.Image.Make`

Camera manufacturer. Intentionally non-canonical (C17); no EXIF property domain.

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].manufacturer` | H8 — Struct ↔ scalar: field-level merge | EXIF IFD0 Make |

<a id="Exif.Image.Model"></a>

## `Exif.Image.Model`

Camera model. Intentionally non-canonical (C17).

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].modelName` | H8 — Struct ↔ scalar: field-level merge | EXIF IFD0 Model |

<a id="Exif.Image.XPAuthor"></a>

## `Exif.Image.XPAuthor`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `windowsXP` | up | [`iptc.photo.creator`](photo.md#iptc.photo.creator) | H5 — Joined string ↔ list | XPAuthor split on semicolon (H5). The cast schema has no separator field; ';' is fixed in the citation. |

<a id="Exif.Image.XPComment"></a>

## `Exif.Image.XPComment`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `windowsXP` | up | [`iptc.photo.description`](photo.md#iptc.photo.description) | H7 — lang-alt ↔ string via `x-default` | XPComment before XPSubject (H17); lang-alt x-default (H7) |

<a id="Exif.Image.XPKeywords"></a>

## `Exif.Image.XPKeywords`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `windowsXP` | up | [`iptc.photo.keywords`](photo.md#iptc.photo.keywords) | H5 — Joined string ↔ list | XPKeywords split on semicolon (H5). The cast schema has no separator field; ';' is fixed in the citation. |

<a id="Exif.Image.XPSubject"></a>

## `Exif.Image.XPSubject`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `windowsXP` | up | [`iptc.photo.description`](photo.md#iptc.photo.description) | H17 — Sources disagree: first non-empty in group priority | XPSubject fills description only when XPComment is empty; disagreement is reported (H17) |

<a id="Exif.Image.XPTitle"></a>

## `Exif.Image.XPTitle`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `windowsXP` | up | [`iptc.photo.title`](photo.md#iptc.photo.title) | H7 — lang-alt ↔ string via `x-default` | XPTitle UCS-2LE to lang-alt x-default (H7) |

<a id="Exif.Photo.BodySerialNumber"></a>

## `Exif.Photo.BodySerialNumber`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].serialNumber` | H8 — Struct ↔ scalar: field-level merge | EXIF BodySerialNumber |

<a id="Exif.Photo.LensModel"></a>

## `Exif.Photo.LensModel`

Lens model. Intentionally non-canonical.

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].attLensDescription` | H8 — Struct ↔ scalar: field-level merge | EXIF LensModel |

<a id="Exif.Photo.UserComment"></a>

## `Exif.Photo.UserComment`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `exifUserComment` (approximate) | up | [`iptc.photo.description`](photo.md#iptc.photo.description) | H16 — Semantic near-miss: `approximate` | UserComment charset prefix to lang-alt x-default. Approximate (H16); a nonempty description is not replaced unless force. |

<a id="ExifTool.Composite.Rotation"></a>

## `ExifTool.Composite.Rotation`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.orientation`](video.md#iptc.video.orientation) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Composite Rotation degrees; 0/90/180/270 map to EXIF orientation 1/6/3/8 |

<a id="ExifTool.GoPro.CameraSerialNumber"></a>

## `ExifTool.GoPro.CameraSerialNumber`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].serialNumber` | H8 — Struct ↔ scalar: field-level merge | C19 GoPro CameraSerialNumber |

<a id="ExifTool.GoPro.Model"></a>

## `ExifTool.GoPro.Model`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].modelName` | H8 — Struct ↔ scalar: field-level merge | C19 GoPro Model |

<a id="ExifTool.PNG.Author"></a>

## `ExifTool.PNG.Author`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `pngText` | up | [`iptc.photo.creator`](photo.md#iptc.photo.creator) | H5 — Joined string ↔ list | PNG Author split on semicolon (H5). The cast schema has no separator field; ';' is fixed in the citation. |

<a id="ExifTool.PNG.Copyright"></a>

## `ExifTool.PNG.Copyright`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `pngText` | up | [`iptc.photo.copyrightNotice`](photo.md#iptc.photo.copyrightNotice) | H7 — lang-alt ↔ string via `x-default` | PNG Copyright to lang-alt x-default (H7) |

<a id="ExifTool.PNG.Description"></a>

## `ExifTool.PNG.Description`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `pngText` | up | [`iptc.photo.description`](photo.md#iptc.photo.description) | H7 — lang-alt ↔ string via `x-default` | PNG Description to lang-alt x-default (H7) |

<a id="ExifTool.PNG.Title"></a>

## `ExifTool.PNG.Title`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `pngText` | up | [`iptc.photo.title`](photo.md#iptc.photo.title) | H7 — lang-alt ↔ string via `x-default` | PNG Title (tEXt or iTXt) to lang-alt x-default (H7) |

<a id="ExifTool.Track1.CompressorID"></a>

## `ExifTool.Track1.CompressorID`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoCoding`](video.md#iptc.video.videoCoding)`[0].identifiers` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Track1 CompressorID fourcc as Entity identifiers |

<a id="ExifTool.Track1.CompressorName"></a>

## `ExifTool.Track1.CompressorName`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoCoding`](video.md#iptc.video.videoCoding)`[0].name` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Track1 CompressorName as Entity name x-default |

<a id="ExifTool.Track1.ImageHeight"></a>

## `ExifTool.Track1.ImageHeight`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.frameSize`](video.md#iptc.video.frameSize)`[0].heightPixels` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Track1 ImageHeight |

<a id="ExifTool.Track1.ImageWidth"></a>

## `ExifTool.Track1.ImageWidth`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.frameSize`](video.md#iptc.video.frameSize)`[0].widthPixels` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Track1 ImageWidth; sample description, not the movie header |

<a id="ExifTool.Track1.MatrixStructure"></a>

## `ExifTool.Track1.MatrixStructure`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.orientation`](video.md#iptc.video.orientation) | H11 — Units / encodings; 1e-5° / 0.5 m | Track1 display matrix when Composite Rotation is absent; movie-level matrix is not used |

<a id="ExifTool.Track1.MediaDuration"></a>

## `ExifTool.Track1.MediaDuration`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.fileDuration`](video.md#iptc.video.fileDuration) | H11 — Units / encodings; 1e-5° / 0.5 m | Video track MediaDuration when the movie Duration key is absent; not the audio track |

<a id="ExifTool.Track1.VideoFrameRate"></a>

## `ExifTool.Track1.VideoFrameRate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoFrameRate`](video.md#iptc.video.videoFrameRate) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Track1 VideoFrameRate |

<a id="ExifTool.Track2.AudioChannels"></a>

## `ExifTool.Track2.AudioChannels`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.audioChannels`](video.md#iptc.video.audioChannels) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Track2 AudioChannels |

<a id="ExifTool.Track2.AudioSampleRate"></a>

## `ExifTool.Track2.AudioSampleRate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.audioSampleRate`](video.md#iptc.video.audioSampleRate) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool Track2 AudioSampleRate |

<a id="ExifTool.UserData.LocationInformation"></a>

## `ExifTool.UserData.LocationInformation`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLatitude` | H18 — Role filter: Keys location when role is 0 or absent | QuickTime UserData loci / LocationInformation; its own shooting role only, independent of Keys |
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLongitude` | H18 — Role filter: Keys location when role is 0 or absent | QuickTime UserData loci / LocationInformation; its own shooting role only, independent of Keys |

<a id="Png.Text.Description"></a>

## `Png.Text.Description`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `pngText` | up | [`iptc.photo.description`](photo.md#iptc.photo.description) | H17 — Sources disagree: first non-empty in group priority | Exiv2 surfaces only the PNG Description keyword as an image comment (Png.Text.Description). Title, Author, and Copyright are not read. |

<a id="QuickTime.AudioChannels"></a>

## `QuickTime.AudioChannels`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.audioChannels`](video.md#iptc.video.audioChannels) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime AudioChannels when the track group is absent |

<a id="QuickTime.AudioSampleRate"></a>

## `QuickTime.AudioSampleRate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.audioSampleRate`](video.md#iptc.video.audioSampleRate) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime AudioSampleRate when the track group is absent |

<a id="QuickTime.CompressorID"></a>

## `QuickTime.CompressorID`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoCoding`](video.md#iptc.video.videoCoding)`[0].identifiers` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime CompressorID when the track group is absent |

<a id="QuickTime.CompressorName"></a>

## `QuickTime.CompressorName`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoCoding`](video.md#iptc.video.videoCoding)`[0].name` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime CompressorName when the track group is absent |

<a id="QuickTime.CreateDate"></a>

## `QuickTime.CreateDate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoCreated` (approximate) | up | [`iptc.video.dateCreated`](video.md#iptc.video.dateCreated) | H12 — Dates / offsets: never invent an offset | Movie-header CreateDate; never invent a UTC offset (H12) |

<a id="QuickTime.Duration"></a>

## `QuickTime.Duration`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.fileDuration`](video.md#iptc.video.fileDuration) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime:Duration seconds; VideoTime timeFormat seconds (H11) |

<a id="QuickTime.ImageHeight"></a>

## `QuickTime.ImageHeight`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.frameSize`](video.md#iptc.video.frameSize)`[0].heightPixels` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime ImageHeight when the track group is absent |

<a id="QuickTime.ImageWidth"></a>

## `QuickTime.ImageWidth`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.frameSize`](video.md#iptc.video.frameSize)`[0].widthPixels` | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime ImageWidth when the track group is absent |

<a id="QuickTime.Keys.Make"></a>

## `QuickTime.Keys.Make`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].manufacturer` | H8 — Struct ↔ scalar: field-level merge | QuickTime Keys Make |

<a id="QuickTime.Keys.Model"></a>

## `QuickTime.Keys.Model`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `recordingDevice` | up | [`iptc.video.recordingDevice`](video.md#iptc.video.recordingDevice)`[0].modelName` | H8 — Struct ↔ scalar: field-level merge | QuickTime Keys Model |

<a id="QuickTime.Keys.location.ISO6709"></a>

## `QuickTime.Keys.location.ISO6709`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `capturePosition` | down | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLatitude` | H1 — List → single: first entry | First locationShot GPS (H1) to Keys location.ISO6709 and UserData GPSCoordinates |
| `capturePosition` | down | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLongitude` | H1 — List → single: first entry | First locationShot GPS (H1) to Keys location.ISO6709 and UserData GPSCoordinates |
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLatitude` | H11 — Units / encodings; 1e-5° / 0.5 m | Apple QuickTime Keys location.ISO6709; H18 role 0 or absent only |
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLongitude` | H11 — Units / encodings; 1e-5° / 0.5 m | Apple QuickTime Keys location.ISO6709; H18 role 0 or absent only |

<a id="QuickTime.ModifyDate"></a>

## `QuickTime.ModifyDate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoModified` | up | [`iptc.video.dateModified`](video.md#iptc.video.dateModified) | H12 — Dates / offsets: never invent an offset | Movie-header ModifyDate; never invent a UTC offset (H12) |

<a id="QuickTime.Rotation"></a>

## `QuickTime.Rotation`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.orientation`](video.md#iptc.video.orientation) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime Rotation degrees when neither Composite nor the track matrix is present |

<a id="QuickTime.UserData.Artist"></a>

## `QuickTime.UserData.Artist`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `quickTimeUserData` | up | [`iptc.video.creator`](video.md#iptc.video.creator) | H8 — Struct ↔ scalar: field-level merge | UserData ©ART (Artist) to EntityWRole name. Multiple names split on semicolon (H5). The cast schema has no separator field; ';' is fixed in the citation. |

<a id="QuickTime.UserData.ContentCreateDate"></a>

## `QuickTime.UserData.ContentCreateDate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `quickTimeUserData` | up | [`iptc.video.dateCreated`](video.md#iptc.video.dateCreated) | H12 — Dates / offsets: never invent an offset | UserData ©day (ContentCreateDate). Never invent a UTC offset (H12). |

<a id="QuickTime.UserData.Description"></a>

## `QuickTime.UserData.Description`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `quickTimeUserData` | up | [`iptc.video.description`](video.md#iptc.video.description) | H7 — lang-alt ↔ string via `x-default` | UserData ©des (Description) to lang-alt x-default (H7) |

<a id="QuickTime.UserData.GPSCoordinates"></a>

## `QuickTime.UserData.GPSCoordinates`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `capturePosition` | down | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLatitude` | H1 — List → single: first entry | First locationShot GPS (H1) to Keys location.ISO6709 and UserData GPSCoordinates |
| `capturePosition` | down | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLongitude` | H1 — List → single: first entry | First locationShot GPS (H1) to Keys location.ISO6709 and UserData GPSCoordinates |
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLatitude` | H11 — Units / encodings; 1e-5° / 0.5 m | QuickTime UserData copyright-xyz / GPSCoordinates |
| `capturePosition` | up | [`iptc.video.locationShot`](video.md#iptc.video.locationShot)`[0].gpsLongitude` | H11 — Units / encodings; 1e-5° / 0.5 m | QuickTime UserData copyright-xyz / GPSCoordinates |

<a id="QuickTime.UserData.Title"></a>

## `QuickTime.UserData.Title`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `quickTimeUserData` | up | [`iptc.video.title`](video.md#iptc.video.title) | H7 — lang-alt ↔ string via `x-default` | UserData ©nam (Title) to lang-alt x-default (H7). Keys/ItemList Title is not this source. |

<a id="QuickTime.VideoFrameRate"></a>

## `QuickTime.VideoFrameRate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoFrameRate`](video.md#iptc.video.videoFrameRate) | H11 — Units / encodings; 1e-5° / 0.5 m | ExifTool QuickTime VideoFrameRate when the track group is absent |

<a id="Xmp.MP.RegionInfo"></a>

## `Xmp.MP.RegionInfo`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `regionsPeople` | up | [`iptc.photo.personShownInTheImage`](photo.md#iptc.photo.personShownInTheImage) | H4 — List ↔ list: union by display value | Microsoft MPRI Regions PersonDisplayName, unioned by display value. |

<a id="Xmp.audio.ChannelType"></a>

## `Xmp.audio.ChannelType`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.audioChannels`](video.md#iptc.video.audioChannels) | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.audio.ChannelType; cast source only, never written |

<a id="Xmp.audio.SampleRate"></a>

## `Xmp.audio.SampleRate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.audioSampleRate`](video.md#iptc.video.audioSampleRate) | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.audio.SampleRate; cast source only, never written |

<a id="Xmp.lr.hierarchicalSubject"></a>

## `Xmp.lr.hierarchicalSubject`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `hierarchicalKeywords` | up | [`iptc.photo.keywords`](photo.md#iptc.photo.keywords) | H6 — Hierarchical ↔ flat (later) | lr:hierarchicalSubject leaf term after the last '\|' (H6), then union with existing keywords (H4). The cast schema has no separator field; '\|' is fixed in the citation. |

<a id="Xmp.mwg-rs.Regions"></a>

## `Xmp.mwg-rs.Regions`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `regionsPeople` | up | [`iptc.photo.personShownInTheImage`](photo.md#iptc.photo.personShownInTheImage) | H4 — List ↔ list: union by display value | MWG RegionList entries with Type Face and a Name, unioned by display value. |

<a id="Xmp.video.Codec"></a>

## `Xmp.video.Codec`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoCoding`](video.md#iptc.video.videoCoding)`[0].identifiers` | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.video.Codec; cast source only, never written |

<a id="Xmp.video.Compressor"></a>

## `Xmp.video.Compressor`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoCoding`](video.md#iptc.video.videoCoding)`[0].name` | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.video.Compressor; cast source only, never written |

<a id="Xmp.video.Duration"></a>

## `Xmp.video.Duration`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.fileDuration`](video.md#iptc.video.fileDuration) | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.video.Duration milliseconds; cast source only, never written |

<a id="Xmp.video.FrameRate"></a>

## `Xmp.video.FrameRate`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.videoFrameRate`](video.md#iptc.video.videoFrameRate) | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.video.FrameRate; cast source only, never written |

<a id="Xmp.video.Height"></a>

## `Xmp.video.Height`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.frameSize`](video.md#iptc.video.frameSize)`[0].heightPixels` | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.video.Height; cast source only, never written |

<a id="Xmp.video.Width"></a>

## `Xmp.video.Width`

| Group | Direction | Canonical partner | Heuristic | Citation |
|---|---|---|---|---|
| `videoTechnical` | up | [`iptc.video.frameSize`](video.md#iptc.video.frameSize)`[0].widthPixels` | H11 — Units / encodings; 1e-5° / 0.5 m | Exiv2 synthetic Xmp.video.Width; cast source only, never written |

## Frequent camera keys

These tags are common in camera files and stay non-canonical. They are visible through `dumpAll()` / `dumpUnmapped()` unless a cast consumes them.

- [`Exif.Image.Make`](#Exif.Image.Make) — Camera manufacturer. Intentionally non-canonical (C17); no EXIF property domain. Also a cast source (see above).
- [`Exif.Image.Model`](#Exif.Image.Model) — Camera model. Intentionally non-canonical (C17). Also a cast source (see above).
<a id="Exif.Photo.ExposureTime"></a>

### `Exif.Photo.ExposureTime`

Shutter speed. Camera exposure; not a canonical IPTC property.

<a id="Exif.Photo.FNumber"></a>

### `Exif.Photo.FNumber`

Aperture. Camera exposure; not a canonical IPTC property.

<a id="Exif.Photo.ISOSpeedRatings"></a>

### `Exif.Photo.ISOSpeedRatings`

ISO sensitivity. Camera exposure; not a canonical IPTC property.

<a id="Exif.Photo.PhotographicSensitivity"></a>

### `Exif.Photo.PhotographicSensitivity`

ISO sensitivity (Exif 2.3). Camera exposure; not a canonical IPTC property.

<a id="Exif.Photo.FocalLength"></a>

### `Exif.Photo.FocalLength`

Lens focal length. Intentionally non-canonical.

<a id="Exif.Photo.LensMake"></a>

### `Exif.Photo.LensMake`

Lens manufacturer. Intentionally non-canonical.

- [`Exif.Photo.LensModel`](#Exif.Photo.LensModel) — Lens model. Intentionally non-canonical. Also a cast source (see above).
