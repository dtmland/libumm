#!/usr/bin/env python3
"""Offline contract tests for the Tier A fixture corpus (session 09)."""

from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
FIXTURES = REPO_ROOT / "tests" / "fixtures"
GENERATOR = FIXTURES / "generator" / "generate.py"
BASE_JPEG = FIXTURES / "generator" / "base-16x16-gray.jpg"
BASE_TIFF = FIXTURES / "generator" / "base-16x16-gray.tif"
BASE_PNG = FIXTURES / "generator" / "base-16x16-gray.png"
BASE_WEBP = FIXTURES / "generator" / "base-16x16-gray.webp"
CONFIG = FIXTURES / "generator" / "exiftool.config"
MANIFEST = FIXTURES / "MANIFEST.md"
GITATTRIBUTES = REPO_ROOT / ".gitattributes"

UNICODE_FILENAME = "übüng ünïcode.jpg"
MAX_FILE_BYTES = 100 * 1024
MAX_CORPUS_BYTES = 1024 * 1024
TRUNCATE_BYTES = 64

# docs/test-media-plan.md §2.2
SECTION_22 = (
    "jpeg/minimal.jpg",
    "jpeg/exif-only.jpg",
    "jpeg/iptc-only.jpg",
    "jpeg/xmp-only.jpg",
    "jpeg/full-agreeing.jpg",
    "jpeg/full-conflicting.jpg",
    "jpeg/gps.jpg",
    "jpeg/unicode.jpg",
    "jpeg/makernote.jpg",
    "jpeg/unknown-tags.jpg",
    "sidecar/paired.jpg",
    "sidecar/paired.xmp",
    "sidecar/orphan.xmp",
    f"naming/{UNICODE_FILENAME}",
    "corrupt/truncated.jpg",
)

# Session 17 (docs/developer/implementation-history.md) — JPEG matrix pattern for TIFF.
TIFF_FILES = (
    "tiff/minimal.tif",
    "tiff/exif-only.tif",
    "tiff/iptc-only.tif",
    "tiff/xmp-only.tif",
    "tiff/full-agreeing.tif",
    "tiff/full-conflicting.tif",
    "tiff/gps.tif",
    "tiff/unicode.tif",
)

# Session 18 (docs/developer/implementation-history.md)
PNG_FILES = (
    "png/minimal.png",
    "png/xmp-only.png",
    "png/full-agreeing.png",
    "png/gps.png",
)
WEBP_FILES = (
    "webp/minimal.webp",
    "webp/xmp-only.webp",
    "webp/full-agreeing.webp",
)

# Session 35 (docs/developer/implementation-history.md)
AVIF_FILES = (
    "avif/minimal.avif",
    "avif/xmp-only.avif",
    "avif/full-agreeing.avif",
    "avif/gps.avif",
)

# Session 19 (docs/developer/implementation-history.md)
DNG_FILES = (
    "raw/minimal.dng",
    "raw/full-agreeing.dng",
    "raw/pixel-style.dng",
)

# Session 21 (docs/developer/implementation-history.md)
VIDEO_FILES = (
    "video/minimal.mp4",
    "video/minimal.mov",
    "video/full.mp4",
    "video/gps.mp4",
    "video/conflicting.mp4",
    "video/xmp-shapes.mp4",
)

# Session 51 (C19 / OQ-R1) — real-device tag layouts, synthetic values.
LAYOUT_JPEG_FILES = (
    "jpeg/iphone-heic-layout.jpg",
    "jpeg/pixel-style.jpg",
)
LAYOUT_DNG_FILES = ("raw/pixel-style.dng",)
LAYOUT_VIDEO_FILES = (
    "video/iphone-style.mov",
    "video/gopro-style.mp4",
)

# Session 25 (docs/developer/implementation-history.md) — hand-authored text tracks.
TRACK_FILES = (
    "tracks/straight.gpx",
    "tracks/nmea.nmea",
    "tracks/gaps.gpx",
    "tracks/straight.kml",
    "tracks/malformed.gpx",
    "tracks/malformed.nmea",
)

ENTRY_RE = re.compile(
    r"^### `([^`]+)`\n"
    r"\n"
    r"- \*\*SHA-256:\*\* `([0-9a-f]{64})`\n"
    r"- \*\*Size:\*\* (\d+) bytes\n"
    r"- \*\*Purpose:\*\* (.+)\n"
    r"- \*\*Command:\*\* `(.+)`",
    re.MULTILINE,
)

IGNORE_JSON_PREFIXES = (
    "ExifTool:",
    "System:",
    "Composite:",
    "SourceFile",
    "QuickTime:",
    "Track1:",
    "Track2:",
    "Track3:",
)
IGNORE_JSON_KEYS = ("ItemList:Encoder",)

