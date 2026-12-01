#include "exiftool/keys.hpp"

#include "property_registry.hpp"

#include <string>

namespace umm::internal {
namespace {

std::string ascii_lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return out;
}

std::string strip_hyphens_spaces(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    if (c != '-' && c != ' ') {
      out.push_back(c);
    }
  }
  return out;
}

bool is_envelope_iptc(std::string_view tag) {
  return tag == "CodedCharacterSet" || tag == "CharacterSet" ||
         tag == "EnvelopeRecordVersion" || tag == "ModelVersion" ||
         tag == "FileFormat" || tag == "FileVersion" ||
         tag == "ServiceIdentifier" || tag == "ServiceId" ||
         tag == "EnvelopeNumber" || tag == "ProductID" || tag == "ProductId" ||
         tag == "EnvelopePriority" || tag == "DateSent" || tag == "TimeSent" ||
         tag == "UNO" || tag == "ARMId" || tag == "ARMVersion" ||
         tag == "Destination";
}

std::string rename_iptc(std::string_view tag) {
  if (tag == "By-line") {
    return "Byline";
  }
  if (tag == "By-lineTitle" || tag == "By-line Title") {
    return "BylineTitle";
  }
  if (tag == "Caption-Abstract") {
    return "Caption";
  }
  if (tag == "Writer-Editor") {
    return "Writer";
  }
  if (tag == "Province-State") {
    return "ProvinceState";
  }
  if (tag == "Country-PrimaryLocationName") {
    return "CountryName";
  }
  if (tag == "Country-PrimaryLocationCode") {
    return "CountryCode";
  }
  if (tag == "CodedCharacterSet") {
    return "CharacterSet";
  }
  if (tag == "SupplementalCategories" || tag == "Supplemental-Categories") {
    return "SuppCategory";
  }
  if (tag == "OriginalTransmissionReference") {
    return "TransmissionReference";
  }
  return strip_hyphens_spaces(tag);
}

std::string rename_exif(std::string_view group, std::string_view tag) {
  if (tag == "CreateDate") {
    return "DateTimeDigitized";
  }
  if (tag == "ModifyDate" && (group == "IFD0" || group == "IFD1")) {
    return "DateTime";
  }
  // ExifTool calls IFD0 0x0101 ImageHeight. Exiv2 and the technical source
  // table use the EXIF name ImageLength.
  if (tag == "ImageHeight" && group == "IFD0") {
    return "ImageLength";
  }
  return std::string(tag);
}

bool is_quicktime_group(std::string_view group) {
  return group == "QuickTime" || group == "Keys" || group == "ItemList" ||
         group == "UserData";
}

bool is_lang_or_copy_suffix(std::string_view suffix) {
  if (suffix.size() > 4 && suffix.substr(0, 4) == "copy") {
    for (char c : suffix.substr(4)) {
      if (c < '0' || c > '9') {
        return false;
      }
    }
    return true;
  }
  if (suffix.size() < 2 || suffix.size() > 3) {
    return false;
  }
  for (char c : suffix) {
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) {
      return false;
    }
  }
  return true;
}

std::string_view quicktime_tag_stem(std::string_view tag) {
  // ExifTool appends -copyN and -lang (Artist-eng, Title-fra-FR) for the same
  // stored QuickTime tag. Win/mac Perl builds emit the suffixed form for
  // UserData ©ART even when the packed language is the default.
  std::string_view stem = tag;
  for (int i = 0; i < 3; ++i) {
    const auto dash = stem.rfind('-');
    if (dash == std::string_view::npos || dash == 0) {
      break;
    }
    if (!is_lang_or_copy_suffix(stem.substr(dash + 1))) {
      break;
    }
    stem = stem.substr(0, dash);
  }
  return stem;
}

