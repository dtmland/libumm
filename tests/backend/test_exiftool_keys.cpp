#include "exiftool/keys.hpp"

#include <cstdio>
#include <string_view>

namespace {

int expect_key(std::string_view json_key, std::string_view family,
               std::string_view key) {
  const auto mapped = umm::internal::map_exiftool_tag(json_key);
  if (!mapped) {
    std::fprintf(stderr, "expected mapping for %.*s\n",
                 static_cast<int>(json_key.size()), json_key.data());
    return 1;
  }
  if (mapped->family != family || mapped->key != key) {
    std::fprintf(stderr, "%.*s mapped to %s/%s, expected %.*s/%.*s\n",
                 static_cast<int>(json_key.size()), json_key.data(),
                 mapped->family.c_str(), mapped->key.c_str(),
                 static_cast<int>(family.size()), family.data(),
                 static_cast<int>(key.size()), key.data());
    return 1;
  }
  return 0;
}

int expect_skip(std::string_view json_key) {
  if (umm::internal::map_exiftool_tag(json_key)) {
    std::fprintf(stderr, "expected skip for %.*s\n",
                 static_cast<int>(json_key.size()), json_key.data());
    return 1;
  }
  return 0;
}

}  // namespace

int main() {
  if (umm::internal::exiftool_tag_for_base_key("ExifTool.Composite.GPSLatitude") ||
      umm::internal::exiftool_tag_for_base_key("ExifTool.Composite.Rotation")) {
    std::fprintf(stderr, "derived Composite diagnostics must be read-only\n");
    return 1;
  }
  if (expect_key("IFD0:ImageHeight", "Exif", "Exif.Image.ImageLength") != 0 ||
      expect_key("IFD0:Artist", "Exif", "Exif.Image.Artist") != 0 ||
      expect_key("ExifIFD:DateTimeOriginal", "Exif",
                 "Exif.Photo.DateTimeOriginal") != 0 ||
      expect_key("ExifIFD:CreateDate", "Exif", "Exif.Photo.DateTimeDigitized") !=
          0 ||
      expect_key("GPS:GPSLatitude", "Exif", "Exif.GPSInfo.GPSLatitude") != 0 ||
      expect_key("GPSInfo:GPSLatitude", "Exif", "Exif.GPSInfo.GPSLatitude") !=
          0 ||
      expect_key("Composite:GPSLatitude", "ExifTool", "ExifTool.Composite.GPSLatitude") !=
          0 ||
      expect_key("Composite:GPSLongitude", "ExifTool",
                 "ExifTool.Composite.GPSLongitude") != 0 ||
      expect_key("Composite:GPSAltitude", "ExifTool", "ExifTool.Composite.GPSAltitude") !=
          0 ||
      expect_key("Composite:GPSLatitudeRef", "ExifTool",
                 "ExifTool.Composite.GPSLatitudeRef") != 0 ||
      expect_key("Composite:GPSLongitudeRef", "ExifTool",
                 "ExifTool.Composite.GPSLongitudeRef") != 0 ||
      expect_key("Composite:GPSAltitudeRef", "ExifTool",
                 "ExifTool.Composite.GPSAltitudeRef") != 0 ||
      expect_key("Composite:GPSPosition", "ExifTool", "ExifTool.Composite.GPSPosition") !=
          0 ||
      expect_key("GPS:GPS Latitude", "Exif", "Exif.GPSInfo.GPSLatitude") != 0 ||
      expect_key("GPS Info:GPS Latitude", "Exif",
                 "Exif.GPSInfo.GPSLatitude") != 0 ||
      expect_key("IPTC:By-line", "Iptc", "Iptc.Application2.Byline") != 0 ||
      expect_key("IPTC:Caption-Abstract", "Iptc",
                 "Iptc.Application2.Caption") != 0 ||
      expect_key("IPTC:CodedCharacterSet", "Iptc",
                 "Iptc.Envelope.CharacterSet") != 0 ||
      expect_key("XMP-dc:Creator", "Xmp", "Xmp.dc.creator") != 0 ||
      expect_key("XMP-photoshop:DateCreated", "Xmp",
                 "Xmp.photoshop.DateCreated") != 0 ||
      expect_key("XMP-iptcExt:LocationCreated", "Xmp",
                 "Xmp.Iptc4xmpExt.LocationCreated") != 0 ||
      expect_key("XMP-iptcExt:ShownEvent", "Xmp",
                 "Xmp.Iptc4xmpExt.EventExt") != 0 ||
      expect_key("XMP-iptcExt:RegistryID", "Xmp",
                 "Xmp.Iptc4xmpExt.RegistryId") != 0 ||
      expect_key("XMP-iptcExt:EventID", "Xmp", "Xmp.Iptc4xmpExt.EventId") != 0 ||
      expect_key("XMP-iptcExt:DigitalImageGUID", "Xmp",
                 "Xmp.Iptc4xmpExt.DigImageGUID") != 0 ||
      expect_key("XMP-iptcCore:AltTextAccessibility", "Xmp",
                 "Xmp.Iptc4xmpCore.AltTextAccessibility") != 0 ||
      expect_key("XMP-plus:DataMining", "Xmp", "Xmp.plus.DataMining") != 0 ||
      expect_key("XMP-xmpRights:UsageTerms", "Xmp",
                 "Xmp.xmpRights.UsageTerms") != 0 ||
      expect_key("XMP-libummtest:UnknownWidget", "Xmp",
                 "Xmp.libummtest.UnknownWidget") != 0 ||
      expect_key("MakerNotes:LensType", "ExifTool",
                 "ExifTool.MakerNotes.LensType") != 0 ||
      expect_key("ItemList:Title", "QuickTime", "QuickTime.ItemList.Title") !=
          0 ||
      expect_key("Keys:CreationDate", "QuickTime",
                 "QuickTime.Keys.CreationDate") != 0 ||
      expect_key("Keys:GPSCoordinates", "QuickTime",
                 "QuickTime.Keys.location.ISO6709") != 0 ||
      expect_key("Keys:location.ISO6709", "QuickTime",
                 "QuickTime.Keys.location.ISO6709") != 0 ||
      expect_key("UserData:GPSCoordinates", "QuickTime",
                 "QuickTime.UserData.GPSCoordinates") != 0 ||
      expect_key("UserData:Artist", "QuickTime",
                 "QuickTime.UserData.Artist") != 0 ||
      expect_key("UserData:Artist-eng", "QuickTime",
                 "QuickTime.UserData.Artist") != 0 ||
      expect_key("UserData:Artist-und", "QuickTime",
                 "QuickTime.UserData.Artist") != 0 ||
      expect_key("UserData:Artist-copy1", "QuickTime",
                 "QuickTime.UserData.Artist") != 0 ||
      expect_key("UserData:ART", "QuickTime", "QuickTime.UserData.Artist") !=
          0 ||
      expect_key("ItemList:Artist-eng", "QuickTime",
                 "QuickTime.ItemList.Artist") != 0 ||
      expect_key("QuickTime:Duration", "QuickTime", "QuickTime.Duration") != 0 ||
      expect_key("QuickTime:HandlerType", "ExifTool",
                 "ExifTool.QuickTime.HandlerType") != 0) {
    return 1;
  }
  if (expect_skip("SourceFile") != 0 || expect_skip("File:FileName") != 0 ||
      expect_skip("ExifTool:ExifToolVersion") != 0 ||
      expect_skip("Composite:GPSDateTime") != 0 || expect_skip("Error") != 0) {
    return 1;
  }

  const auto length =
      umm::internal::exiftool_tag_for_base_key("Exif.Image.ImageLength");
  if (!length || *length != "IFD0:ImageHeight") {
    std::fprintf(stderr, "Exif.Image.ImageLength tag\n");
    return 1;
  }
  const auto artist = umm::internal::exiftool_tag_for_base_key("Exif.Image.Artist");
  const auto byline =
      umm::internal::exiftool_tag_for_base_key("Iptc.Application2.Byline");
  const auto creator =
      umm::internal::exiftool_tag_for_base_key("Xmp.dc.creator[1]");
  const auto title =
      umm::internal::exiftool_tag_for_base_key("QuickTime.Keys.Title");
  const auto qt_artist =
      umm::internal::exiftool_tag_for_base_key("QuickTime.ItemList.Artist");
  const auto created =
      umm::internal::exiftool_tag_for_base_key("QuickTime.Keys.CreationDate");
  const auto gps = umm::internal::exiftool_tag_for_base_key(
      "QuickTime.Keys.GPSCoordinates");
  const auto iso = umm::internal::exiftool_tag_for_base_key(
      "QuickTime.Keys.location.ISO6709");
  const auto loc = umm::internal::exiftool_tag_for_base_key(
      "Xmp.Iptc4xmpExt.LocationCreated");
  const auto alt = umm::internal::exiftool_tag_for_base_key(
      "Xmp.Iptc4xmpCore.AltTextAccessibility");
  const auto event = umm::internal::exiftool_tag_for_base_key(
      "Xmp.Iptc4xmpExt.EventExt");
  const auto registry = umm::internal::exiftool_tag_for_base_key(
      "Xmp.Iptc4xmpExt.RegistryId");
  const auto event_id = umm::internal::exiftool_tag_for_base_key(
      "Xmp.Iptc4xmpExt.EventId");
  const auto guid = umm::internal::exiftool_tag_for_base_key(
      "Xmp.Iptc4xmpExt.DigImageGUID");
  if (!artist || *artist != "IFD0:Artist" || !byline ||
      *byline != "IPTC:By-line" || !creator || *creator != "XMP-dc:Creator" ||
      !title || *title != "Keys:Title" || !qt_artist ||
      *qt_artist != "ItemList:Artist" || !created ||
      *created != "Keys:CreationDate" || !gps ||
      *gps != "Keys:GPSCoordinates" || !iso ||
      *iso != "Keys:GPSCoordinates" || !loc ||
      *loc != "XMP-iptcExt:LocationCreated" || !alt ||
      *alt != "XMP-iptcCore:AltTextAccessibility" || !event ||
      *event != "XMP-iptcExt:ShownEvent" || !registry ||
      *registry != "XMP-iptcExt:RegistryID" || !event_id ||
      *event_id != "XMP-iptcExt:EventID" || !guid ||
      *guid != "XMP-iptcExt:DigitalImageGUID") {
    std::fprintf(stderr, "reverse key mapping failed\n");
    return 1;
  }
  if (umm::internal::exiftool_assign_operator("XMP-dc:Description",
                                              "Cross-backend description") !=
          "=" ||
      umm::internal::exiftool_assign_operator("XMP-exif:GPSLatitude",
                                              "37.7749") != "=" ||
      umm::internal::exiftool_assign_operator("XMP-plus:DataMining",
                                              "Shape text") != "#=" ||
      umm::internal::exiftool_assign_operator(
          "XMP-plus:DataMining", "http://example.com/cv/data-mining") !=
          "#=" ||
      umm::internal::exiftool_assign_operator(
          "XMP-iptcExt:DigitalSourceType",
          "http://example.com/cv/trained") != "#=" ||
      umm::internal::exiftool_assign_operator(
          "XMP-iptcExt:LocationCreated",
          "{City=Paris,GPSLatitude=37.7749N,"
          "LocationId=https://example.com/loc}") != "=" ||
      umm::internal::exiftool_assign_operator("IFD0:Artist", "Alice") != "=") {
    std::fprintf(stderr, "ExifTool assign operator selection failed\n");
    return 1;
  }
  return 0;
}
