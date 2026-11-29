# Capability table sources

Vendored as JSON under `registry/capabilities/` so `supported-types.md` and
the capability engine stay offline and drift-checked (decision **M2**).

The upstream tables remain the source of truth for *file-type* coverage.
libumm transcribes them; it does not define new container support.

document: Exiv2 FILE TYPES table
version: snapshot for libumm session 15 (Exiv2 pin in tools/build/backends.env)
url: https://github.com/Exiv2/exiv2/blob/main/exiv2.md
retrieval_date: 2026-09-27

document: Exiv2 GPS write example (Exif.GPSInfo.GPSLatitude)
version: same exiv2.md
url: https://github.com/Exiv2/exiv2/blob/main/exiv2.md
retrieval_date: 2026-09-27

document: ExifTool file types and meta-information formats
version: snapshot for libumm session 15 (ExifTool pin in tools/build/backends.env)
url: https://github.com/exiftool/exiftool/blob/master/README
retrieval_date: 2026-09-27

document: ExifTool geotagging (track → GPS tags, including QuickTime GPSCoordinates)
version: geotag.html
url: https://github.com/exiftool/exiftool/blob/master/html/geotag.html
retrieval_date: 2026-09-27

notes: BMFF types (AVIF, CR3, HEIF, HEIC) are an Exiv2 build option
(enable_bmff=1). libumm acquires Exiv2 with EXIV2_ENABLE_BMFF ON
(cmake/LibummExiv2.cmake). Naked JPEG XL codestreams do not contain
Exif/IPTC/XMP. Exiv2 video is rudimentary read only and disabled in the bundled
build after the session 64 spike.

ExifTool 13.59 `lib/Image/ExifTool/RIFF.pm` identifies `_PMX` XMP in AVI/WAV;
`lib/Image/ExifTool/ASF.pm` identifies the ASF XMP object and cites Adobe's XMP
Specification Part 3. ExifTool reads these but does not write these containers.

document: ffmpeg lavfi AVIF still-picture seed (session 35)
version: ffmpeg 6.1.1 (Ubuntu jammy); libaom-av1 -still-picture 1; 16x16 gray
url: n/a (synthetic; bytes committed in tests/fixtures/generator/generate.py)
retrieval_date: 2026-09-29
notes: ffmpeg has no heif muxer in this pin, so HEIC is not generated. CR3
and JXL2 samples are pinned upstream URLs in tests/corpus/manifest.json
(decision M6). ExifTool 13.59 writes EXIF and XMP in HEIC/AVIF/CR3 but leaves
IPTC-IIM tags unchanged, so those ExifTool capability rows list iptc as none.

The Exiv2 type table is not a guarantee of every layout: on the Tier B HEIC
after ExifTool 13.59 writes metadata, Exiv2 0.28.9 returns image dimensions
but misses the embedded EXIF and XMP. Its `iinf` parser reads a 16-bit count
for this version-2 box (which uses 32 bits); its `iloc` handling of 18-byte
entries also ignores the extent offset when a base offset is present. The
cross-backend regression remains enabled and fails until a safe upstream
fix is available. The ExifTool backend can read the written values.