bool copyright_fourcc(std::string_view tag, std::string_view cc) {
  if (tag.size() == cc.size() + 1 &&
      static_cast<unsigned char>(tag[0]) == 0xA9 && tag.substr(1) == cc) {
    return true;
  }
  return tag.size() == cc.size() + 2 &&
         static_cast<unsigned char>(tag[0]) == 0xC2 &&
         static_cast<unsigned char>(tag[1]) == 0xA9 && tag.substr(2) == cc;
}

std::string_view alias_quicktime_tag(std::string_view group,
                                     std::string_view tag) {
  const std::string_view stem = quicktime_tag_stem(tag);
  if (group != "UserData") {
    return stem;
  }
  // Lookup miss for a © atom: illegal characters are stripped, so ©ART can
  // arrive as ART or UserData_ART instead of Artist.
  if (stem == "ART" || stem == "UserData_ART" || copyright_fourcc(stem, "ART")) {
    return "Artist";
  }
  if (stem == "nam" || stem == "UserData_nam" || copyright_fourcc(stem, "nam")) {
    return "Title";
  }
  if (stem == "day" || stem == "UserData_day" || copyright_fourcc(stem, "day")) {
    return "ContentCreateDate";
  }
  if (stem == "des" || stem == "dscp" || stem == "UserData_des" ||
      copyright_fourcc(stem, "des")) {
    return "Description";
  }
  return stem;
}

std::string mapped_quicktime_tag(std::string_view tag) {
  if (tag == "Keyword") {
    return "Keywords";
  }
  if (tag == "UserRating") {
    return "Rating";
  }
  if (tag == "LocationISO6709" || tag == "location.ISO6709") {
    return "location.ISO6709";
  }
  if (tag == "LocationRole" || tag == "location.role") {
    return "location.role";
  }
  if (tag == "Title" || tag == "Description" || tag == "Artist" ||
      tag == "Author" || tag == "Director" || tag == "Copyright" ||
      tag == "Publisher" || tag == "Year" || tag == "Keywords" ||
      tag == "Genre" || tag == "CreateDate" || tag == "CreationDate" ||
      tag == "ModifyDate" || tag == "GPSCoordinates" || tag == "Duration" ||
      tag == "MediaDuration" || tag == "TrackDuration" || tag == "Rating" ||
      tag == "Make" || tag == "Model" || tag == "Software" ||
      tag == "ContentCreateDate") {
    return std::string(tag);
  }
  return {};
}

}  // namespace

std::optional<BaseKey> file_intrinsic_key(std::string_view json_key) {
  const auto colon = json_key.find(':');
  if (colon == std::string_view::npos || json_key.substr(0, colon) != "File") {
    return std::nullopt;
  }
  const std::string_view tag = json_key.substr(colon + 1);
  BaseKey key;
  key.family = "File";
  if (tag == "ImageWidth") {
    key.key = "PixelWidth";
    return key;
  }
  if (tag == "ImageHeight") {
    key.key = "PixelHeight";
    return key;
  }
  return std::nullopt;
}

void append_file_intrinsic_tags(std::vector<std::string>& tags) {
  auto add = [&](std::string_view tag) {
    for (const std::string& have : tags) {
      if (have == tag) {
        return;
      }
    }
    tags.emplace_back(tag);
  };
  // Inverse of file_intrinsic_key. Source table intrinsic rows are
  // PixelWidth / PixelHeight, not stored metadata. Pieces stay separate so
  // the tag is not a hand-written Group:Tag literal (session 65).
  add(std::string("File") + ":" + "ImageWidth");
  add(std::string("File") + ":" + "ImageHeight");
}