IGNORE_JSON_KEYS_BY_FIXTURE = {
    "read-only/asf/sample.asf": ("ASF:FileLength",),
}

FFMPEG_MUXER_KEYS = {
    "read-only/mkv/sample.mkv": ("Matroska:Encoder", "Info:MuxingApp", "Info:WritingApp"),
    "read-only/avi/sample.avi": ("RIFF:Software",),
    "read-only/wav/sample.wav": ("RIFF:Software",),
    "read-only/asf/sample.asf": ("ASF:EncodingSettings",),
}


def nfc(text: str) -> str:
    return unicodedata.normalize("NFC", text)


def parse_manifest(text: str) -> dict[str, dict[str, str]]:
    entries: dict[str, dict[str, str]] = {}
    for match in ENTRY_RE.finditer(text):
        relpath, digest, size, purpose, command = match.groups()
        entries[relpath] = {
            "sha256": digest,
            "size": size,
            "purpose": purpose,
            "command": command,
        }
    return entries


def parse_open_items(text: str) -> list[str]:
    match = re.search(
        r"## Open items\n\n(.*)\n## Files\n",
        text,
        re.DOTALL,
    )
    if not match:
        raise AssertionError("MANIFEST.md missing Open items / Files sections")
    items: list[str] = []
    for line in match.group(1).splitlines():
        stripped = line.strip()
        if stripped.startswith("- ") and stripped != "- (none)":
            items.append(stripped[2:])
    return items


def deferred_paths(open_items: list[str]) -> set[str]:
    found: set[str] = set()
    for item in open_items:
        for relpath in SECTION_22:
            if f"`{relpath}`" in item:
                found.add(relpath)
    return found


def discover_exiftool() -> tuple[str, str] | None:
    script = os.environ.get("UMM_EXIFTOOL_SCRIPT", "").strip()
    perl = os.environ.get("UMM_PERL_EXECUTABLE", "").strip()
    if not script:
        cached = REPO_ROOT / ".cache" / "exiftool" / "src" / "exiftool"
        if cached.is_file():
            script = str(cached)
    if not perl:
        found = shutil.which("perl")
        perl = found or ""
    if script and perl and Path(script).is_file():
        return perl, script
    return None