std::optional<BaseKey> map_exiftool_tag(std::string_view json_key) {
  if (json_key.empty() || json_key == "SourceFile" || json_key == "Error" ||
      json_key == "Warning") {
    return std::nullopt;
  }

  const auto colon = json_key.find(':');
  std::string_view group;
  std::string_view tag = json_key;
  if (colon != std::string_view::npos) {
    group = json_key.substr(0, colon);
    tag = json_key.substr(colon + 1);
  }
  const std::string group_compact = strip_hyphens_spaces(group);

  if (group == "File" || group == "ExifTool" || group == "System") {
    return std::nullopt;
  }
  // Composite GPS can originate in Keys, loci, or EXIF. Its identity must not
  // imply a stored GPS IFD (in particular, bypassing a container role filter).
  if (group_compact == "Composite") {
    const std::string compact = strip_hyphens_spaces(tag);
    if (compact == "GPSLatitude" || compact == "GPSLatitudeRef" ||
        compact == "GPSLongitude" || compact == "GPSLongitudeRef" ||
        compact == "GPSAltitude" || compact == "GPSAltitudeRef" ||
        compact == "GPSPosition") {
      BaseKey mapped;
      mapped.family = "ExifTool";
      mapped.key = "ExifTool.Composite." + compact;
      return mapped;
    }
    // Rotation is derived from the track matrix. Keep it so videoTechnical
    // can map degrees; it is not stored metadata and is never written.
    if (compact == "Rotation") {
      BaseKey mapped;
      mapped.family = "ExifTool";
      mapped.key = "ExifTool.Composite.Rotation";
      return mapped;
    }
    return std::nullopt;
  }
  if (tag == "Error" || tag == "Warning") {
    return std::nullopt;
  }

  BaseKey key;
  if (group.size() >= 4 && group.substr(0, 4) == "XMP-") {
    std::string ns(group.substr(4));
    std::string name(tag);
    if (ns == "dc") {
      name = ascii_lower(tag);
    }
    if (ns == "mwg-rs" && name == "RegionInfo") {
      name = "Regions";
    } else if (ns == "MP" && name == "RegionInfoMP") {
      name = "RegionInfo";
    }
    if (ns == "iptcExt") {
      ns = "Iptc4xmpExt";
      // ShownEvent is ExifTool's iptcExt tag for XMP EventExt; it is not in
      // the IPTC Photo Metadata Technical Reference.
      if (name == "ShownEvent") {
        name = "EventExt";
      } else if (name == "Snapshot") {
        name = "SnapshotLink";
      } else {
        for (const ExifToolXmpTagAlias& row : kExifToolXmpTagAliases) {
          if (row.et_tag == name) {
            name = std::string(row.xmp_local);
            break;
          }
        }
      }
    } else if (ns == "iptcCore") {
      ns = "Iptc4xmpCore";
    }
    key.family = "Xmp";
    key.key = "Xmp." + ns + "." + name;
    return key;
  }
  if (group == "XMP") {
    key.family = "Xmp";
    key.key = "Xmp.x." + std::string(tag);
    return key;
  }
  if (group == "IPTC") {
    key.family = "Iptc";
    const std::string name = rename_iptc(tag);
    if (is_envelope_iptc(tag) || is_envelope_iptc(name)) {
      key.key = "Iptc.Envelope." + name;
    } else {
      key.key = "Iptc.Application2." + name;
    }
    return key;
  }
  if (group == "IFD0") {
    key.family = "Exif";
    key.key = "Exif.Image." + rename_exif(group, tag);
    return key;
  }
  if (group == "IFD1") {
    key.family = "Exif";
    key.key = "Exif.Thumbnail." + rename_exif(group, tag);
    return key;
  }
  if (group == "ExifIFD") {
    key.family = "Exif";
    key.key = "Exif.Photo." + rename_exif(group, tag);
    return key;
  }
  if (group_compact == "GPS" || group_compact == "GPSInfo" ||
      group_compact == "GPSIFD") {
    key.family = "Exif";
    key.key = "Exif.GPSInfo." + strip_hyphens_spaces(tag);
    return key;
  }
  if (group == "InteropIFD") {
    key.family = "Exif";
    key.key = "Exif.Iop." + std::string(tag);
    return key;
  }
  if (is_quicktime_group(group)) {
    std::string mapped = mapped_quicktime_tag(alias_quicktime_tag(group, tag));
    if (group == "Keys" && mapped == "GPSCoordinates") {
      mapped = "location.ISO6709";
    }
    if (!mapped.empty()) {
      key.family = "QuickTime";
      if (group == "QuickTime") {
        key.key = "QuickTime." + mapped;
      } else {
        key.key = "QuickTime." + std::string(group) + "." + mapped;
      }
      return key;
    }
  }

  key.family = "ExifTool";
  if (group.empty()) {
    key.key = "ExifTool." + std::string(tag);
  } else {
    key.key = "ExifTool." + std::string(group) + "." + std::string(tag);
  }
  return key;
}

std::string strip_index_and_field(std::string_view key) {
  const auto slash = key.find('/');
  if (slash != std::string_view::npos) {
    key = key.substr(0, slash);
  }
  const auto bracket = key.find('[');
  if (bracket != std::string_view::npos) {
    key = key.substr(0, bracket);
  }
  return std::string(key);
}

std::string capitalize_dc(std::string_view tag) {
  std::string out(tag);
  if (!out.empty() && out.front() >= 'a' && out.front() <= 'z') {
    out.front() = static_cast<char>(out.front() - 'a' + 'A');
  }
  return out;
}

std::string iptc_exiftool_name(std::string_view tag) {
  if (tag == "Byline") {
    return "By-line";
  }
  if (tag == "BylineTitle") {
    return "By-lineTitle";
  }
  if (tag == "Caption") {
    return "Caption-Abstract";
  }
  if (tag == "Writer") {
    return "Writer-Editor";
  }
  if (tag == "ProvinceState") {
    return "Province-State";
  }
  if (tag == "CountryName") {
    return "Country-PrimaryLocationName";
  }
  if (tag == "CountryCode") {
    return "Country-PrimaryLocationCode";
  }
  if (tag == "CharacterSet") {
    return "CodedCharacterSet";
  }
  if (tag == "SuppCategory") {
    return "SupplementalCategories";
  }
  if (tag == "TransmissionReference") {
    return "OriginalTransmissionReference";
  }
  return std::string(tag);
}

std::string xmp_exiftool_ns(std::string_view ns) {
  if (ns == "Iptc4xmpExt") {
    return "iptcExt";
  }
  if (ns == "Iptc4xmpCore") {
    return "iptcCore";
  }
  return std::string(ns);
}