def load_generator():
    spec = importlib.util.spec_from_file_location("umm_fixture_generate", GENERATOR)
    if spec is None or spec.loader is None:
        raise AssertionError(f"cannot load generator {GENERATOR}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def exiftool_json(perl: str, script: str, path: Path) -> dict:
    # Same Windows constraint as the generator: Perl argv uses the system ACP, so
    # Unicode filenames must go through a UTF-8 argfile after `-charset utf8`.
    args = [
        "-charset",
        "filename=UTF8",
        "-charset",
        "IPTC=UTF8",
        "-j",
        "-G1",
        "-a",
        "-s",
        "-n",
        str(path),
    ]
    fd, name = tempfile.mkstemp(prefix="umm-exiftool-", suffix=".args")
    os.close(fd)
    argfile = Path(name)
    try:
        argfile.write_text("\n".join(args) + "\n", encoding="utf-8", newline="\n")
        result = subprocess.run(
            [
                perl,
                script,
                "-config",
                str(CONFIG),
                "-charset",
                "utf8",
                "-@",
                str(argfile),
            ],
            capture_output=True,
            check=False,
        )
    finally:
        argfile.unlink(missing_ok=True)
    stderr = result.stderr.decode("utf-8", errors="replace")
    stdout = result.stdout.decode("utf-8", errors="replace")
    if result.returncode != 0:
        raise AssertionError(f"exiftool failed on {path}: {stderr}")
    if not stdout.strip():
        raise AssertionError(f"exiftool produced empty JSON for {path}: {stderr}")
    payload = json.loads(stdout)
    if not payload:
        return {}
    return payload[0]


def comparable_metadata(record: dict, relpath: str) -> dict:
    return {
        key: (
            "Lavf<version>"
            if key in FFMPEG_MUXER_KEYS.get(relpath, ())
            and isinstance(value, str)
            and re.fullmatch(r"Lavf\d+(?:\.\d+)+", value)
            else value
        )
        for key, value in record.items()
        if key not in IGNORE_JSON_KEYS
        and key not in IGNORE_JSON_KEYS_BY_FIXTURE.get(relpath, ())
        and not any(key == prefix or key.startswith(prefix) for prefix in IGNORE_JSON_PREFIXES)
        and not key.startswith("File:")
    }


class TestFixtureCorpus(unittest.TestCase):
    def test_asf_file_length_is_not_metadata_equivalence(self) -> None:
        committed = {"ASF:FileLength": 4301, "XMP-dc:Title": "Embedded title"}
        regenerated = {"ASF:FileLength": 4298, "XMP-dc:Title": "Embedded title"}
        self.assertEqual(
            comparable_metadata(committed, "read-only/asf/sample.asf"),
            comparable_metadata(regenerated, "read-only/asf/sample.asf"),
        )
        self.assertNotEqual(
            comparable_metadata(committed, "read-only/asf/sample.asf"),
            comparable_metadata(
                {"ASF:FileLength": 4298, "XMP-dc:Title": "Changed"},
                "read-only/asf/sample.asf",
            ),
        )
        self.assertNotEqual(
            comparable_metadata(committed, "read-only/mkv/sample.mkv"),
            comparable_metadata(regenerated, "read-only/mkv/sample.mkv"),
        )

    def test_comparison_normalizes_only_fixture_muxer_versions(self) -> None:
        for relpath, keys in FFMPEG_MUXER_KEYS.items():
            for key in keys:
                with self.subTest(relpath=relpath, key=key):
                    left = {key: "Lavf60.16.100", "XMP-dc:Title": "Embedded title"}
                    right = {key: "Lavf63.1.102", "XMP-dc:Title": "Embedded title"}
                    self.assertEqual(
                        comparable_metadata(left, relpath),
                        comparable_metadata(right, relpath),
                    )
                    self.assertNotEqual(
                        comparable_metadata(left, relpath),
                        comparable_metadata(
                            {key: "Other muxer", "XMP-dc:Title": "Embedded title"},
                            relpath,
                        ),
                    )
                    self.assertNotEqual(
                        comparable_metadata(left, relpath),
                        comparable_metadata({"XMP-dc:Title": "Embedded title"}, relpath),
                    )
                    self.assertNotEqual(
                        comparable_metadata(left, relpath),
                        comparable_metadata(
                            {key: "Lavf63.1.102", "XMP-dc:Title": "Changed"},
                            relpath,
                        ),
                    )
                    self.assertNotEqual(
                        comparable_metadata(left, "another-file"),
                        comparable_metadata(right, "another-file"),
                    )

    def test_required_generator_files_exist(self) -> None:
        for path in (
            GENERATOR,
            BASE_JPEG,
            BASE_TIFF,
            BASE_PNG,
            BASE_WEBP,
            CONFIG,
            MANIFEST,
            GITATTRIBUTES,
        ):
            self.assertTrue(path.is_file(), f"missing {path}")

    def test_generator_passes_unicode_via_utf8_argfile(self) -> None:
        text = GENERATOR.read_text(encoding="utf-8")
        self.assertIn('"-charset"', text)
        self.assertIn('"utf8"', text)
        self.assertIn('"-@"', text)

    def test_exiftool_json_passes_path_via_utf8_argfile(self) -> None:
        captured: dict[str, object] = {}

        def fake_run(cmd, **_kwargs):
            argfile = Path(cmd[-1])
            captured["cmd"] = cmd
            captured["text"] = argfile.read_text(encoding="utf-8")

            class Result:
                returncode = 0
                stdout = b'[{"SourceFile":"x","XMP-dc:Creator":"ok"}]'
                stderr = b""

            return Result()

        original = subprocess.run
        try:
            subprocess.run = fake_run
            record = exiftool_json(
                "perl", str(GENERATOR), FIXTURES / "naming" / UNICODE_FILENAME
            )
        finally:
            subprocess.run = original
        cmd = captured["cmd"]
        self.assertIsInstance(cmd, list)
        self.assertIn("-charset", cmd)
        self.assertIn("utf8", cmd)
        self.assertEqual(cmd[-2], "-@")
        self.assertIn(UNICODE_FILENAME, str(captured["text"]))
        self.assertNotIn(UNICODE_FILENAME, " ".join(str(part) for part in cmd[:-1]))
        self.assertEqual(record.get("XMP-dc:Creator"), "ok")

    def test_exiftool_run_writes_unicode_argfile(self) -> None:
        gen = load_generator()
        captured: dict[str, object] = {}

        def fake_run(cmd, **_kwargs):
            argfile = Path(cmd[-1])
            captured["cmd"] = cmd
            captured["text"] = argfile.read_text(encoding="utf-8")

            class Result:
                returncode = 0
                stdout = b""
                stderr = b""

            return Result()

        original = gen.subprocess.run
        tool = gen.ExifTool(sys.executable, str(GENERATOR), CONFIG)
        try:
            gen.subprocess.run = fake_run
            tool.run(
                [
                    "-overwrite_original",
                    "-XMP-dc:Creator=Jürgen Müller",
                    "-XMP-dc:Description=café — 日本語",
                    "unicode.jpg",
                ]
            )
        finally:
            gen.subprocess.run = original
        cmd = captured["cmd"]
        self.assertIsInstance(cmd, list)
        self.assertIn("-charset", cmd)
        self.assertIn("utf8", cmd)
        self.assertEqual(cmd[-2], "-@")
        text = str(captured["text"])
        self.assertIn("Jürgen Müller", text)
        self.assertIn("日本語", text)

    def test_gitattributes_pins_fixture_encodings(self) -> None:
        text = GITATTRIBUTES.read_text(encoding="utf-8")
        lines = [
            line.strip()
            for line in text.splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        ]
        self.assertTrue(
            any("tests/fixtures/**/*.jpg" in line and "binary" in line for line in lines),
            ".gitattributes must mark JPEG fixtures as binary",
        )
        self.assertTrue(
            any("tests/fixtures/**/*.tif" in line and "binary" in line for line in lines),
            ".gitattributes must mark TIFF fixtures as binary",
        )
        self.assertTrue(
            any("tests/fixtures/**/*.png" in line and "binary" in line for line in lines),
            ".gitattributes must mark PNG fixtures as binary",
        )
        self.assertTrue(
            any(
                "tests/fixtures/**/*.webp" in line and "binary" in line
                for line in lines
            ),
            ".gitattributes must mark WebP fixtures as binary",
        )
        self.assertTrue(
            any("tests/fixtures/**/*.dng" in line and "binary" in line for line in lines),
            ".gitattributes must mark DNG fixtures as binary",
        )
        self.assertTrue(
            any("tests/fixtures/**/*.mp4" in line and "binary" in line for line in lines),
            ".gitattributes must mark MP4 fixtures as binary",
        )
        self.assertTrue(
            any("tests/fixtures/**/*.mov" in line and "binary" in line for line in lines),
            ".gitattributes must mark MOV fixtures as binary",
        )
        self.assertTrue(
            any(
                "tests/fixtures/**/*.avif" in line and "binary" in line
                for line in lines
            ),
            ".gitattributes must mark AVIF fixtures as binary",
        )
        self.assertTrue(
            any(
                "tests/fixtures/**/*.xmp" in line and "eol=lf" in line
                for line in lines
            ),
            ".gitattributes must pin XMP sidecars to LF",
        )
        self.assertTrue(
            any(
                "tests/fixtures/**/*.gpx" in line and "eol=lf" in line
                for line in lines
            ),
            ".gitattributes must pin GPX tracks to LF",
        )
        self.assertTrue(
            any(
                "tests/fixtures/**/*.nmea" in line and "eol=lf" in line
                for line in lines
            ),
            ".gitattributes must pin NMEA tracks to LF",
        )
        self.assertTrue(
            any(
                "tests/fixtures/**/*.kml" in line and "eol=lf" in line
                for line in lines
            ),
            ".gitattributes must pin KML tracks to LF",
        )

    def test_section_22_is_present_or_open(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        open_items = parse_open_items(text)
        deferred = deferred_paths(open_items)
        self.assertTrue(entries, "MANIFEST.md has no file entries")
        for relpath in SECTION_22:
            path = FIXTURES / relpath
            if relpath in deferred:
                self.assertFalse(path.exists(), f"deferred {relpath} should not be committed")
                continue
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")

    def test_c19_layout_jpegs_are_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in LAYOUT_JPEG_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            self.assertTrue(
                path.read_bytes().startswith(b"\xff\xd8"),
                f"{relpath} is not JPEG SOI",
            )

    def test_tiff_matrix_is_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in TIFF_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            data = path.read_bytes()
            self.assertTrue(
                (data.startswith(b"II*\x00") or data.startswith(b"MM\x00*")),
                f"{relpath} is not TIFF magic",
            )

    def test_png_matrix_is_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in PNG_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            self.assertTrue(
                path.read_bytes().startswith(b"\x89PNG\r\n\x1a\n"),
                f"{relpath} is not PNG magic",
            )

    def test_dng_matrix_is_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in DNG_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            data = path.read_bytes()
            self.assertTrue(
                (data.startswith(b"II*\x00") or data.startswith(b"MM\x00*")),
                f"{relpath} is not TIFF/DNG magic",
            )
        open_items = parse_open_items(text)
        self.assertTrue(
            any(
                "RAF/RW2/SR2" in item and "tests/corpus/manifest.json" in item
                for item in open_items
            ),
            "MANIFEST must point proprietary RAW at the Tier B corpus",
        )
        self.assertTrue(
            any(
                "`jpeg/makernote.jpg`" in item
                and "tests/corpus/manifest.json" in item
                for item in open_items
            ),
            "MANIFEST must point jpeg/makernote.jpg at the Tier B corpus",
        )
        for relpath in LAYOUT_DNG_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            data = path.read_bytes()
            self.assertTrue(
                (data.startswith(b"II*\x00") or data.startswith(b"MM\x00*")),
                f"{relpath} is not TIFF/DNG magic",
            )

    def test_video_matrix_is_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in VIDEO_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            data = path.read_bytes()
            self.assertGreaterEqual(len(data), 12, relpath)
            self.assertEqual(data[4:8], b"ftyp", f"{relpath} is not ISO BMFF ftyp")
            brand = data[8:12]
            if relpath.endswith(".mov"):
                self.assertEqual(brand, b"qt  ", f"{relpath} brand is not qt")
            else:
                self.assertNotEqual(brand, b"qt  ", f"{relpath} should not be MOV brand")
        for relpath in LAYOUT_VIDEO_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            data = path.read_bytes()
            self.assertGreaterEqual(len(data), 12, relpath)
            self.assertEqual(data[4:8], b"ftyp", f"{relpath} is not ISO BMFF ftyp")
            brand = data[8:12]
            if relpath.endswith(".mov"):
                self.assertEqual(brand, b"qt  ", f"{relpath} brand is not qt")
            else:
                self.assertNotEqual(brand, b"qt  ", f"{relpath} should not be MOV brand")

    def test_read_only_types_and_sidecars_present(self) -> None:
        entries = parse_manifest(MANIFEST.read_text(encoding="utf-8"))
        for kind in ("bmp", "mkv", "avi", "wav", "asf"):
            for name in (f"sample.{kind}", "sample.xmp"):
                relpath = f"read-only/{kind}/{name}"
                self.assertIn(relpath, entries)
                self.assertTrue((FIXTURES / relpath).is_file())

    def test_avif_matrix_is_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in AVIF_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            data = path.read_bytes()
            self.assertGreaterEqual(len(data), 12, relpath)
            self.assertEqual(data[4:8], b"ftyp", f"{relpath} is not ISO BMFF ftyp")
            self.assertEqual(data[8:12], b"avif", f"{relpath} brand is not avif")
        open_items = parse_open_items(text)
        self.assertTrue(
            any(
                "HEIC/HEIF" in item and "tests/corpus/manifest.json" in item
                for item in open_items
            ),
            "MANIFEST must point HEIC at the Tier B corpus",
        )
        self.assertTrue(
            any(
                "CR3" in item and "tests/corpus/manifest.json" in item
                for item in open_items
            ),
            "MANIFEST must point CR3 at the Tier B corpus",
        )
        self.assertTrue(
            any(
                "JPEG XL" in item and "tests/corpus/manifest.json" in item
                for item in open_items
            ),
            "MANIFEST must point JXL at the Tier B corpus",
        )

    def test_webp_matrix_is_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in WEBP_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            data = path.read_bytes()
            self.assertTrue(
                data.startswith(b"RIFF") and data[8:12] == b"WEBP",
                f"{relpath} is not WebP magic",
            )

    def test_track_matrix_is_present(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath in TRACK_FILES:
            path = FIXTURES / relpath
            self.assertIn(relpath, entries, f"{relpath} missing from MANIFEST.md")
            self.assertTrue(path.is_file(), f"missing fixture {relpath}")
            self.assertNotIn(b"\r\n", path.read_bytes(), f"{relpath} must be LF")
            self.assertIn("hand-authored", entries[relpath]["command"])

    def test_generator_copies_hand_authored_tracks(self) -> None:
        gen = load_generator()
        gen.copy_hand_authored_tracks(FIXTURES)
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            gen.copy_hand_authored_tracks(out)
            for relpath in TRACK_FILES:
                dest = out / relpath
                self.assertTrue(dest.is_file(), relpath)
                self.assertEqual(
                    (FIXTURES / relpath).read_bytes(), dest.read_bytes(), relpath
                )

    def test_manifest_matches_files_on_disk(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        for relpath, info in entries.items():
            path = FIXTURES / relpath
            self.assertTrue(path.is_file(), f"manifest path missing: {relpath}")
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            self.assertEqual(digest, info["sha256"], relpath)
            self.assertEqual(str(path.stat().st_size), info["size"], relpath)
            self.assertTrue(info["purpose"].strip(), relpath)
            self.assertTrue(info["command"].strip(), relpath)
            self.assertNotIn("/home/", info["command"], "command should be repo-relative")

    def test_size_limits(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        total = 0
        for relpath in entries:
            size = (FIXTURES / relpath).stat().st_size
            self.assertLessEqual(size, MAX_FILE_BYTES, relpath)
            total += size
        self.assertLess(total, MAX_CORPUS_BYTES)

    def test_unicode_filename_git_encoding(self) -> None:
        naming = FIXTURES / "naming"
        self.assertTrue(naming.is_dir())
        names = [nfc(path.name) for path in naming.iterdir() if path.is_file()]
        self.assertIn(nfc(UNICODE_FILENAME), names)
        result = subprocess.run(
            ["git", "-c", "core.quotepath=false", "ls-files", "-z", "tests/fixtures/naming"],
            cwd=REPO_ROOT,
            capture_output=True,
            check=False,
        )
        if result.returncode != 0:
            self.skipTest("git ls-files unavailable")
        listed = [nfc(item.decode("utf-8")) for item in result.stdout.split(b"\0") if item]
        expected = nfc(f"tests/fixtures/naming/{UNICODE_FILENAME}")
        self.assertIn(expected, listed)

    def test_truncated_fixture_is_short_jpeg_prefix(self) -> None:
        truncated = FIXTURES / "corrupt" / "truncated.jpg"
        data = truncated.read_bytes()
        self.assertEqual(len(data), TRUNCATE_BYTES)
        self.assertTrue(data.startswith(b"\xff\xd8"))


@unittest.skipUnless(discover_exiftool(), "pinned ExifTool not available")
class TestFixtureExifTool(unittest.TestCase):
    def setUp(self) -> None:
        tools = discover_exiftool()
        assert tools is not None
        self.perl, self.script = tools

    def test_full_conflicting_dates_and_creators_differ(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "jpeg" / "full-conflicting.jpg"
        )
        self.assertEqual(record.get("IFD0:Artist"), "EXIF Creator")
        self.assertEqual(record.get("IPTC:By-line"), "IPTC Creator")
        self.assertEqual(record.get("XMP-dc:Creator"), "XMP Creator")
        exif_date = str(record.get("ExifIFD:DateTimeOriginal", ""))
        iptc_date = str(record.get("IPTC:DateCreated", ""))
        xmp_date = str(record.get("XMP-photoshop:DateCreated", ""))
        self.assertTrue(exif_date)
        self.assertTrue(iptc_date)
        self.assertTrue(xmp_date)
        self.assertNotEqual(exif_date[:10].replace(":", "-"), iptc_date[:10].replace(":", "-"))
        self.assertNotIn(iptc_date[:10], xmp_date)
        self.assertNotIn("2020:01:01", xmp_date)

    def test_unicode_filename_is_readable(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "naming" / UNICODE_FILENAME
        )
        self.assertEqual(record.get("XMP-dc:Creator"), "Jürgen Müller")
        self.assertIn("日本語", str(record.get("XMP-dc:Description", "")))

    def test_unicode_values_survive(self) -> None:
        record = exiftool_json(self.perl, self.script, FIXTURES / "jpeg" / "unicode.jpg")
        self.assertEqual(record.get("XMP-dc:Creator"), "Jürgen Müller")
        self.assertIn("café", str(record.get("XMP-dc:Description", "")))
        self.assertIn("日本語", str(record.get("XMP-dc:Description", "")))
        self.assertEqual(record.get("IPTC:By-line"), "Jürgen Müller")

    def test_tiff_full_conflicting_dates_and_creators_differ(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "tiff" / "full-conflicting.tif"
        )
        self.assertEqual(record.get("IFD0:Artist"), "EXIF Creator")
        self.assertEqual(record.get("IPTC:By-line"), "IPTC Creator")
        self.assertEqual(record.get("XMP-dc:Creator"), "XMP Creator")
        exif_date = str(record.get("ExifIFD:DateTimeOriginal", ""))
        iptc_date = str(record.get("IPTC:DateCreated", ""))
        xmp_date = str(record.get("XMP-photoshop:DateCreated", ""))
        self.assertTrue(exif_date)
        self.assertTrue(iptc_date)
        self.assertTrue(xmp_date)
        self.assertNotEqual(exif_date[:10].replace(":", "-"), iptc_date[:10].replace(":", "-"))
        self.assertNotIn(iptc_date[:10], xmp_date)
        self.assertNotIn("2020:01:01", xmp_date)

    def test_png_gps_has_xmp_and_exif(self) -> None:
        record = exiftool_json(self.perl, self.script, FIXTURES / "png" / "gps.png")
        self.assertTrue(record.get("GPS:GPSLatitude") or record.get("ExifIFD:GPSLatitude")
                        or any("GPSLatitude" in key for key in record))
        self.assertTrue(
            any(key.startswith("XMP-exif:") and "GPSLatitude" in key for key in record),
            "png/gps.png missing XMP GPS",
        )

    def test_png_full_agreeing_has_iptc_and_xmp_not_exif_artist(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "png" / "full-agreeing.png"
        )
        self.assertEqual(record.get("IPTC:By-line"), "Agreeing Creator")
        self.assertEqual(record.get("XMP-dc:Creator"), "Agreeing Creator")
        self.assertIsNone(record.get("IFD0:Artist"))

    def test_dng_full_agreeing_has_all_families(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "raw" / "full-agreeing.dng"
        )
        self.assertEqual(record.get("IFD0:Artist"), "Agreeing Creator")
        self.assertEqual(record.get("IPTC:By-line"), "Agreeing Creator")
        self.assertEqual(record.get("XMP-dc:Creator"), "Agreeing Creator")

    def test_video_full_has_quicktime_and_xmp(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "video" / "full.mp4"
        )
        self.assertEqual(record.get("ItemList:Title"), "Agreeing Title")
        self.assertEqual(record.get("XMP-dc:Title"), "Agreeing Title")
        self.assertTrue(record.get("Keys:CreationDate"))
        self.assertTrue(record.get("XMP-photoshop:DateCreated"))

    def test_video_gps_has_coordinates_and_xmp(self) -> None:
        record = exiftool_json(self.perl, self.script, FIXTURES / "video" / "gps.mp4")
        self.assertTrue(
            record.get("Keys:GPSCoordinates")
            or record.get("ItemList:GPSCoordinates"),
            "video/gps.mp4 missing GPSCoordinates",
        )
        self.assertTrue(
            any(key.startswith("XMP-exif:") and "GPSLatitude" in key for key in record),
            "video/gps.mp4 missing XMP GPS",
        )

    def test_video_conflicting_dates_differ(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "video" / "conflicting.mp4"
        )
        qt_date = str(record.get("Keys:CreationDate", ""))
        xmp_date = str(record.get("XMP-photoshop:DateCreated", ""))
        self.assertTrue(qt_date)
        self.assertTrue(xmp_date)
        self.assertNotIn("2020:01:01", xmp_date)
        self.assertNotIn("2020:03:03", qt_date)

    def test_c19_iphone_style_mov_keys_vs_movie_header(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "video" / "iphone-style.mov"
        )
        self.assertEqual(record.get("Keys:CreationDate"), "2019:09:05 14:23:07-04:00")
        self.assertEqual(record.get("QuickTime:CreateDate"), "2026:10:04 04:35:02")
        self.assertEqual(record.get("Keys:Make"), "Apple")
        self.assertEqual(record.get("Keys:Model"), "iPhone X")
        gps = str(record.get("Keys:GPSCoordinates", ""))
        self.assertIn("12.58243889", gps)
        self.assertIn("104.65", gps)

    def test_c19_iphone_heic_layout_jpeg(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "jpeg" / "iphone-heic-layout.jpg"
        )
        self.assertEqual(record.get("ExifIFD:DateTimeOriginal"), "2026:09:01 14:44:19")
        self.assertEqual(str(record.get("ExifIFD:SubSecTimeOriginal")), "685")
        self.assertEqual(record.get("ExifIFD:OffsetTimeOriginal"), "-04:00")
        self.assertAlmostEqual(float(record.get("GPS:GPSLatitude")), 23.75188333, places=5)
        self.assertAlmostEqual(float(record.get("GPS:GPSLongitude")), 87.10150833, places=5)
        self.assertTrue(record.get("GPS:GPSImgDirection") is not None)
        self.assertTrue(record.get("GPS:GPSSpeed") is not None)
        self.assertTrue(record.get("GPS:GPSHPositioningError") is not None)

    def test_c19_pixel_style_dng_ifd0_and_iim(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "raw" / "pixel-style.dng"
        )
        self.assertEqual(record.get("IFD0:DateTimeOriginal"), "2016:10:25 20:47:28")
        self.assertIsNone(record.get("ExifIFD:DateTimeOriginal"))
        self.assertEqual(record.get("IPTC:TimeCreated"), "20:47:28-07:00")

    def test_c19_pixel_style_jpeg_gps_and_fractions(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "jpeg" / "pixel-style.jpg"
        )
        self.assertEqual(str(record.get("ExifIFD:SubSecTimeOriginal")), "389696")
        self.assertIn("3897", str(record.get("XMP-photoshop:DateCreated", "")))
        self.assertTrue(record.get("XMP-xmp:CreateDate"))
        self.assertTrue(record.get("GPS:GPSLatitude") is not None)
        self.assertTrue(record.get("XMP-exif:GPSLatitude") is not None)

    def test_c19_gopro_style_mp4_movie_header_only(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "video" / "gopro-style.mp4"
        )
        self.assertEqual(record.get("QuickTime:CreateDate"), "2016:01:07 20:05:15")
        self.assertIsNone(record.get("Keys:CreationDate"))
        self.assertFalse(any(key.startswith("XMP-") for key in record))
        self.assertIsNone(record.get("GoPro:Model"))

    def test_avif_full_agreeing_has_exif_and_xmp(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "avif" / "full-agreeing.avif"
        )
        self.assertEqual(record.get("IFD0:Artist"), "Agreeing Creator")
        self.assertEqual(record.get("XMP-dc:Creator"), "Agreeing Creator")

    def test_avif_gps_has_xmp_and_exif(self) -> None:
        record = exiftool_json(self.perl, self.script, FIXTURES / "avif" / "gps.avif")
        self.assertTrue(
            any("GPSLatitude" in key for key in record),
            "avif/gps.avif missing GPSLatitude",
        )
        self.assertTrue(
            any(key.startswith("XMP-exif:") and "GPSLatitude" in key for key in record),
            "avif/gps.avif missing XMP GPS",
        )

    def test_webp_full_agreeing_has_exif_and_xmp_not_iptc(self) -> None:
        record = exiftool_json(
            self.perl, self.script, FIXTURES / "webp" / "full-agreeing.webp"
        )
        self.assertEqual(record.get("IFD0:Artist"), "Agreeing Creator")
        self.assertEqual(record.get("XMP-dc:Creator"), "Agreeing Creator")
        self.assertIsNone(record.get("IPTC:By-line"))

    def test_tiff_unicode_values_survive(self) -> None:
        record = exiftool_json(self.perl, self.script, FIXTURES / "tiff" / "unicode.tif")
        self.assertEqual(record.get("XMP-dc:Creator"), "Jürgen Müller")
        self.assertIn("café", str(record.get("XMP-dc:Description", "")))
        self.assertIn("日本語", str(record.get("XMP-dc:Description", "")))
        self.assertEqual(record.get("IPTC:By-line"), "Jürgen Müller")

    def test_generator_write_tags_preserves_unicode(self) -> None:
        gen = load_generator()
        tool = gen.ExifTool(self.perl, self.script, CONFIG)
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "unicode.jpg"
            shutil.copyfile(BASE_JPEG, dest)
            gen.write_tags(
                tool,
                dest,
                [
                    ("XMP-dc:Creator", "Jürgen Müller"),
                    ("XMP-dc:Description", "café — 日本語"),
                    ("IPTC:CodedCharacterSet", "UTF8"),
                    ("IPTC:By-line", "Jürgen Müller"),
                    ("IPTC:Caption-Abstract", "café — 日本語"),
                ],
            )
            record = exiftool_json(self.perl, self.script, dest)
        self.assertEqual(record.get("XMP-dc:Creator"), "Jürgen Müller")
        self.assertIn("日本語", str(record.get("XMP-dc:Description", "")))
        self.assertEqual(record.get("IPTC:By-line"), "Jürgen Müller")
        self.assertIn("日本語", str(record.get("IPTC:Caption-Abstract", "")))

    def test_sidecar_conflicts_with_embedded(self) -> None:
        embedded = exiftool_json(
            self.perl, self.script, FIXTURES / "sidecar" / "paired.jpg"
        )
        sidecar = exiftool_json(
            self.perl, self.script, FIXTURES / "sidecar" / "paired.xmp"
        )
        self.assertEqual(embedded.get("XMP-dc:Creator"), "Embedded Creator")
        self.assertEqual(sidecar.get("XMP-dc:Creator"), "Sidecar Creator")

    def test_regen_is_metadata_equivalent(self) -> None:
        text = MANIFEST.read_text(encoding="utf-8")
        entries = parse_manifest(text)
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "fixtures"
            result = subprocess.run(
                [
                    sys.executable,
                    str(GENERATOR),
                    "--repo-root",
                    str(REPO_ROOT),
                    "--output-dir",
                    str(out),
                    "--exiftool",
                    self.script,
                    "--perl",
                    self.perl,
                ],
                cwd=REPO_ROOT,
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            for relpath in entries:
                committed = FIXTURES / relpath
                generated = out / relpath
                self.assertTrue(generated.is_file(), relpath)
                if relpath == "corrupt/truncated.jpg" or relpath.startswith(
                    "tracks/"
                ):
                    self.assertEqual(committed.read_bytes(), generated.read_bytes())
                    continue
                left = comparable_metadata(
                    exiftool_json(self.perl, self.script, committed), relpath
                )
                right = comparable_metadata(
                    exiftool_json(self.perl, self.script, generated), relpath
                )
                self.assertEqual(left, right, relpath)


if __name__ == "__main__":
    unittest.main()