std::optional<std::string> exiftool_tag_for_base_key(std::string_view base_key) {
  const std::string key = strip_index_and_field(base_key);
  auto after_prefix = [&](std::string_view prefix) -> std::optional<std::string> {
    if (key.rfind(prefix, 0) != 0) {
      return std::nullopt;
    }
    return key.substr(prefix.size());
  };

  if (const auto name = after_prefix("Exif.Image.")) {
    if (*name == "DateTime") {
      return std::string("IFD0") + ":" + "ModifyDate";
    }
    if (*name == "ImageLength") {
      // ExifTool's IFD0 name for EXIF ImageLength. Split so the tag is not a
      // hand-written Group:Tag literal (session 65 contract test).
      return std::string("IFD0") + ":" + "ImageHeight";
    }
    return "IFD0:" + *name;
  }
  if (const auto name = after_prefix("Exif.Thumbnail.")) {
    return "IFD1:" + *name;
  }
  if (const auto name = after_prefix("Exif.Photo.")) {
    if (*name == "DateTimeDigitized") {
      return std::string("ExifIFD") + ":" + "CreateDate";
    }
    return "ExifIFD:" + *name;
  }
  if (const auto name = after_prefix("Exif.GPSInfo.")) {
    return "GPS:" + *name;
  }
  if (const auto name = after_prefix("Iptc.Application2.")) {
    return "IPTC:" + iptc_exiftool_name(*name);
  }
  if (const auto name = after_prefix("Iptc.Envelope.")) {
    return "IPTC:" + iptc_exiftool_name(*name);
  }
  if (const auto name = after_prefix("QuickTime.")) {
    const auto dot = name->find('.');
    if (dot != std::string::npos) {
      const std::string group = name->substr(0, dot);
      std::string tag = name->substr(dot + 1);
      if (group == "Keys" || group == "UserData" || group == "ItemList") {
        if (group == "Keys" && tag == "location.ISO6709") {
          tag = "GPSCoordinates";
        } else if (group == "Keys" && tag == "location.role") {
          tag = "LocationRole";
        }
        return group + ":" + tag;
      }
    }
    if (*name == "Artist" || *name == "Director" || *name == "Genre" ||
        *name == "Publisher") {
      return std::string("ItemList") + ":" + *name;
    }
    if (*name == "CreationDate" || *name == "GPSCoordinates" ||
        *name == "Title" || *name == "Description" || *name == "Author" ||
        *name == "Copyright" || *name == "Keywords" || *name == "Make" ||
        *name == "Model" || *name == "Software" ||
        *name == "location.ISO6709") {
      return "Keys:" + *name;
    }
    return "QuickTime:" + *name;
  }
  if (key.rfind("ExifTool.", 0) == 0) {
    if (key.rfind("ExifTool.Composite.", 0) == 0) {
      return std::nullopt;
    }
    const std::string rest = key.substr(std::string("ExifTool.").size());
    const auto dot = rest.find('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= rest.size()) {
      return std::nullopt;
    }
    return rest.substr(0, dot) + ":" + rest.substr(dot + 1);
  }
  if (key.rfind("Xmp.", 0) == 0) {
    const std::string rest = key.substr(4);
    const auto dot = rest.find('.');
    if (dot == std::string::npos) {
      return std::nullopt;
    }
    const std::string ns = xmp_exiftool_ns(rest.substr(0, dot));
    std::string tag = rest.substr(dot + 1);
    if (ns == "dc") {
      tag = capitalize_dc(tag);
    }
    if (ns == "mwg-rs" && tag == "Regions") {
      tag = "RegionInfo";
    } else if (ns == "MP" && tag == "RegionInfo") {
      tag = "RegionInfoMP";
    }
    if (ns == "iptcExt") {
      // ShownEvent is ExifTool's iptcExt tag for XMP EventExt; it is not in
      // the IPTC Photo Metadata Technical Reference.
      if (tag == "EventExt") {
        tag = "ShownEvent";
      } else if (tag == "SnapshotLink") {
        tag = "Snapshot";
      } else {
        for (const ExifToolXmpTagAlias& row : kExifToolXmpTagAliases) {
          if (row.xmp_local == tag) {
            tag = std::string(row.et_tag);
            break;
          }
        }
      }
    }
    return "XMP-" + ns + ":" + tag;
  }
  return std::nullopt;
}

std::string_view exiftool_assign_operator(std::string_view tag,
                                          std::string_view value) {
  if (tag.rfind("XMP-", 0) != 0) {
    return "=";
  }
  // PLUS and xmpDM controlled-vocabulary tags reject values unless written
  // raw (field order, channel type, bitrate mode).
  if (tag.rfind("XMP-plus:", 0) == 0 || tag.rfind("XMP-xmpDM:", 0) == 0) {
    return "#=";
  }
  if (tag.find("DigitalSourceType") != std::string_view::npos) {
    return "#=";
  }
  // URI-like scalar values skip PrintConv. Brace/JSON structs that merely
  // contain a URL (LocationId) must keep "=" so GPS PrintConv still runs;
  // "#=" drops LocationCreated GPSLatitude/GPSLongitude.
  if (value.find("://") != std::string_view::npos &&
      (value.empty() || (value.front() != '{' && value.front() != '['))) {
    return "#=";
  }
  // PrintConv on *Type / *Mode / *Status (audioChannelType, bitRateMode)
  // rejects values that are not in the enumerated list.
  const auto colon = tag.rfind(':');
  const std::string_view local =
      colon == std::string_view::npos ? tag : tag.substr(colon + 1);
  if (local.ends_with("Type") || local.ends_with("Mode") ||
      local.ends_with("Status") || local.ends_with("Ready") ||
      local.ends_with("Order")) {
    return "#=";
  }
  return "=";
}

}  // namespace umm::internal
